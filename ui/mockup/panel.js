/* Murmuration device twin: the real FM-1 front panel (layout from fm1-emu's panel.rs) with a live 240x240 LCD
   and all 41 LEDs. The #device block can later be swapped for the live emulator iframe (?fw=...&embed=1). */
(function(){
const P = window.MP = {};
const rgb=(c,a=1)=>`rgba(${c[0]|0},${c[1]|0},${c[2]|0},${a})`, hex=h=>[parseInt(h.slice(1,3),16),parseInt(h.slice(3,5),16),parseInt(h.slice(5,7),16)];
const mix=(a,b,t)=>[a[0]+(b[0]-a[0])*t,a[1]+(b[1]-a[1])*t,a[2]+(b[2]-a[2])*t];
// ---- real panel geometry (1280x820 units) ----
const ENCS=[['SELECT',250,135,44,'scale'],['PRESETS',110,295,44,'seed'],['ALGORITHM',250,295,44,'density'],
  ['KNOB1',935,120,36,'drift'],['KNOB2',1027,120,36,'settle'],['KNOB3',1119,120,36,'gravity'],['KNOB4',1211,120,36,'bloom']];
const POT=[110,135,44];
const BTNS=[['OCT-',0,62,398,112,44],['OCT+',1,186,398,112,44]];
[['FX','SCL','ENV','LFO','EDIT','GLO'],['HOME','SAVE','ARP','SEQ','PLAY','REC']].forEach((row,r)=>row.forEach((n,i)=>BTNS.push([n,2+r*6+i,906+i*58,232+r*76,50,64])));
const KEYS=[]; const whites=[0,2,4,6,7,9,11,12,14,16,18,19,21,23,24,26];
whites.forEach((n,i)=>KEYS.push({n,x:61+i*73,y:680,w:62,h:106,b:false}));
[[1,0],[3,1],[5,2],[8,4],[10,5],[13,7],[15,8],[17,9],[20,11],[22,12],[25,14]].forEach(([n,a])=>{const c=61+(a+1)*73-5;KEYS.push({n,x:c-31,y:574,w:62,h:94,b:true});});
const LCD=[370,42,480,480];
P.ENCS=ENCS;
// ---- LED state ----
const keyLed=new Float32Array(27), keyHit=new Float32Array(27), btnLed=new Float32Array(14);
P.edit=false; let flashBtn=new Float32Array(14);
// ---- LCD (240x240, true pixels) ----
const lcd=document.createElement('canvas'); lcd.width=240; lcd.height=240; lcd.className='lcd'; lcd.setAttribute('aria-label','FM-1 screen, 240 by 240 pixels');
const lx=lcd.getContext('2d');
const panel=document.createElement('canvas'); panel.width=1280; panel.height=820; panel.className='panel'; panel.title='Click to open the full-size FM-1 panel';
const px=panel.getContext('2d');
const dev=document.getElementById('device');
dev.innerHTML='<div class="lcdwrap"></div><div class="panelwrap"></div>';
dev.querySelector('.lcdwrap').appendChild(lcd); dev.querySelector('.panelwrap').appendChild(panel);
let overlay={t:0,name:'',val:'',v:0};
P.touch=(name,val,v)=>{overlay={t:1.6,name,val,v};};
function drawLCD(t,dt){
  const C=MS.cur, st=M.state, x=lx;
  x.globalCompositeOperation='source-over';
  const g=x.createLinearGradient(0,0,0,240); g.addColorStop(0,'#04050D'); g.addColorStop(1,rgb(C.g)); x.fillStyle=g; x.fillRect(0,0,240,240);
  // header
  x.fillStyle=rgb(C.p); x.font='700 11px -apple-system,BlinkMacSystemFont,sans-serif'; x.textBaseline='middle'; x.textAlign='left';
  x.fillText('MURMUR',8,12);
  const sn=st.toUpperCase(); x.font='700 10px -apple-system,sans-serif'; const w=x.measureText(sn).width+14;
  x.fillStyle=rgb(C.p,.22); x.fillRect(240-8-w,4,w,16); x.fillStyle=rgb(C.h); x.textAlign='center'; x.fillText(sn,240-8-w/2,12.5);
  x.fillStyle='#A3AED3'; x.textAlign='left'; x.font='600 10px ui-rounded,-apple-system,sans-serif'; x.fillText(M.bpm+' BPM',70,12.5);
  // mini sky 0..240 x 26..176
  const sx=6,sy=26,sw=228,sh=148, D=M.degCount(), L=M.scale().length;
  for(let d=0;d<D;d++){ if(d%L) continue; const y=sy+M.degToV(d)*sh|0; x.fillStyle=rgb(C.p,.35); x.fillRect(sx,y,sw,1); }
  x.globalCompositeOperation='lighter';
  if(M.lock>.45){ const a=(M.lock-.45)/.55; x.strokeStyle=rgb(C.h,.6*a); x.lineWidth=1; x.beginPath(); let f=true;
    M.anchors.forEach((an,i)=>{ if(M.motif[i].deg<0) return; const X=sx+an.u*sw,Y=sy+an.v*sh; f?x.moveTo(X,Y):x.lineTo(X,Y); f=false; }); x.stroke();
    M.anchors.forEach(an=>{const X=sx+an.u*sw,Y=sy+an.v*sh; x.fillStyle=rgb(C.h,a); x.fillRect(X-1.5,Y-1.5,3,3); if(an.glow>.1){x.fillStyle=rgb(C.p,an.glow*.5);x.fillRect(X-4,Y-4,8,8);} }); }
  for(const b of M.birds){ const X=sx+b.u*sw,Y=sy+b.v*sh, c=mix(C.p,C.h,b.flash);
    const tr=b.trail, n=tr.length/2; // reuse sky trail but in normalized space
    x.fillStyle=rgb(c,.25); x.fillRect(X-b.vu*sw*.12-1,Y-b.vv*sh*.12-1,2,2);
    x.fillStyle=rgb(c,1); const s=2+b.flash*2; x.fillRect(X-s/2,Y-s/2,s,s); }
  x.globalCompositeOperation='source-over';
  // motif bars 0..240 x 182..226
  const bw=26,gap=2.5,bx=8,by=184,bh=36;
  M.motif.forEach((m,i)=>{ const X=bx+i*(bw+gap), on=(M.playhead===i);
    x.fillStyle='rgba(255,255,255,.06)'; x.fillRect(X,by,bw,bh);
    if(m.deg>=0){ const midi=M.degToMidi(m.deg), c=hex(M.NOTE_COLORS[midi%12]), hh=4+(m.deg/(D-1))*(bh-6);
      x.fillStyle=rgb(c,.35+.65*Math.min(1,m.conf/6)); x.fillRect(X,by+bh-hh,bw,hh);
      if(on){x.fillStyle='rgba(255,255,255,.85)';x.fillRect(X,by-3,bw,2);} }
    if(m.pin){x.fillStyle='#EEF2FF';x.fillRect(X+bw/2-2,by+bh+3,4,2);} });
  // lock bar
  x.fillStyle='rgba(255,255,255,.08)'; x.fillRect(8,232,224,3); x.fillStyle=rgb(C.p); x.fillRect(8,232,224*M.lock,3);
  // knob-touch overlay
  if(overlay.t>0){ overlay.t-=dt; const a=Math.min(1,overlay.t*3);
    x.fillStyle=`rgba(4,5,13,${.82*a})`; x.fillRect(20,50,200,110); x.strokeStyle=rgb(C.p,a); x.strokeRect(20.5,50.5,199,109);
    x.textAlign='center'; x.fillStyle=rgb(C.p,a); x.font='700 11px -apple-system,sans-serif'; x.fillText(overlay.name.toUpperCase(),120,68);
    x.fillStyle=`rgba(238,242,255,${a})`; x.font='600 24px ui-rounded,-apple-system,sans-serif'; x.fillText(overlay.val,120,100);
    x.fillStyle='rgba(255,255,255,.1)'; x.fillRect(40,132,160,6); x.fillStyle=rgb(C.h,a); x.fillRect(40,132,160*overlay.v,6); }
}
// ---- panel drawing ----
function rr(c,x,y,w,h,r){c.beginPath();c.roundRect?c.roundRect(x,y,w,h,r):c.rect(x,y,w,h);}
const base=document.createElement('canvas'); base.width=1280; base.height=820;
(function drawBase(){ const c=base.getContext('2d');
  c.fillStyle='#18191b'; c.fillRect(0,0,1280,820);
  let g=c.createLinearGradient(0,0,0,820); g.addColorStop(0,'#5e6166'); g.addColorStop(1,'#4a4d52'); c.fillStyle=g; rr(c,8,8,1264,804,34); c.fill();
  c.fillStyle='#2b2c2f'; rr(c,30,548,1220,256,20); c.fill(); rr(c,40,382,280,76,14); c.fill(); rr(c,890,214,368,170,16); c.fill();
  c.fillStyle='#0b0c0e'; rr(c,LCD[0]-16,LCD[1]-14,LCD[2]+32,LCD[3]+28,22); c.fill();
  c.fillStyle='#c9c6bd'; c.font='600 15px -apple-system,sans-serif'; c.textAlign='center';
  ENCS.forEach(e=>c.fillText(e[0],e[1],e[2]-e[3]-14)); c.fillText('MASTER',POT[0],POT[1]-POT[2]-14);
  c.font='600 10px ui-monospace,Menlo,monospace'; c.fillStyle='#8d8b85'; c.fillText('FM-1   MURMURATION',640,540);
})();
function knob(c,x,y,r,v,glow,col){
  if(glow>0){const g=c.createRadialGradient(x,y,r*.8,x,y,r+16);g.addColorStop(0,rgb(col,.6*glow));g.addColorStop(1,rgb(col,0));c.fillStyle=g;c.beginPath();c.arc(x,y,r+16,0,7);c.fill();}
  c.fillStyle='#2a2b2e'; c.beginPath(); c.arc(x,y,r+3,0,7); c.fill();
  for(let i=0;i<36;i++){const a=i/36*6.283;c.strokeStyle=i%2?'#1c1d20':'#3a3b40';c.lineWidth=3;c.beginPath();c.moveTo(x+Math.cos(a)*(r-2),y+Math.sin(a)*(r-2));c.lineTo(x+Math.cos(a)*(r+2),y+Math.sin(a)*(r+2));c.stroke();}
  const g=c.createRadialGradient(x-r*.3,y-r*.4,2,x,y,r*.85); g.addColorStop(0,'#5a5c62'); g.addColorStop(1,'#2c2d31'); c.fillStyle=g; c.beginPath(); c.arc(x,y,r*.8,0,7); c.fill();
  const a=(-135+270*v-90)*Math.PI/180; c.strokeStyle='#f4f2ec'; c.lineWidth=4; c.lineCap='round';
  c.beginPath(); c.moveTo(x+Math.cos(a)*r*.3,y+Math.sin(a)*r*.3); c.lineTo(x+Math.cos(a)*r*.75,y+Math.sin(a)*r*.75); c.stroke();
}
const AMBER=[242,163,58], GREEN=[98,211,110];
P.encGlow=new Float32Array(7);
P.val=k=>k==='scale'?M.p.scale/7:k==='seed'?(M.p.seed%1000)/1000:M.p[k];
function drawPanel(t,dt){
  const c=px; c.drawImage(base,0,0);
  c.imageSmoothingEnabled=false; c.drawImage(lcd,LCD[0],LCD[1],LCD[2],LCD[3]); c.imageSmoothingEnabled=true;
  const col=MS.cur.p;
  ENCS.forEach((e,i)=>{P.encGlow[i]*=Math.exp(-dt*2.5); knob(c,e[1],e[2],e[3],P.val(e[4]),P.encGlow[i],col);});
  knob(c,POT[0],POT[1],POT[2],+document.getElementById('vol').value,0,col);
  BTNS.forEach(([n,id,x,y,w,h])=>{ const l=Math.min(1,btnLed[id]+flashBtn[id]); flashBtn[id]*=Math.exp(-dt*4);
    const tint=id===12?GREEN:AMBER;
    if(l>.05){c.fillStyle=rgb(tint,.25*l);rr(c,x-4,y-4,w+8,h+8,12);c.fill();}
    const g=c.createLinearGradient(0,y,0,y+h); g.addColorStop(0,rgb(mix([75,78,84],tint,l*.85))); g.addColorStop(1,rgb(mix([59,61,66],tint,l*.7)));
    c.fillStyle=g; rr(c,x,y,w,h,9); c.fill();
    c.fillStyle=l>.5?'#2a1a03':'#9c9a94'; c.font='600 '+(w>60?15:12)+'px -apple-system,sans-serif'; c.textAlign='center'; c.textBaseline='middle'; c.fillText(n,x+w/2,y+h/2); });
  KEYS.forEach(k=>{ const i=k.n, l=Math.min(1,keyLed[i]+keyHit[i]);
    if(l>.3){c.fillStyle=rgb(AMBER,.22*l);rr(c,k.x-6,k.y-6,k.w+12,k.h+12,k.w/2+6);c.fill();}
    const g=c.createLinearGradient(0,k.y,0,k.y+k.h); g.addColorStop(0,rgb(mix([106,85,87],AMBER,l*.75))); g.addColorStop(1,rgb(mix([79,63,66],AMBER,l*.6)));
    c.fillStyle=g; rr(c,k.x,k.y,k.w,k.h,k.w/2); c.fill();
    c.strokeStyle=rgb(mix([143,124,126],[255,226,176],l)); c.lineWidth=4; c.lineCap='round'; c.beginPath(); c.moveTo(k.x+k.w/2,k.y+18); c.lineTo(k.x+k.w/2,k.y+k.h-18); c.stroke(); });
}
// ---- LED logic: mirrors what the firmware would drive ----
function updLeds(dt){
  const sc=M.scale(), rootPc=M.root;
  for(let i=0;i<27;i++){ const pc=(53+i)%12, rel=(pc-rootPc+12)%12, inS=sc.includes(rel);
    const tgt = rel===0?.55: inS?.16:0; keyLed[i]+= (tgt-keyLed[i])*Math.min(1,dt*4); keyHit[i]*=Math.exp(-dt*(M.reduced?3:5)); }
  const s=M.state, pulse=M.reduced?.6:.5+.5*Math.sin(performance.now()/1000*6);
  btnLed.fill(0);
  btnLed[12]=M.running?1:0; btnLed[13]=s==='motif'?1:s==='flock'?M.lock*.8:0; btnLed[2]=s==='scatter'?pulse:0;
  btnLed[11]=M.auto?.9:0; btnLed[3]=.25; btnLed[6]=P.edit?1:0; btnLed[8]=.4;
}
P.onNote=e=>{ let k=e.midi-53; while(k<0)k+=12; while(k>26)k-=12; keyHit[k]=Math.max(keyHit[k],e.kind==='grace'?.5:1); };
P.onState=()=>{};
P.draw=(t,dt)=>{ updLeds(dt); drawLCD(t,dt); drawPanel(t,dt); if(P.big && !modal.hidden) P.big.getContext('2d').drawImage(panel,0,0); };
// ---- interaction on the panel ----
function hit(mx,my){
  for(let i=0;i<ENCS.length;i++){const e=ENCS[i]; if(Math.hypot(mx-e[1],my-e[2])<e[3]+8) return {enc:i};}
  if(Math.hypot(mx-POT[0],my-POT[1])<POT[2]+8) return {pot:1};
  for(const b of BTNS){ if(mx>=b[2]&&mx<b[2]+b[4]&&my>=b[3]&&my<b[3]+b[5]) return {btn:b[1]}; }
  const ks=[...KEYS].sort((a,b)=>b.b-a.b);
  for(const k of ks){ if(mx>=k.x&&mx<k.x+k.w&&my>=k.y&&my<k.y+k.h) return {key:k.n}; }
  return null;
}
P.press=h=>{
  if(!h) return;
  if(h.btn!=null){ flashBtn[h.btn]=.8; MU.button(h.btn); }
  if(h.key!=null){ keyHit[h.key]=1; MU.key(h.key); }
};
function bind(cv,big){
  const pos=ev=>{const r=cv.getBoundingClientRect();return [(ev.clientX-r.left)/r.width*1280,(ev.clientY-r.top)/r.height*820];};
  let drag=null;
  cv.addEventListener('pointerdown',ev=>{const [x,y]=pos(ev),h=hit(x,y);
    if(!big && !(h&&(h.btn!=null||h.key!=null))){ P.open(); return; }
    if(h&&h.enc!=null){drag={i:h.enc,y:ev.clientY};cv.setPointerCapture(ev.pointerId);} else P.press(h);});
  cv.addEventListener('pointermove',ev=>{ if(!drag) return; const d=(drag.y-ev.clientY)/(big?160:60); drag.y=ev.clientY; MU.turn(ENCS[drag.i][4],d); P.encGlow[drag.i]=1; });
  cv.addEventListener('pointerup',()=>drag=null);
  cv.addEventListener('wheel',ev=>{const [x,y]=pos(ev),h=hit(x,y); if(h&&h.enc!=null){ev.preventDefault();MU.turn(ENCS[h.enc][4],-ev.deltaY/600);P.encGlow[h.enc]=1;}},{passive:false});
}
bind(panel,false);
// full-size modal (where the live emulator iframe would go later)
const modal=document.createElement('div'); modal.className='modal'; modal.hidden=true;
modal.innerHTML='<div class="mbox glass"><div class="ptitle">FM-1 front panel <span>real layout · drag the knobs · click keys and buttons</span></div><div class="mslot"></div>'+
  '<p class="note">Murmuration mapping: KNOB1 Drift · KNOB2 Settle · KNOB3 Gravity · KNOB4 Bloom · SELECT Scale · PRESETS Seed · ALGORITHM Density · MASTER volume. '+
  'PLAY start/stop · REC lock motif · FX scatter · SEQ auto-cycle · SCL next scale · EDIT then a key = pin step · keys set the root.</p><button class="chip mclose">Close (Esc)</button></div>';
document.body.appendChild(modal);
P.big=document.createElement('canvas'); P.big.width=1280; P.big.height=820; modal.querySelector('.mslot').appendChild(P.big); bind(P.big,true);
P.open=()=>{modal.hidden=false;}; P.close=()=>{modal.hidden=true;};
modal.addEventListener('click',e=>{if(e.target===modal||e.target.classList.contains('mclose'))P.close();});
addEventListener('keydown',e=>{if(e.key==='Escape')P.close();});
})();
