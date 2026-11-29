#pragma once
static const char page[] PROGMEM = R"QUNTIS(<!doctype html>
<html lang="de"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Quntis Live V5</title><style>
*{box-sizing:border-box}body{max-width:1050px;margin:auto;padding:4vw;font:16px system-ui;background:#13232d;color:#eff7fa}
button,select,input{font:inherit;border:1px solid #647b86;background:#223943;color:inherit;border-radius:6px;padding:.45em;margin:.2em}canvas{width:100%;height:240px;background:#0b1922;border-radius:8px}summary,button{cursor:pointer}small{color:#a9c1ce}label{display:inline-block}output{display:block;margin:.6em 0}
 .lights{background:#1a303d;padding:16px;border-radius:12px}.curtain{display:flex;overflow-x:auto;background:#101516;padding:12px;gap:8px;border-radius:10px;min-height:205px}.strand{display:flex;flex-direction:column;align-items:center;min-width:23px;gap:10px;position:relative}.strand:before{content:'';position:absolute;top:25px;bottom:15px;width:1px;background:#48505a}.led{width:15px;height:15px;border-radius:50%;background:#353535;position:relative;text-align:center;font-size:10px;line-height:15px;color:#ddd}.strand small{font-size:9px}.chan{display:grid;grid-template-columns:90px 1fr 40px;align-items:center;gap:4px}.chan input{width:95%}.stopTx{background:#702e36}.lights output{overflow-wrap:anywhere} </style><h1>Quntis Live V5</h1><p>GPIO 4 RX · GPIO 5 TX · 4 MHz Aufnahme</p>
<section class="lights"><h2>LED-Steuerung</h2><p><small>408 LEDs als schematische 68 × 6 Vorschau. Adressgruppen und RGBW-Befehl noch nicht bestätigt.</small></p>
<div class="curtain" id="curtain"></div><label>Vorschau <select id="view"><option value="all">Alle 68 Stränge</option><option value="detail">Erste 16 Stränge mit Positionen</option></select></label>
<p>Adresse <span id="addresses"></span></p><div id="channels"></div>
<p><label>Effekt <select id="effect"><option>Statisch</option><option>Regenbogen</option><option>Twinkle</option><option>Atmen</option><option>Lauflicht</option><option>Icicle Drip</option><option>Farbwechsel</option><option>Blinken</option></select></label> <small>Animationen vorerst nur in Vorschau.</small></p>
<label>Effektgeschwindigkeit <input id="speed" type="range" min="1" max="100" value="57"> <span id="speedval">57</span>%</label>
<p>Generierter Farbbefehl: <strong id="command"></strong> <button id="useColor">Übernehmen</button></p>
<label>Hex-Paket <input id="hex" maxlength="24" placeholder="48 77 20 00 00 00"></label><button id="useLast">Letztes Messpaket</button>
<p><label>Wiederholung <select id="period"><option value="20">20 ms (Test)</option><option value="0">Ohne Zusatzpause</option><option value="25">25 ms (Test)</option><option value="30">30 ms (Test)</option></select></label> <label>Dauer <select id="duration"><option value="5">5 Sekunden</option><option value="30">30 Sekunden</option><option value="0">Dauerbetrieb bis Stop</option></select></label></p>
<button id="sendColor">Statische Farbe starten / ändern</button><button id="sendHex">Hex-Paket wiederholen</button><button id="txstop" class="stopTx">Ausschalten / Stop</button><output id="txinfo">Aus</output><small>Erst GPIO 5 am Oszilloskop und MOSFET prüfen. Kein automatischer Start. Dauerbetrieb nur nach erfolgreichem Kurztest. Ausgabe ist experimentell, Vorschau keine Rückmeldung von LEDs.</small></section>
<h2>Signalanalyse</h2><p><label>Messmodus <select id="mode"><option value="decoded">Dekodierte Pakete</option><option value="raw">Rohsignal (V2)</option></select></label></p>
<div id="decodedPanel"><output id="packetinfo"></output><pre id="packets" style="overflow:auto;max-height:300px"></pre></div>
<canvas id="plot"></canvas><output id="info">Warte auf Aufnahme …</output>
<label>Zeitfenster <select id="span"><option>50</option><option selected>250</option><option>1000</option><option>5000</option><option>24000</option></select> µs</label>
<button id="pause">Pause</button><button id="ref">Referenz merken</button>
<button id="csv">CSV Einzelbild</button>
<p><label>Aufzeichnung <select id="seconds"><option>1</option><option>5</option><option selected>10</option><option>30</option><option>60</option><option>120</option><option>300</option></select> s</label>
<button id="record">Aufnahme starten</button><button id="stop">Stop</button><button id="allcsv">CSV Aufzeichnung</button></p><output id="recinfo">Noch keine Aufzeichnung</output>
<small>Dekodiert: sechs SPI-Fenster pro Anfrage, nur vollständige 48/56-Bit-Pakete. RGBW-Zuordnung ist eine Hypothese für unbekannte Befehle. Messlücken bleiben. Rohmodus: maximal 256 Fenster.</small>
<p id="adminBlock"><label>Setup-Passwort für Änderungen im Heimnetz <input id="adminKey" type="password" autocomplete="off"></label><small> Dasselbe Passwort wie für Quntis-Live. Nicht im Browser gespeichert.</small></p><details id="ota"><summary>Firmware-Update (WLAN)</summary><p>Nur App-BIN, kein Komplettimage. Während des Updates nicht ausschalten.</p><input id="bin" type="file" accept=".bin"><button id="upload">Update starten</button><output id="otainfo"></output></details><p><small>Türkis: aktuelle Aufnahme. Orange: Referenz. Trigger: erste Flanke nach mindestens 100 µs Ruhe.</small></p>
<details><summary>WLAN einrichten</summary><p>Heimnetz-IP: <strong id="ip"></strong></p>
<form id="form"><label>2,4-GHz-WLAN <input name="ssid" required maxlength="32"></label>
<label>Passwort <input type="password" name="key" maxlength="63"></label><button>Speichern</button></form>
<output id="note"></output></details>
<script>
const el = id => document.getElementById(id);
let current, reference, paused=false, count=0;
let recording=false, deadline=0, started=0, frames=[], busy=false, updating=false;
const maxFrames=256, maxPackets=100000;
let packetRows=[], recent=[], windows=0, packetCount=0, lastEnd=null, gapUs=0;
function decodedMode(){return el('mode').value==='decoded'}
el('mode').onchange=()=>{recording=false;frames=[];packetRows=[];recent=[];packetCount=0;windows=0;lastEnd=null;gapUs=0;el('decodedPanel').hidden=!decodedMode();el('plot').hidden=decodedMode();el('recinfo').textContent='Modus gewechselt';};
el('plot').hidden=true;
function downloadRows(rows,name){const url=URL.createObjectURL(new Blob([rows.join('\n')],{type:'text/csv'}));const a=document.createElement('a');a.href=url;a.download=name+Date.now()+'.csv';a.click();setTimeout(()=>URL.revokeObjectURL(url),1000);}
function parseBatch(body,save){
 for(const line of body.trim().split('\n')){
  const a=line.split(',');
  if(a[0]==='W'){windows++;const b=Number(a[3]),e=Number(a[4]);if(lastEnd!==null)gapUs+=(b-lastEnd)>>>0;lastEnd=e;if(save)packetRows.push([ 'window',a[1],a[2],a[3],a[4],'','','','','','',''].join(','));}
  if(a[0]==='P'){
   const hex=a[5], bytes=hex.match(/../g);if(!bytes||![6,7].includes(bytes.length))continue;
   const colors=bytes.slice(-4).map(x=>parseInt(x,16));packetCount++;
   recent.push(hex.match(/../g).join(' ')+'   RGBW? '+colors.join(' / '));if(recent.length>24)recent.shift();
   if(save)packetRows.push(['packet',a[1],a[2],'','',a[3],a[4],hex,...colors].join(','));
  }
 }
 el('packets').textContent=recent.join('\n');el('packetinfo').textContent=packetCount+' Pakete · '+windows+' Fenster · gemessene Pausen zwischen SPI-Aufrufen: '+(gapUs/1000000).toFixed(2)+' s';
 if(save){el('recinfo').textContent=packetRows.length+' CSV-Zeilen gespeichert';if(packetRows.length>=maxPackets){recording=false;el('recinfo').textContent='Limit erreicht · '+packetRows.length+' Zeilen';}}
}

el('record').onclick=()=>{if(recording||updating)return;frames=[];packetRows=[];recent=[];windows=0;packetCount=0;lastEnd=null;gapUs=0;started=performance.now();deadline=started+Number(el('seconds').value)*1000;recording=true;paused=false;el('pause').textContent='Pause';el('recinfo').textContent='Aufzeichnung läuft – jetzt Fernbedienung drücken';};
el('stop').onclick=()=>{recording=false;el('recinfo').textContent='Gestoppt · '+(decodedMode()?packetRows.length+' CSV-Zeilen':frames.length+' aktive Fenster');};
el('allcsv').onclick=()=>{
 if(recording)return;
 if(decodedMode()){if(packetRows.length)downloadRows(['type,batch,window,begin_us,end_us,separator_sample,bits,hex,r_candidate,g_candidate,b_candidate,w_candidate',...packetRows],'quntis-v3-');return;}
 if(!frames.length)return;
 const rows=['window_id,received_ms,esp_end_us,start_sample,level,duration_samples,duration_us,window_edge'];
 frames.forEach((f,k)=>{let b=f.bytes,n=b.length*8,s=0;for(let i=1;i<=n;i++)if(i===n||level(b,i)!==level(b,s)){rows.push([k,f.ms,f.tick,s,level(b,s),i-s,(i-s)/4,Number(!s||i===n)].join(','));s=i;}});
 const url=URL.createObjectURL(new Blob([rows.join('\n')],{type:'text/csv'}));const a=document.createElement('a');a.href=url;a.download='quntis-record-'+Date.now()+'.csv';a.click();setTimeout(()=>URL.revokeObjectURL(url),1000);
};
el('upload').onclick=async()=>{
 const file=el('bin').files[0];if(!file||recording||updating)return;
 if(!confirm('App-Firmware installieren?'))return;
 updating=true;paused=true;while(busy)await new Promise(r=>setTimeout(r,50));
 const data=new FormData();data.append('firmware',file);
 try{const r=await fetch('/update',{method:'POST',headers:adminHeaders(),body:data});el('otainfo').textContent=await r.text();}catch(e){el('otainfo').textContent='Verbindung unterbrochen – Status nach Neustart prüfen.';}finally{updating=false;}
};
function level(bytes,i){return (bytes[i>>3]>>(7-(i&7)))&1}
function align(bytes){
 let start=0;
 for(let i=1;i<bytes.length*8;i++){
  if(level(bytes,i)===level(bytes,i-1))continue;
  if(i-start>=400 && bytes.length*8-i>=200)return i;
  start=i;
 }
 return -1;
}
function draw(){
 const canvas=el('plot'), w=canvas.clientWidth, h=canvas.clientHeight, d=devicePixelRatio;
 canvas.width=w*d;canvas.height=h*d;
 const ctx=canvas.getContext('2d');ctx.scale(d,d);
 const span=Number(el('span').value), left=33, right=w-54;
 ctx.font='12px system-ui';ctx.fillStyle='#c4d9df';
 for(let j=0;j<=5;j++){
  let x=left+(right-left)*j/5;
  ctx.strokeStyle='#29414d';ctx.beginPath();ctx.moveTo(x,15);ctx.lineTo(x,h-28);ctx.stroke();
  ctx.fillText(String(span*j/5)+' µs',x-9,h-8);
 }
 function trace(frame,color,base){
  if(!frame)return;
  let {bytes,offset}=frame, end=Math.min(span*4,bytes.length*8-offset);
  const y=v=>base-48*v, x=i=>left+(right-left)*i/(span*4);
  let prev=level(bytes,offset);ctx.strokeStyle=color;ctx.fillStyle=color;
  ctx.fillText('1',8,y(1)+4);ctx.fillText('0',8,y(0)+4);
  ctx.beginPath();ctx.moveTo(left,y(prev));
  for(let i=1;i<end;i++){let v=level(bytes,offset+i);if(v!==prev){ctx.lineTo(x(i),y(prev));ctx.lineTo(x(i),y(v));prev=v}}
  ctx.lineTo(x(end),y(prev));ctx.stroke();
 }
 trace(current,'#5aebdc',87);trace(reference,'#ffba78',180);
}
async function poll(){
 if(recording && performance.now()>=deadline){recording=false;el('recinfo').textContent='Fertig · '+(decodedMode()?packetRows.length+' CSV-Zeilen':frames.length+' aktive Fenster');}
 if(!paused && !updating){
  busy=true;
  const wasRecording=recording, session=started;
  try{
   if(decodedMode()){const r=await fetch('/decoded',{cache:'no-store'});if(!r.ok)throw Error(await r.text());const body=await r.text();if(decodedMode())parseBatch(body,wasRecording&&recording&&session===started);}
   else {
   const r=await fetch(wasRecording?'/trigger':'/capture',{cache:'no-store'});if(!r.ok)throw Error(await r.text());
   if(r.status===204){busy=false;setTimeout(poll,0);return;}
   const bytes=new Uint8Array(await r.arrayBuffer());if(bytes.length!==12288)throw Error('Aufnahme unvollständig');
   if(wasRecording && recording && session===started){
    frames.push({bytes,ms:Math.round(performance.now()-started),tick:r.headers.get('X-Capture-Us')||''});
    el('recinfo').textContent=frames.length+' aktive Fenster gespeichert';
    if(frames.length>=maxFrames){recording=false;el('recinfo').textContent='Speicherlimit erreicht · '+frames.length+' Fenster';}
   }
   if(!paused){
    const trigger=align(bytes);current={bytes,offset:Math.max(0,trigger)};
    el('info').textContent='Aufnahme '+(++count)+' · '+(trigger<0?'freilaufend, kein Trigger':'getriggert')+' · '+new Date().toLocaleTimeString();draw();
   }
   }
  }catch(e){el('info').textContent='Keine neue Aufnahme · '+e.message}
  busy=false;
 }
 setTimeout(poll,recording?0:200);
}
el('pause').onclick=()=>{if(recording)return;paused=!paused;el('pause').textContent=paused?'Fortsetzen':'Pause'};
el('ref').onclick=()=>{reference=current;draw()};
el('span').onchange=draw;window.onresize=draw;
el('csv').onclick=()=>{
 if(!current)return;
 const b=current.bytes,n=b.length*8,rows=['start_sample,level,duration_samples,duration_us,window_edge'];
 let s=0;
 for(let i=1;i<=n;i++)if(i===n||level(b,i)!==level(b,s)){
  rows.push([s,level(b,s),i-s,(i-s)/4,Number(!s||i===n)].join(','));s=i;
 }
 const url=URL.createObjectURL(new Blob([rows.join('\n')],{type:'text/csv'}));
 const a=document.createElement('a');a.href=url;a.download='quntis-'+Date.now()+'.csv';a.click();setTimeout(()=>URL.revokeObjectURL(url),1000);
};
async function status(){try{const ip=await (await fetch('/status')).text();el('ip').textContent=ip;if(/^\d+\.\d+\.\d+\.\d+$/.test(ip)){const a=document.createElement('a');a.href='http://'+ip+'/';a.textContent=ip; a.style.color='#5aebdc';el('ip').replaceChildren(a)}}catch{el('ip').textContent='ESP nicht erreichbar'}}
el('form').onsubmit=async e=>{
 e.preventDefault();
 try{const r=await fetch('/wifi',{method:'POST',headers:adminHeaders(),body:new URLSearchParams(new FormData(e.target))});
 el('note').textContent=await r.text();if(r.ok)e.target.reset()}catch{el('note').textContent='Verbindung prüfen'}
};
el('adminBlock').hidden=location.hostname==='192.168.4.1';

function adminHeaders(){return {'X-Quntis-Setup':'1','X-Quntis-Key':el('adminKey').value}}
let chosen=0x77,lastHex='', txBusy=false, txNotice='';
const chNames=['Rot','Grün','Blau','Warmweiß','Helligkeit'], chDefaults=[32,0,0,0,100];
const colorInputs=chNames.map((name,i)=>{const row=document.createElement('label');row.className='chan';const n=document.createElement('span');n.textContent=name;const r=document.createElement('input');r.type='range';r.min=0;r.max=i===4?100:255;r.value=chDefaults[i];const v=document.createElement('span');v.textContent=r.value;row.append(n,r,v);el('channels').append(row);r.oninput=()=>{v.textContent=r.value;renderCommand()};return r});
for(let i=0x70;i<=0x77;i++){const l=document.createElement('label'),r=document.createElement('input');r.type='radio';r.name='address';r.value=i;r.checked=i===chosen;r.onchange=()=>{chosen=i;renderCommand()};l.append(r,i.toString(16));el('addresses').append(l)}
function colorValues(){const bright=Number(colorInputs[4].value)/100;return colorInputs.slice(0,4).map(r=>Math.round(Number(r.value)*bright))}
function hexByte(x){return x.toString(16).padStart(2,'0').toUpperCase()}
function cmd(){return [0x48,chosen,...colorValues()].map(hexByte).join(' ')}
function renderCommand(){el('command').textContent=cmd()}
function buildCurtain(){el('curtain').replaceChildren();const n=el('view').value==='detail'?16:68;for(let i=0;i<n;i++){const col=document.createElement('div');col.className='strand';const label=document.createElement('small');label.textContent=i+1;col.append(label);for(let j=0;j<6;j++){const dot=document.createElement('span');dot.className='led';dot.dataset.col=i;dot.dataset.row=j;dot.title='Strang '+(i+1)+' / LED '+(j+1);if(n===16)dot.textContent=j+1;col.append(dot)}el('curtain').append(col)}}
el('view').onchange=buildCurtain;el('speed').oninput=()=>el('speedval').textContent=el('speed').value;
function animate(){const t=performance.now()/1000*(0.2+Number(el('speed').value)/25),effect=el('effect').value,[r,g,b,w]=colorValues();const color=[Math.min(255,r+w),Math.min(255,g+w*.76),Math.min(255,b+w*.44)];for(const dot of el('curtain').querySelectorAll('.led')){const i=Number(dot.dataset.col),j=Number(dot.dataset.row);let active=(i%8===chosen-0x70),a=1,c='rgb('+color.map(Math.round).join(',')+')';if(effect==='Regenbogen'||effect==='Farbwechsel'){c='hsl('+((t*80+(effect==='Regenbogen'?i*20+j*12:0))%360)+' 90% '+(Number(colorInputs[4].value)/2)+'%)'}if(effect==='Atmen')a=.5+.5*Math.sin(t);if(effect==='Twinkle')a=.12+.88*Math.pow((1+Math.sin(t*3+i*41+j*79))/2,6);if(effect==='Lauflicht')a=(Math.floor(t)%8===i%8)?1:.08;if(effect==='Icicle Drip')a=((Math.floor(t)+i)%6===j)?1:.12;if(effect==='Blinken')a=Math.floor(t)%2;dot.style.background=active?c:'#353535';dot.style.opacity=active?Math.max(.12,a):.6;dot.style.boxShadow=active&&a>.5?'0 0 7px '+c:'none'}}
async function txRequest(path,params){if(txBusy)return;txBusy=true;try{const r=await fetch(path,{method:'POST',headers:{'X-Quntis-Setup':'1'},body:new URLSearchParams(params)});txNotice=await r.text();el('txinfo').textContent=txNotice;if(!r.ok)throw Error(txNotice)}catch(e){el('txinfo').textContent=e.message}finally{txBusy=false}}
function startTx(hex){if(!/^(?:[0-9a-f]{12}|[0-9a-f]{14})$/i.test(hex.replaceAll(' ',''))){el('txinfo').textContent='12 oder 14 Hex-Zeichen erforderlich';return}const seconds=el('duration').value;if(seconds==='0'&&!confirm('Dauerbetrieb erst nach geprüftem Kurztest, Gate und Versorgung. Wirklich starten?'))return;txRequest('/tx/start',{hex,period:el('period').value,seconds,confirm:seconds==='0'?'1':'0'})}
el('useColor').onclick=()=>el('hex').value=cmd();el('useLast').onclick=()=>{if(lastHex)el('hex').value=lastHex.match(/../g).join(' ')};el('sendColor').onclick=()=>{if(el('effect').value!=='Statisch'){el('txinfo').textContent='Nur Statisch wird an die Hardware gesendet. Andere Effekte sind Vorschau.';return}startTx(cmd())};el('sendHex').onclick=()=>startTx(el('hex').value);el('txstop').onclick=()=>txRequest('/tx/stop',{});
async function txPoll(){try{const r=await fetch('/tx/status',{cache:'no-store'});if(!r.ok)return;const x=await r.json();lastHex=x.last;if(!txBusy)el('txinfo').textContent=(x.ready?(x.active?'Aktiv · '+x.hex:'Aus'):'RMT nicht bereit')+(txNotice?' · '+txNotice:'')}catch{}};
renderCommand();buildCurtain();setInterval(animate,100);setInterval(txPoll,2000);txPoll();

status();setInterval(status,4000);poll();
</script></html>)QUNTIS";
