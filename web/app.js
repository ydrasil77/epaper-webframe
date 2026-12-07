
const W=296,H=128,$=id=>document.getElementById(id),cv=$('cv'),cx=cv.getContext('2d',{willReadFrequently:true});
let src=null, frameBytes=null;
const msg=t=>$('msg').textContent=t;
const api=(p,body)=>fetch(p,{method:'POST',body}).then(async r=>{const j=await r.json().catch(()=>({}));if(!r.ok)throw new Error(j.error||r.status);return j});

function drawSource(img){
  cx.fillStyle='#fff';cx.fillRect(0,0,W,H);
  if(img){const iw=img.displayWidth||img.naturalWidth||img.width,ih=img.displayHeight||img.naturalHeight||img.height;
    const s=$('fit').value=='cover'?Math.max(W/iw,H/ih):Math.min(W/iw,H/ih);
    const w=iw*s,h=ih*s;cx.imageSmoothingQuality='high';cx.drawImage(img,(W-w)/2,(H-h)/2,w,h);}
  const t=$('txt').value;if(t){const sz=+$('tsize').value;cx.font=`bold ${sz}px system-ui,sans-serif`;
    cx.textAlign='center';cx.textBaseline='middle';const y={t:sz*.6+4,c:H/2,b:H-sz*.6-4}[$('tpos').value];
    if($('tcol').value!='#fff'){cx.lineWidth=Math.max(2,sz/8);cx.strokeStyle='#fff';cx.strokeText(t,W/2,y);}
    cx.fillStyle=$('tcol').value;cx.fillText(t,W/2,y);}
}

// Convert canvas to 3-colour + packed planes. Returns Uint8Array(9472): black plane then red plane.
function quantize(){
  const d=cx.getImageData(0,0,W,H),p=d.data,n=W*H,buf=new Float32Array(n*3);
  const b=+$('bri').value,c=+$('con').value,cf=(259*(c+255))/(255*(259-c));
  for(let i=0;i<n;i++)for(let k=0;k<3;k++)buf[i*3+k]=cf*(p[i*4+k]+b-128)+128;
  const bwr=$('mode').value=='bwr',rk=+$('redk').value/50;
  const pal=bwr?[[255,255,255],[0,0,0],[255,0,0]]:[[255,255,255],[0,0,0]];
  const out=new Uint8Array(n),dith=$('dither').checked;
  for(let y=0;y<H;y++)for(let x=0;x<W;x++){
    const i=y*W+x,r=buf[i*3],g=buf[i*3+1],bl=buf[i*3+2];let best=0,bd=1e12;
    for(let k=0;k<pal.length;k++){let dr=r-pal[k][0],dg=g-pal[k][1],db=bl-pal[k][2];
      let dd=dr*dr*.3+dg*dg*.59+db*db*.11;if(k==2)dd/=rk*rk+0.01;if(dd<bd){bd=dd;best=k}}
    out[i]=best;
    if(dith){const er=[r-pal[best][0],g-pal[best][1],bl-pal[best][2]];
      const sp=(xx,yy,f)=>{if(xx<0||xx>=W||yy>=H)return;const j=(yy*W+xx)*3;for(let k=0;k<3;k++)buf[j+k]+=er[k]*f};
      sp(x+1,y,7/16);sp(x-1,y+1,3/16);sp(x,y+1,5/16);sp(x+1,y+1,1/16);}
  }
  const rot=$('rot').checked,RB=37,P=RB*H,fb=new Uint8Array(P*2),img=cx.createImageData(W,H);
  for(let y=0;y<H;y++)for(let x=0;x<W;x++){
    const v=out[rot?(H-1-y)*W+(W-1-x):y*W+x],bi=y*RB+(x>>3),m=0x80>>(x&7);
    if(v==1)fb[bi]|=m;else if(v==2)fb[P+bi]|=m;
    const col=[[255,255,255],[0,0,0],[200,30,30]][v],o=(y*W+x)*4;img.data.set([...col,255],o);
  }
  cx.putImageData(img,0,0);return fb;
}

function render(){drawSource(src);frameBytes=quantize();}
function loadImg(file){return new Promise((ok,err)=>{const u=URL.createObjectURL(file),i=new Image();i.onload=()=>ok(i);i.onerror=err;i.src=u;});}
$('file').onchange=async e=>{if(!e.target.files[0])return;src=await loadImg(e.target.files[0]);render();};
['mode','fit','dither','rot','bri','con','redk','txt','tcol','tsize','tpos'].forEach(id=>$(id).addEventListener('input',render));


// Upload a 9472-byte frame in 2 KB pieces: a single large POST can exceed
// the small HTTP receive window of the device on a weak Wi-Fi link.
async function sendFrame(fb,url){
  const CH=1536;
  const b64=(u8)=>{let s='';for(let i=0;i<u8.length;i++)s+=String.fromCharCode(u8[i]);return btoa(s);};
  for(let off=0;off<fb.length;off+=CH){
    const r=await fetch('/api/frame/chunk?off='+off,{method:'POST',headers:{'Content-Type':'text/plain'},
      body:b64(fb.subarray(off,off+CH))});
    if(!r.ok) throw new Error('chunk '+off);
  }
  const r=await fetch(url,{method:'POST'});
  const j=await r.json().catch(()=>({}));
  if(!r.ok) throw new Error(j.error||r.status);
  return j;
}

const blob=b=>{const f=new FormData();f.append('f',new Blob([b],{type:'application/octet-stream'}),'frame.bin');return f;};
$('bShow').onclick=async()=>{render();try{await sendFrame(frameBytes,'/api/show');msg('Sent – the screen will flash for ~20 s.');}catch(e){msg('Error: '+e.message)}poll();};
$('bAdd').onclick=async()=>{render();try{const j=await sendFrame(frameBytes,'/api/frames');msg('Frame stored ('+j.frames+' total).');}catch(e){msg('Error: '+e.message)}poll();};

// GIF / multi-image import → frames
async function* frames(files,max){
  if(files.length==1&&'ImageDecoder' in window&&/gif|webp|png/.test(files[0].type)){
    const dec=new ImageDecoder({data:files[0].stream(),type:files[0].type});await dec.tracks.ready;
    const total=dec.tracks.selectedTrack.frameCount||1,step=Math.max(1,Math.ceil(total/max));
    for(let i=0;i<total;i+=step){const {image}=await dec.decode({frameIndex:i});yield image;image.close();}
  } else for(const f of [...files].slice(0,max)) yield await loadImg(f);
}
$('bGif').onclick=async()=>{const fs=$('gif').files;if(!fs.length)return msg('Choose a GIF or several images first.');
  $('bGif').disabled=true;let n=0;
  try{for await(const img of frames(fs,+$('gmax').value)){drawSource(img);const fb=quantize();await sendFrame(fb,'/api/frames');msg('Uploaded frame '+(++n));}
    msg(n+' frames stored. Press Play.');}catch(e){msg('Error: '+e.message)}
  $('bGif').disabled=false;poll();};

$('bPlay').onclick=()=>api('/api/play?interval='+$('iv').value).then(()=>msg('Playing.')).catch(e=>msg('Error: '+e.message)).then(poll);
$('bStop').onclick=()=>api('/api/stop').then(poll);
$('bClrF').onclick=()=>confirm('Delete all stored frames?')&&api('/api/frames/clear').then(()=>msg('Frames deleted.')).then(poll);
$('bClr').onclick=()=>api('/api/clear').then(()=>msg('Clearing screen…')).then(poll);
$('bInfo').onclick=()=>api('/api/info').then(poll);
$('showIp').onchange=e=>api('/api/settings?showIp='+(e.target.checked?1:0));

async function poll(){try{const s=await (await fetch('/api/status')).json();
  $('sBat').textContent=s.pct<0?'USB':s.pct+'% · '+s.vbat.toFixed(2)+'V';
  $('sState').textContent=s.busy?'refreshing':(s.playing?'playing':'idle');
  $('sFrames').textContent=s.frames+' / '+s.maxFrames;$('showIp').checked=s.showIp;
  $('netInfo').textContent=(s.mode=='ble'?'Bluetooth only, Wi-Fi radio off':(s.ap?'Access point "'+s.ssid+'" - '+s.ip:'Joined "'+s.ssid+'" - '+s.ip))
    +'  |  USB '+(s.usb?'ready':'not connected')+'  |  BLE '+(s.ble?'on':'off');
  $('iv').min=s.minInterval;if(document.activeElement!=$('iv'))$('iv').value=s.interval;if(window.onStatus)window.onStatus(s);}catch(e){}}
poll();setInterval(poll,4000);render();


const jurl=(u)=>fetch(u,{method:'POST'}).then(r=>r.json());
$('bWifi').onclick=()=>{const ssid=$('ssid').value.trim();if(!ssid)return msg('Enter the Wi-Fi name');
  fetch('/api/wifi',{method:'POST',body:new URLSearchParams({ssid:ssid,pass:$('pass').value})})
    .then(r=>r.json()).then(j=>{msg(j.ok?'Saved. Reconnecting now.':'Error: '+(j.error||'failed'));poll();})
    .catch(e=>msg('Error: '+e.message));};
$('bHotspot').onclick=()=>{if(confirm('Start the setup hotspot? The frame leaves the current Wi-Fi. Connect to EPaper-Frame / epaper123 and open http://192.168.4.1'))
  fetch('/api/ap?on=1',{method:'POST'}).then(()=>msg('Hotspot started: EPaper-Frame / epaper123'));};
$('bBleMode').onclick=()=>jurl('/api/mode?ble=1').then(()=>{msg('Bluetooth-only mode. Wi-Fi is stopped.');poll();});
$('bWifiMode').onclick=()=>jurl('/api/mode?ble=0').then(()=>{msg('Wi-Fi mode.');poll();});
$('bAp').onclick=()=>jurl('/api/ap').then(j=>{msg(j.ok?('Setup network "'+j.ssid+'" password '+j.pass+'. Join it and open http://192.168.4.1'):'failed');poll();});


const PRESETS={0:["Austria","England","France","Germany","Italy","Russia","Turkey"],
               1:["Terran","Mechanema","Hydran","Planta","Descendants","Orion"],
               2:["Red","Blue","White","Orange"]};
let gameLoaded=false;

function playerRow(name,score){
  const row=document.createElement('div');row.className='row';row.style.marginTop='6px';
  row.innerHTML='<input type="text" class="pname" value="'+name.replace(/"/g,'&quot;')+'" style="flex:2">'
    +'<input type="number" class="pscore" value="'+score+'" style="width:80px">'
    +'<button class="alt prem">&times;</button>';
  row.querySelector('.prem').onclick=()=>row.remove();
  $('players').appendChild(row);
}
function loadPlayers(list){
  $('players').innerHTML='';
  list.forEach(p=>playerRow(p.n,p.s));
}
$('bPreset').onclick=()=>{const t=+$('gtype').value;loadPlayers(PRESETS[t].map(n=>({n,s:0})));};

$('modeRow').querySelectorAll('button').forEach(b=>b.onclick=()=>{
  fetch('/api/screen?value='+b.dataset.mode,{method:'POST'})
   .then(r=>r.json()).then(()=>{msg('Mode: '+b.dataset.mode);poll();});
});
$('rot').onchange=()=>fetch('/api/setup',{method:'POST',body:new URLSearchParams({rotation:$('rot').value})})
  .then(()=>msg('Rotation saved. The screen redraws now.'));
$('tz').onchange=()=>fetch('/api/setup',{method:'POST',body:new URLSearchParams({tz:$('tz').value})})
  .then(()=>msg('Time zone saved.'));
$('bCity').onclick=()=>{const n=$('city').value.trim();if(!n)return msg('Enter a city');
  msg('Looking up '+n+' ...');
  fetch('/api/geocode?name='+encodeURIComponent(n),{method:'POST'})
   .then(r=>r.json()).then(j=>{if(j.ok){msg('Location: '+j.place);poll();}else msg('Not found: '+n);})
   .catch(e=>msg('Lookup failed: '+e.message));};
$('bWeather').onclick=()=>fetch('/api/weather',{method:'POST'})
  .then(r=>r.json()).then(j=>msg(j.ok?'Weather updated.':'Weather failed (Wi-Fi?).'));
$('bGame').onclick=()=>{
  const players=[...$('players').querySelectorAll('.row')].map(r=>({
    n:r.querySelector('.pname').value, s:+r.querySelector('.pscore').value||0}));
  fetch('/api/game',{method:'POST',headers:{'Content-Type':'application/json'},
    body:JSON.stringify({type:+$('gtype').value,round:+$('ground').value||1,players})})
   .then(()=>{msg('Scoreboard saved.');poll();});
};

$('bOtaUrl').onclick=()=>{const u=$('otaUrl').value.trim();
  fetch('/api/ota/url',{method:'POST',body:new URLSearchParams({url:u})})
   .then(()=>msg('Update URL saved.'));};
$('bOtaCheck').onclick=()=>fetch('/api/ota/check',{method:'POST'}).then(()=>{msg('Checking for updates...');setTimeout(poll,1500);});
$('bOtaInstall').onclick=()=>{if(!confirm('Download and install the update? The frame reboots.'))return;
  fetch('/api/ota/check?install=1',{method:'POST'}).then(()=>msg('Installing. The frame reboots when it is done.'));};
$('otaAuto').onchange=()=>fetch('/api/ota/url',{method:'POST',body:new URLSearchParams({auto:$('otaAuto').checked?1:0})})
  .then(()=>msg('Automatic updates ' + ($('otaAuto').checked?'on':'off') + '.'));
$('bOtaUpload').onclick=()=>{
  const f=$('otaFile').files[0];
  if(!f)return msg('Choose a .bin file first');
  if(!confirm('Flash ' + f.name + ' (' + Math.round(f.size/1024) + ' KB)? The frame reboots.'))return;
  const fd=new FormData();fd.append('f',f,'firmware.bin');
  msg('Uploading firmware...');
  fetch('/api/ota/upload',{method:'POST',body:fd})
   .then(r=>r.json()).then(j=>msg(j.ok?'Firmware written, rebooting.':'Upload failed: '+(j.error||'')))
   .catch(e=>msg('Upload failed: '+e.message));
};
window.onOta=function(o){
  $('otaUrl').value=o.url||'';
  $('otaAuto').checked=!!o.auto;
  let t='current '+o.current;
  if(o.busy)t+=' | working...';
  else if(o.error)t+=' | '+o.error;
  else if(o.available)t+=' | '+o.latest+' available';
  else if(o.message)t+=' | '+o.message;
  $('otaInfo').textContent=t;
};

window.onStatus=function(s){
  try{
    if(s.ota)window.onOta(s.ota);
    $('modeRow').querySelectorAll('button').forEach(b=>
      b.style.fontWeight=b.dataset.mode===s.screen?'700':'400');
    $('modeRow').querySelectorAll('button').forEach(b=>
      b.classList.toggle('red',b.dataset.mode===s.screen));
    $('modeInfo').textContent=(s.busy?'drawing... | ':'')+'mode '+s.screen+' | '+s.place+(s.weather.ok?(' | '+s.weather.temp+' C '+s.weather.text):'');
    $('rot').value=String(s.rotation);
    if(!$('city').value)$('city').placeholder=s.place||'City for clock and weather';
    if(!gameLoaded){gameLoaded=true;$('gtype').value=String(s.game.type);$('ground').value=s.game.round;loadPlayers(s.game.players);}
    $('wInfo').textContent=s.weather.ok?(s.weather.temp+' C, '+s.weather.text+', rain '+s.weather.precip+'%'):'no weather data';
  }catch(e){}
};
