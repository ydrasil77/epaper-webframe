// page.h - the finder web page
#pragma once
#include <Arduino.h>

static const char FINDER_PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Finder</title>
<style>
:root{--bg:#f4f1ea;--card:#fff;--ink:#1b1b1b;--mut:#6b675f;--red:#c8281e;--line:#ddd7cb;--ok:#2f7d4f}
@media(prefers-color-scheme:dark){:root{--bg:#161513;--card:#22211e;--ink:#eee9df;--mut:#a39d91;--line:#3a3833;--ok:#5fbf85}}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--ink);font:16px/1.4 system-ui,sans-serif}
main{max-width:520px;margin:auto;padding:16px}
h1{font-size:22px;margin:4px 0 12px}
h2{font-size:16px;margin:0 0 6px}
.card{background:var(--card);border:1px solid var(--line);border-radius:12px;padding:14px;margin-bottom:14px}
button{font:inherit;border:0;border-radius:10px;padding:12px;background:var(--ink);color:var(--bg);cursor:pointer}
button.find{background:var(--red);color:#fff;font-size:20px;padding:26px;font-weight:700;width:100%}
button.stop{background:transparent;color:var(--red);border:2px solid var(--red);width:100%;margin-top:10px;font-weight:700}
button.alt{background:transparent;color:var(--ink);border:1px solid var(--line);padding:8px}
button.on{background:var(--ok);color:#fff;border:1px solid var(--ok)}
input,select{background:var(--bg);color:var(--ink);border:1px solid var(--line);border-radius:8px;padding:8px;font:inherit;width:100%}
.row{display:flex;gap:8px;align-items:center;margin-top:8px}
.row>button{flex:1}
.sub{color:var(--mut);font-size:13px}
.snd{border:1px solid var(--line);border-radius:10px;padding:10px;margin-top:10px}
.snd h3{margin:0 0 6px;font-size:15px}
.nets{margin-top:8px}
.net{display:flex;justify-content:space-between;align-items:center;padding:8px 10px;border:1px solid var(--line);border-radius:8px;margin-top:6px;cursor:pointer;font-size:14px}
.net:hover{border-color:var(--ink)}
.net b{font-weight:600}
#bar{height:10px;background:var(--line);border-radius:5px;overflow:hidden;margin-top:10px}
#bar i{display:block;height:100%;width:0;background:var(--red);transition:width .1s}
.big{font-size:30px;font-weight:700;letter-spacing:1px}
</style></head><body><main>
<h1>Finder</h1>

<div class="card">
<button class="find" id="bFind">FIND ME</button>
<button class="stop" id="bStop">STOP</button>
<div id="state" class="sub" style="margin-top:10px">idle</div>
<div id="bar"><i></i></div>
<div class="sub" id="level">level 0</div>
</div>

<div class="card">
<h2>Volume</h2>
<div class="row"><input type="range" id="vol" min="5" max="100" value="60"><span id="volv" class="sub">60 %</span></div>
<div class="row"><button class="alt" id="volTest">Test volume</button><button class="alt" id="volSave">Save</button></div>
<div class="sub">Applies to every sound: melody, clap answer, low battery and the alarm.</div>
</div>

<div class="card">
<h2>Wake alarm</h2>
<div class="row"><span class="sub" style="flex:1">Time</span><span class="big" id="clock">--:--</span></div>
<div class="row"><input type="time" id="alarmTime" value="07:00"><button class="alt" id="alarmSet" style="flex:0 0 90px">Set</button></div>
<div class="row"><button id="alarmToggle">Alarm off</button></div>
<div class="row"><select id="tz"></select></div>
<div class="sub" id="alarmInfo" style="margin-top:8px">-</div>
<div class="sub" style="margin-top:8px">A clap stops the alarm. The STOP button also stops it.</div>
<div class="snd"><h3>Wake sound</h3>
<div class="sub" id="wakeInfo">no file, built-in melody</div>
<div class="row"><input type="file" id="wakeFile" accept="audio/*"></div>
<div class="row"><button id="wakeUp">Upload</button><button class="alt" id="wakeTest">Test</button><button class="alt" id="wakeClr">Clear</button></div>
</div>
</div>

<div class="card">
<div class="sub">Clap sensitivity (lower = more sensitive)</div>
<div class="row"><input type="range" id="thr" min="20" max="95" value="70"><span id="thrv" class="sub">70</span></div>
<div class="row"><button class="alt" id="bThr">Save</button></div>
</div>

<div class="card">
<h2>Sounds</h2>
<div class="sub">Any audio file; the browser converts it to 16 kHz mono.</div>

<div class="snd"><h3>Clap answer</h3>
<div class="sub" id="clapInfo">no file</div>
<div class="row"><input type="file" id="clapFile" accept="audio/*"></div>
<div class="row"><button id="clapUp">Upload</button><button class="alt" id="clapTest">Test</button><button class="alt" id="clapClr">Clear</button></div>
</div>

<div class="snd"><h3>Low battery</h3>
<div class="sub" id="lowInfo">no file</div>
<div class="row"><input type="file" id="lowFile" accept="audio/*"></div>
<div class="row"><button id="lowUp">Upload</button><button class="alt" id="lowTest">Test</button><button class="alt" id="lowClr">Clear</button></div>
</div>
<div class="sub" id="fsInfo" style="margin-top:10px">-</div>
</div>

<div class="card">
<div class="sub">Battery monitor (needs a divider to an ADC pin)</div>
<div class="row"><select id="batPin"></select><input type="number" id="batMv" value="3400" min="500" max="5000"></div>
<div class="row"><button class="alt" id="batSave">Save</button><button class="alt" id="batTest">Test sound</button></div>
<div class="sub" id="batNow" style="margin-top:8px">-</div>
</div>

<div class="card">
<h2>Wi-Fi</h2>
<div class="sub">The finder always keeps its own hotspot (Finder-Setup), so this page works even without a home network. Joining a network adds a second address.</div>
<div class="row"><button class="alt" id="bScan">Scan networks</button><button class="alt" id="bForget">Forget network</button></div>
<div id="nets"></div>
<div class="row"><input id="ssid" placeholder="Network name"></div>
<div class="row"><input id="pass" placeholder="Password" type="password"></div>
<div class="row"><button id="bWifi">Join network</button></div>
<div class="sub" id="wifi" style="margin-top:8px">-</div>
</div>
<div class="card"><div class="sub" id="info">-</div></div>

<script>
const $=id=>document.getElementById(id);
const post=(u,b)=>fetch(u,{method:'POST',body:b||''}).then(r=>r.json());

$('bFind').onclick=()=>post('/api/find',new URLSearchParams({seconds:10})).then(poll);
$('bStop').onclick=()=>post('/api/stop').then(poll);
$('bThr').onclick=()=>post('/api/threshold',new URLSearchParams({value:$('thr').value}));
$('thr').oninput=()=>$('thrv').textContent=$('thr').value;

$('vol').oninput=()=>$('volv').textContent=$('vol').value+' %';
$('volSave').onclick=()=>post('/api/volume',new URLSearchParams({value:$('vol').value}));
$('volTest').onclick=()=>post('/api/test/volume',new URLSearchParams({value:$('vol').value})).then(poll);

// Alarm
let alarmOn=false;
$('alarmSet').onclick=()=>{
  const [h,m]=($('alarmTime').value||'07:00').split(':');
  post('/api/alarm',new URLSearchParams({h:h,m:m})).then(poll);
};
$('alarmToggle').onclick=()=>post('/api/alarm',new URLSearchParams({on:alarmOn?0:1})).then(poll);
$('tz').onchange=()=>post('/api/alarm',new URLSearchParams({tz:$('tz').value}));
const TZS=[-12,-11,-10,-9,-8,-7,-6,-5,-4,-3,-2,-1,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14];
TZS.forEach(v=>{const o=document.createElement('option');o.value=v;
  o.textContent='UTC'+(v>=0?'+':'')+v; $('tz').appendChild(o);});

$('bWifi').onclick=()=>post('/api/wifi',new URLSearchParams({ssid:$('ssid').value,pass:$('pass').value}))
  .then(j=>{$('wifi').textContent=j.ok?'Saved, reconnecting...':'Error';});
$('bForget').onclick=()=>{if(confirm('Forget the saved home network?'))post('/api/forget');};
$('bScan').onclick=async()=>{
  const box=$('nets');box.innerHTML='<div class="sub" style="margin-top:8px">scanning...</div>';
  try{
    const list=await (await fetch('/api/scan')).json();
    if(!list.length){box.innerHTML='<div class="sub" style="margin-top:8px">no networks found</div>';return;}
    box.innerHTML='';
    list.sort((a,b)=>b.rssi-a.rssi).forEach(n=>{
      const d=document.createElement('div');d.className='net';
      const name=document.createElement('b');name.textContent=n.ssid||'(hidden)';
      const meta=document.createElement('span');meta.className='sub';
      meta.textContent=(n.enc?'locked':'open')+'  '+n.rssi+' dBm';
      d.appendChild(name);d.appendChild(meta);
      d.onclick=()=>{
        $('ssid').value=n.ssid;if(!n.enc){$('pass').value='';}
        box.querySelectorAll('.net').forEach(e=>e.style.borderColor='');
        d.style.borderColor='var(--ink)';
        $('pass').focus();
      };
      box.appendChild(d);
    });
  }catch(e){box.innerHTML='<div class="sub" style="margin-top:8px">scan failed</div>';}
};

// Convert any audio file to 16 kHz mono 16-bit PCM in the browser.
async function toPcm(file){
  const data=await file.arrayBuffer();
  const probe=new OfflineAudioContext(1,1,16000);
  const audio=await probe.decodeAudioData(data);
  const off=new OfflineAudioContext(1,Math.ceil(audio.duration*16000),16000);
  const src=off.createBufferSource();src.buffer=audio;src.connect(off.destination);src.start();
  const rendered=await off.startRendering();
  const ch=rendered.getChannelData(0);
  let peak=0;for(let i=0;i<ch.length;i++){const v=Math.abs(ch[i]);if(v>peak)peak=v;}
  const gain=peak>0.7?0.7/peak:1;
  const pcm=new Int16Array(ch.length);
  for(let i=0;i<ch.length;i++)pcm[i]=Math.max(-1,Math.min(1,ch[i]*gain))*32767;
  return new Blob([pcm.buffer],{type:'application/octet-stream'});
}
async function upload(kind,input){
  const f=$(input).files[0];if(!f)return alert('Choose a file first');
  try{
    const pcm=await toPcm(f);
    $('fsInfo').textContent='converting...';
    const fd=new FormData();fd.append('f',pcm,f.name+'.pcm');
    const r=await fetch('/api/sound/'+kind,{method:'POST',body:fd});
    const j=await r.json();
    if(!j.ok)alert('Upload failed');
    poll();
  }catch(e){alert('Could not decode that audio: '+e.message);}
}
$('clapUp').onclick=()=>upload('clap','clapFile');
$('lowUp').onclick=()=>upload('lowbat','lowFile');
$('wakeUp').onclick=()=>upload('wake','wakeFile');
$('clapTest').onclick=()=>post('/api/test/clap').then(poll);
$('lowTest').onclick=()=>post('/api/test/lowbat').then(poll);
$('wakeTest').onclick=()=>post('/api/test/wake').then(poll);
$('clapClr').onclick=()=>post('/api/clear/clap').then(poll);
$('lowClr').onclick=()=>post('/api/clear/lowbat').then(poll);
$('wakeClr').onclick=()=>post('/api/clear/wake').then(poll);
$('batSave').onclick=()=>post('/api/battery',new URLSearchParams({pin:$('batPin').value,mv:$('batMv').value}));
$('batTest').onclick=()=>post('/api/test/lowbat');

let pinsFilled=false;
function fillPins(sel){
  if(pinsFilled)return;pinsFilled=true;
  $('batPin').innerHTML='<option value="-1">disabled</option>'+
    [...Array(11).keys()].map(i=>'<option value="'+i+'">GPIO '+i+'</option>').join('');
  $('batPin').value=String(sel);
}
const secs=n=>Math.round(n/2/16000*10)/10+' s';

let pollBusy=false;
async function poll(){
  if(pollBusy)return;
  pollBusy=true;
  try{
    const s=await (await fetch('/api/status')).json();
    $('state').textContent=s.waking?'WAKE ALARM':(s.playing?'ringing':(s.triggered?'clap heard':'idle'));
    $('bar').firstElementChild.style.width=Math.min(100,s.level)+'%';
    $('level').textContent='level '+s.level+'  |  threshold '+s.threshold;
    $('thr').value=s.threshold;$('thrv').textContent=s.threshold;
    $('vol').value=s.volume;$('volv').textContent=s.volume+' %';
    $('clock').textContent=s.clock;
    alarmOn=s.alarmOn;
    $('alarmToggle').textContent=alarmOn?'Alarm on':'Alarm off';
    $('alarmToggle').className=alarmOn?'on':'';
    if(document.activeElement!==$('alarmTime'))
      $('alarmTime').value=String(s.alarmH).padStart(2,'0')+':'+String(s.alarmM).padStart(2,'0');
    $('tz').value=String(s.tz);
    $('alarmInfo').textContent=(s.timeOk?'clock set by internet':'waiting for internet time')+
      ' | rings at '+String(s.alarmH).padStart(2,'0')+':'+String(s.alarmM).padStart(2,'0');
    $('clapInfo').textContent=s.clapSize?('stored, '+secs(s.clapSize)):'no file, built-in melody';
    $('lowInfo').textContent=s.lowbatSize?('stored, '+secs(s.lowbatSize)):'no file, double beep';
    $('wakeInfo').textContent=s.wakeSize?('stored, '+secs(s.wakeSize)):'no file, built-in melody';
    $('fsInfo').textContent='flash used '+Math.round(s.fsUsed/1024)+' of '+Math.round(s.fsTotal/1024)+' KB';
    fillPins(s.batPin);
    $('batMv').value=s.batMv;
    $('batNow').textContent=s.batPin<0?'monitor disabled':('GPIO '+s.batPin+': '+s.batNow+' mV (limit '+s.batMv+')');
    $('wifi').textContent = s.home
      ? (s.ip ? ('home: '+s.home+' at '+s.ip+'  ('+s.rssi+' dBm)  |  also http://finder.local')
              : ('saved '+s.home+', not joined yet  |  setup hotspot still on 192.168.4.1'))
      : 'no home network yet  |  setup hotspot on 192.168.4.1';
    $('info').textContent=s.name+' '+s.version+(s.audio?'':' | audio init failed');
  }catch(e){}
  finally{pollBusy=false;}
}
poll();setInterval(poll,1000);
</script></main></body></html>)HTML";
