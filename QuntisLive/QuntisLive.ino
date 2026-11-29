#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <Update.h>
#include <driver/spi_master.h>
#include <driver/rmt_tx.h>
#include <driver/rmt_encoder.h>
#include <driver/gpio.h>
#include <esp_heap_caps.h>
#include "page.h"

#if !CONFIG_IDF_TARGET_ESP32C3
#error Bitte ESP32C3 Dev Module auswaehlen
#endif

WebServer server(80);
Preferences prefs;
spi_device_handle_t sampler = nullptr;
constexpr size_t bytesPerWindow = 12288; // 24.576 ms at 4 MHz
uint8_t *samples;
bool ready;
const char *setupKey = "c9718f67aca9";
bool connectPending;
uint32_t changedAt;
String ssid, password;


// GPIO 5: hardware repeated TX, independent of the GPIO 4 SPI capture.
constexpr gpio_num_t txPin=GPIO_NUM_5;
rmt_channel_handle_t txChannel=nullptr;
rmt_encoder_handle_t txEncoder=nullptr;
rmt_symbol_word_t txWords[64];
bool txEnabled=false, txActive=false, txReady=false;
uint32_t txDeadline=0;
String txHex="", txMessage="Aus", lastPacket="";
void forceLow(){ gpio_set_level(txPin,0); gpio_set_direction(txPin,GPIO_MODE_OUTPUT); }
bool initTx(){
  forceLow();
  rmt_tx_channel_config_t c={}; c.gpio_num=txPin; c.clk_src=RMT_CLK_SRC_DEFAULT;
  c.resolution_hz=1000000; c.mem_block_symbols=96; c.trans_queue_depth=1;
  if(rmt_new_tx_channel(&c,&txChannel)!=ESP_OK)return false;
  rmt_copy_encoder_config_t ec={};
  if(rmt_new_copy_encoder(&ec,&txEncoder)!=ESP_OK){rmt_del_channel(txChannel);txChannel=nullptr;return false;}
  return true;
}
bool stopTx(){
  if(txEnabled){
    if(rmt_disable(txChannel)!=ESP_OK){
      // Disconnect peripheral from pad, force LOW, require reboot to re-arm.
      gpio_reset_pin(txPin); forceLow(); txReady=false; txActive=false;
      txMessage="RMT Stop-Fehler: Neustart erforderlich"; return false;
    }
    txEnabled=false;
  }
  txActive=false;txDeadline=0;txMessage="Aus";return true;
}
int hexNibble(char c){if(c>='0'&&c<='9')return c-'0';if(c>='a'&&c<='f')return c-'a'+10;if(c>='A'&&c<='F')return c-'A'+10;return -1;}
void wordAt(unsigned i,unsigned hi,unsigned lo){txWords[i].level0=1;txWords[i].duration0=hi;txWords[i].level1=0;txWords[i].duration1=lo;}
// V3 decoder: separator HIGH 300..400 us, LOW 40..60 us,
// data HIGH 40..60 (0) / 130..170 (1) us. Nominal midpoint times.
// No claim that a 20 ms padded cycle is the original wire protocol.
bool makeWords(String hex,unsigned period,unsigned &n,unsigned &cycleUs){
  if(hex.length()!=12 && hex.length()!=14)return false;
  n=1; unsigned total=400; wordAt(0,350,50);
  for(unsigned j=0;j<hex.length();++j){int v=hexNibble(hex[j]);if(v<0)return false;
    for(int b=3;b>=0;--b){unsigned hi=(v&(1<<b))?150:50;wordAt(n++,hi,50);total+=hi+50;}
  }
  if(period && period<total)return false;
  if(period)txWords[n-1].duration1=50+period-total;
  cycleUs=period?period:total;
  return true;
}
bool sameLocal(){
  String local=server.client().localIP().toString();
  String host=server.hostHeader();
  bool known=(local==WiFi.softAPIP().toString()) || (WiFi.status()==WL_CONNECTED && local==WiFi.localIP().toString());
  return known && (host==local || host==local+":80") && server.header("X-Quntis-Setup")=="1";
}
bool adminAllowed(){return sameLocal() && (server.client().localIP()==WiFi.softAPIP() || server.header("X-Quntis-Key")==setupKey);}
void txStart(){
  if(!sameLocal()){server.send(403,"text/plain","Nur lokale IP verwenden");return;}
  if(!txReady){server.send(503,"text/plain","RMT nicht bereit");return;}
  String hex=server.arg("hex");hex.trim();hex.replace(" ","");hex.toUpperCase();
  String periodText=server.arg("period"), secondsText=server.arg("seconds");
  if(periodText!="0" && periodText!="20" && periodText!="25" && periodText!="30") {server.send(400,"text/plain","Periode ungueltig");return;}
  if(secondsText!="5" && secondsText!="30" && secondsText!="0"){server.send(400,"text/plain","Testdauer ungueltig");return;}
  if(secondsText=="0" && server.arg("confirm")!="1"){server.send(400,"text/plain","Dauerbetrieb bestaetigen");return;}
  // Stop before modifying encoder storage; it may be in use by hardware.
  if(!stopTx()){server.send(500,"text/plain",txMessage);return;}
  unsigned n=0,cycleUs=0;
  if(!makeWords(hex,periodText.toInt()*1000,n,cycleUs)){server.send(400,"text/plain","12 oder 14 Hex-Zeichen erforderlich; Periode pruefen");return;}
  if(rmt_enable(txChannel)!=ESP_OK){server.send(500,"text/plain","RMT enable fehlgeschlagen");return;}
  txEnabled=true;
  unsigned seconds=secondsText.toInt();
  rmt_transmit_config_t cfg={};
  // A 5-second test has a hardware bound even if HTTP handling stalls.
  cfg.loop_count=seconds==5 ? (int)(5000000UL/cycleUs) : -1;
  cfg.flags.eot_level=0;
  esp_err_t err=rmt_transmit(txChannel,txEncoder,txWords,n*sizeof(txWords[0]),&cfg);
  if(err!=ESP_OK){stopTx();server.send(500,"text/plain",String("RMT Fehler: ")+esp_err_to_name(err));return;}
  txActive=true;txHex=hex;txMessage="Sendet "+hex;
  txDeadline=seconds?millis()+seconds*1000:0;
  server.send(200,"text/plain",txMessage);
}
void txStopRoute(){if(!sameLocal()){server.send(403,"text/plain","Nur lokale IP");return;}bool ok=stopTx();server.send(ok?200:500,"text/plain",txMessage);}
void txStatus(){server.sendHeader("Cache-Control","no-store");server.send(200,"application/json",String("{\"active\":")+(txActive?"true":"false")+",\"ready\":"+(txReady?"true":"false")+",\"hex\":\""+txHex+"\",\"last\":\""+lastPacket+"\"}");}

bool initSampler() {
  samples = (uint8_t*)heap_caps_malloc(bytesPerWindow, MALLOC_CAP_DMA);
  if (!samples) return false;
  spi_bus_config_t bus = {};
  bus.miso_io_num = 4;
  bus.mosi_io_num = bus.sclk_io_num = -1;
  bus.quadwp_io_num = bus.quadhd_io_num = -1;
  bus.data4_io_num = bus.data5_io_num = bus.data6_io_num = bus.data7_io_num = -1;
  bus.max_transfer_sz = bytesPerWindow;
  if (spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO) != ESP_OK) return false;
  spi_device_interface_config_t dev = {};
  dev.clock_speed_hz = 4000000;
  dev.spics_io_num = -1;
  dev.queue_size = 1;
  return spi_bus_add_device(SPI2_HOST, &dev, &sampler) == ESP_OK;
}

bool acquire() {
  spi_transaction_t t = {};
  t.length = bytesPerWindow * 8;
  t.rx_buffer = samples;
  if (!ready || spi_device_transmit(sampler, &t) != ESP_OK) {
    return false;
  }
  return true;
}
// Decode only frames bounded by two complete separator pulses.
// A batch avoids a WiFi round trip between each acquisition.
uint32_t batchId=0;
void decoded() {
  String out; out.reserve(4096);
  uint32_t id=++batchId;
  for (unsigned w=0; w<6; ++w) {
    uint32_t begin=micros();
    if(!acquire()) { server.send(503,"text/plain","Capture failed"); return; }
    uint32_t end=micros();
    out += "W,"+String(id)+","+String(w)+","+String(begin)+","+String(end)+"\n";
    bool sync=false, valid=true; unsigned bits=0; uint64_t value=0;
    unsigned start=0; int prev=(samples[0]>>7)&1;
    for(unsigned i=1;i<=bytesPerWindow*8;++i) {
      int v=i==bytesPerWindow*8 ? -1 : (samples[i>>3]>>(7-(i&7)))&1;
      if(v==prev) continue;
      unsigned n=i-start;
      if(start && i<bytesPerWindow*8) {
        if(prev && n>=1200 && n<=1600) {
          if(sync && valid && (bits==48 || bits==56)) {
            char hex[17]; snprintf(hex,sizeof(hex),"%0*llX",int(bits/4),(unsigned long long)value);
            lastPacket=hex;
            out += "P,"+String(id)+","+String(w)+","+String(start)+","+String(bits)+","+hex+"\n";
          }
          sync=true; valid=true; bits=0; value=0;
        } else if(sync) {
          if(!prev) { if(n<160 || n>240) valid=false; }
          else if((n>=160 && n<=240)||(n>=520 && n<=680)) {
            if(bits<64) value=(value<<1)|(n>400); else valid=false;
            ++bits;
          } else valid=false;
        }
      }
      start=i; prev=v;
    }
    yield();
  }
  server.sendHeader("Cache-Control","no-store");
  server.send(200,"text/plain",out);
}
void sendFrame() {
  server.sendHeader("Cache-Control", "no-store");
  server.sendHeader("X-Capture-Us", String(micros()));
  server.send_P(200, "application/octet-stream", (const char*)samples, bytesPerWindow);
}
void capture() {
  if (!acquire()) { server.send(503,"text/plain","Aufnahme fehlgeschlagen"); return; }
  sendFrame();
}
void triggered() {
  uint32_t start=millis();
  do {
    if (!acquire()) { server.send(503,"text/plain","Aufnahme fehlgeschlagen"); return; }
    uint8_t first=samples[0];
    bool active=first!=0 && first!=255;
    for(size_t i=1; !active && i<bytesPerWindow; ++i) active=samples[i]!=first;
    if(active) { sendFrame(); return; }
    yield();
  } while(millis()-start<500);
  server.send(204,"text/plain","");
}
bool otaAllowed() { return adminAllowed(); }
bool otaOK=false;
void otaUpload() {
  if(!otaAllowed()) return;
  HTTPUpload &u=server.upload();
  if(u.status==UPLOAD_FILE_START) { otaOK=stopTx() && Update.begin(UPDATE_SIZE_UNKNOWN,U_FLASH); }
  else if(u.status==UPLOAD_FILE_WRITE && otaOK) {
    if(Update.write(u.buf,u.currentSize)!=u.currentSize) { otaOK=false; Update.abort(); }
  } else if(u.status==UPLOAD_FILE_END && otaOK) otaOK=Update.end(true);
  else if(u.status==UPLOAD_FILE_ABORTED) { Update.abort(); otaOK=false; }
}
void otaFinish() {
  if(!otaAllowed()) { server.send(403,"text/plain","Lokale IP und Setup-Passwort erforderlich"); return; }
  bool ok=otaOK && !Update.hasError(); otaOK=false;
  server.send(ok?200:500,"text/plain",ok?"Update erfolgreich. Neustart.":"Update fehlgeschlagen. App-BIN und Partition pruefen.");
  if(ok) { delay(500); ESP.restart(); }
}

void changeNetwork() {
  if (!adminAllowed()) {server.send(403,"text/plain","Lokale IP und Setup-Passwort erforderlich");return;}
  if (!stopTx()) {server.send(500,"text/plain",txMessage);return;}
  String name = server.arg("ssid"), key = server.arg("key");
  if (!name.length() || name.length() > 32 ||
      (key.length() && (key.length() < 8 || key.length() > 63))) {
    server.send(400, "text/plain", "WLAN-Name oder Passwortlaenge ungueltig.");
    return;
  }
  // A single NVS entry keeps the name and key together after a power loss.
  String creds = name + key;
  creds = String((char)name.length()) + creds;
  if (prefs.putString("network", creds) != creds.length()) {
    server.send(500, "text/plain", "Speichern fehlgeschlagen.");
    return;
  }
  ssid = name; password = key;
  server.send(200, "text/plain", "Gespeichert. Die Heimnetz-Adresse erscheint nach dem Verbinden.");
  connectPending = true;
  changedAt = millis();
}

void setup() {
  forceLow();
  Serial.begin(115200);
  txReady=initTx();
  ready = initSampler();
  WiFi.persistent(false);
  WiFi.setHostname("quntislive");
  WiFi.mode(WIFI_AP_STA);
  WiFi.setAutoReconnect(true);
  WiFi.softAP("Quntis-Live", setupKey);
  prefs.begin("quntis-live", false);
  String creds = prefs.getString("network", "");
  size_t n = creds.length() ? (uint8_t)creds[0] : 0;
  if (n && n <= 32 && creds.length() >= n+1) {
    ssid = creds.substring(1, n+1); password = creds.substring(n+1);
    WiFi.begin(ssid.c_str(), password.c_str());
  }
  const char *headers[] = {"X-Quntis-Setup", "X-Quntis-Key"};
  server.collectHeaders(headers, 2);
  server.on("/tx/start",HTTP_POST,txStart);
  server.on("/tx/stop",HTTP_POST,txStopRoute);
  server.on("/tx/status",HTTP_GET,txStatus);
  server.on("/", HTTP_GET, [](){ server.send_P(200, "text/html; charset=utf-8", page); });
  server.on("/capture", HTTP_GET, capture);
  server.on("/decoded", HTTP_GET, decoded);
  server.on("/trigger", HTTP_GET, triggered);
  server.on("/update", HTTP_POST, otaFinish, otaUpload);
  server.on("/wifi", HTTP_POST, changeNetwork);
  server.on("/status", HTTP_GET, [](){
    server.sendHeader("Cache-Control", "no-store");
    String addr = WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() : "noch keine Verbindung";
    server.send(200, "text/plain; charset=utf-8", addr);
  });
  server.begin();
}

void loop() {
  if(txActive && txDeadline && (int32_t)(millis()-txDeadline)>=0)stopTx();
  server.handleClient();
  if(txActive && txDeadline && (int32_t)(millis()-txDeadline)>=0)stopTx();
  if (connectPending && millis()-changedAt > 500) {
    connectPending = false;
    WiFi.disconnect(false, false);
    WiFi.begin(ssid.c_str(), password.c_str());
  }
  delay(1);
}
