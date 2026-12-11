// page.h - the finder web page
#pragma once
#include <Arduino.h>

static const char FINDER_PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Finder</title>
<style>
:root{--bg:#f4f1ea;--card:#fff;--ink:#1b1b1b;--mut:#6b675f;--red:#c8281e;--line:#ddd7cb}
@media(prefers-color-scheme:dark){:root{--bg:#161513;--card:#22211e;--ink:#eee9df;--mut:#a39d91;--line:#3a3833}}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--ink);font:16px/1.4 system-ui,sans-serif}
main{max-width:520px;margin:auto;padding:16px}
h1{font-size:22px;margin:4px 0 12px}
.card{background:var(--card);border:1px solid var(--line);border-radius:12px;padding:14px;margin-bottom:14px}
button{font:inherit;border:0;border-radius:10px;padding:14px;background:var(--ink);color:var(--bg);cursor:pointer;width:100%}
button.find{background:var(--red);color:#fff;font-size:20px;padding:26px;font-weight:700}
button.alt{background:transparent;color:var(--ink);border:1px solid var(--line);padding:9px}
input,select{background:var(--bg);color:var(--ink);border:1px solid var(--line);border-radius:8px;padding:8px;font:inherit;width:100%}
.row{display:flex;gap:8px;align-items:center;margin-top:8px}
.sub{color:var(--mut);font-size:13px}
#bar{height:10px;background:var(--line);border-radius:5px;overflow:hidden;margin-top:10px}
#bar i{display:block;height:100%;width:0;background:var(--red);transition:width .1s}
</style></head><body><main>
<h1>Finder</h1>
<div class="card">
<button class="find" id="bFind">FIND ME</button>
<div id="state" class="sub" style="margin-top:10px">idle</div>
<div id="bar"><i></i></div>
<div class="sub" id="level">level 0</div>
</div>
<div class="card">
<div class="sub">Clap sensitivity (lower = more sensitive)</div>
<div class="row"><input type="range" id="thr" min="20" max="95" value="70"><span id="thrv" class="sub">70</span></div>
<div class="row"><button class="alt" id="bThr">Save</button></div>
</div>
<div class="card">
<div class="sub">Wi-Fi</div>
<div class="row"><input id="ssid" placeholder="Network name"></div>
<div class="row"><input id="pass" placeholder="Password" type="password"></div>
<div class="row"><button class="alt" id="bWifi">Join network</button></div>
<div class="sub" id="wifi" style="margin-top:8px">-</div>
</div>
<div class="card"><div class="sub" id="info">-</div></div>
<script>
const $=id=>document.getElementById(id);
const post=(u,b)=>fetch(u,{method:'POST',body:b}).then(r=>r.json());
$('bFind').onclick=()=>post('/api/find',new URLSearchParams({seconds:10})).then(()=>poll());
$('bThr').onclick=()=>post('/api/threshold',new URLSearchParams({value:$('thr').value}));
$('thr').oninput=()=>$('thrv').textContent=$('thr').value;
$('bWifi').onclick=()=>post('/api/wifi',new URLSearchParams({ssid:$('ssid').value,pass:$('pass').value}))
  .then(j=>{$('wifi').textContent=j.ok?'Saved, reconnecting...':'Error';});
async function poll(){
  try{
    const s=await (await fetch('/api/status')).json();
    $('state').textContent=s.playing?'ringing':(s.triggered?'clap heard':'idle');
    $('bar').firstElementChild.style.width=Math.min(100,s.level)+'%';
    $('level').textContent='level '+s.level+'  |  threshold '+s.threshold;
    $('thr').value=s.threshold;$('thrv').textContent=s.threshold;
    $('wifi').textContent=s.ip?('joined, '+s.ip+'  ('+s.rssi+' dBm)'):'access point Finder-Setup';
    $('info').textContent=s.name+' '+s.version;
  }catch(e){}
}
poll();setInterval(poll,1000);
</script></main></body></html>)HTML";
