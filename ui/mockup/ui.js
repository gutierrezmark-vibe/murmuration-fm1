/* Murmuration UI: hero knobs, motif ribbon, scale wheel, seed fingerprint, header, main loop. */
(function(){
const U = window.MU = {}, $=id=>document.getElementById(id), body=document.body;
const hex=h=>[parseInt(h.slice(1,3),16),parseInt(h.slice(3,5),16),parseInt(h.slice(5,7),16)];
const rgb=(c,a=1)=>`rgba(${c[0]|0},${c[1]|0},${c[2]|0},${a})`, css=c=>`rgb(${c[0]|0},${c[1]|0},${c[2]|0})`;
const words=(v,w)=>w[Math.min(w.length-1,Math.floor(v*w.length))];
// ---------- knobs ----------
const KN=[
  {k:'drift',n:'Drift',hw:'KNOB1',f:v=>words(v,['Still','Breezy','Restless','Gale'])},
  {k:'settle',n:'Settle',hw:'KNOB2',f:v=>words(v,['Fleeting','Easy','Patient','Devoted'])},
  {k:'gravity',n:'Gravity',hw:'KNOB3',f:v=>words(v,['Feather','Pull','Heavy','Black hole'])},
  {k:'spread',n:'Spread',hw:'GLO+KNOB1',f:v=>(1+v*2).toFixed(1)+' oct'},
  {k:'scale',n:'Scale',hw:'SELECT',f:()=>M.SCALES[M.p.scale|0][0],step:1},
  {k:'bloom',n:'Bloom',hw:'KNOB4',f:v=>words(v,['Bud','Grow','Blossom','Overgrown'])},
  {k:'density',n:'Density',hw:'ALGORITHM',f:()=>M.birds.length+' birds'},
  {k:'seed',n:'Seed',hw:'PRESETS',f:()=>'#'+(M.p.seed&0xffff).toString(16).toUpperCase().padStart(4,'0'),step:1}
];
const DEF={drift:.55,settle:.5,gravity:.55,spread:.5,scale:1,bloom:.45,density:.5};
const ARC=(r,a0,a1)=>{const p=a=>[Math.cos((a-90)*Math.PI/180)*r,Math.sin((a-90)*Math.PI/180)*r];const[s,e]=[p(a0),p(a1)];return `M${s[0].toFixed(2)} ${s[1].toFixed(2)}A${r} ${r} 0 ${a1-a0>180?1:0} 1 ${e[0].toFixed(2)} ${e[1].toFixed(2)}`;};
const kv=k=>k==='scale'?M.p.scale/7:k==='seed'?((M.p.seed%97)/96):M.p[k];
const acc={};
U.turn=(k,d)=>{
  if(k==='scale'){acc[k]=(acc[k]||0)+d*7; while(Math.abs(acc[k])>=1){const s=Math.sign(acc[k]);acc[k]-=s;M.setParam('scale',Math.max(0,Math.min(7,(M.p.scale|0)+s)));}}
  else if(k==='seed'){acc[k]=(acc[k]||0)+d*30; while(Math.abs(acc[k])>=1){const s=Math.sign(acc[k]);acc[k]-=s;M.setParam('seed',Math.max(1,M.p.seed+s));}}
  else M.setParam(k,Math.max(0,Math.min(1,M.p[k]+d)));
  const K=KN.find(x=>x.k===k); MP.touch(K.n,K.f(M.p[k]),kv(k)); refreshKnob(k); };
const knobEls={};
KN.forEach(K=>{
  const el=document.createElement('div'); el.className='knob'; el.tabIndex=0; el.setAttribute('role','slider'); el.setAttribute('aria-label',K.n);
  let ticks=''; for(let i=0;i<=10;i++){const a=(-135+27*i-90)*Math.PI/180;ticks+=`<line x1="${(Math.cos(a)*38).toFixed(1)}" y1="${(Math.sin(a)*38).toFixed(1)}" x2="${(Math.cos(a)*41).toFixed(1)}" y2="${(Math.sin(a)*41).toFixed(1)}"/>`;}
  el.innerHTML=`<div class="kl">${K.n}</div><svg viewBox="-46 -46 92 92"><defs><radialGradient id="kg-${K.k}" cx="40%" cy="32%" r="75%"><stop offset="0" stop-color="#3b4470"/><stop offset=".6" stop-color="#161b38"/><stop offset="1" stop-color="#0a0d22"/></radialGradient></defs>
    <g stroke="rgba(170,190,255,.25)" stroke-width="1.2">${ticks}</g>
    <path d="${ARC(33,-135,135)}" fill="none" stroke="rgba(255,255,255,.08)" stroke-width="5" stroke-linecap="round"/>
    <path class="va" fill="none" stroke="var(--p)" stroke-width="5" stroke-linecap="round" style="filter:drop-shadow(0 0 5px var(--p))"/>
    <circle r="25" fill="url(#kg-${K.k})" stroke="rgba(255,255,255,.12)"/><circle r="19" fill="none" stroke="rgba(255,255,255,.05)"/>
    <circle class="pt" r="3.2" fill="var(--h)" style="filter:drop-shadow(0 0 4px var(--h))"/></svg><div class="kv"></div><div class="hw">${K.hw}</div>`;
  $('knobs').appendChild(el); knobEls[K.k]={el,K,va:el.querySelector('.va'),pt:el.querySelector('.pt'),kv:el.querySelector('.kv')};
  let y0=null;
  el.addEventListener('pointerdown',e=>{y0=e.clientY;el.setPointerCapture(e.pointerId);el.focus();});
  el.addEventListener('pointermove',e=>{if(y0==null)return;const d=(y0-e.clientY)/(e.shiftKey?900:200);y0=e.clientY;U.turn(K.k,d);});
  el.addEventListener('pointerup',()=>y0=null);
  el.addEventListener('wheel',e=>{e.preventDefault();U.turn(K.k,-e.deltaY/(e.shiftKey?3000:700));},{passive:false});
  el.addEventListener('dblclick',()=>{ if(K.k in DEF){M.setParam(K.k,DEF[K.k]);U.turn(K.k,0);} });
  el.addEventListener('keydown',e=>{const s=K.step?1/(K.k==='seed'?30:7)+.001:(e.shiftKey?.01:.05);
    if(e.key==='ArrowUp'||e.key==='ArrowRight'){U.turn(K.k,s);e.preventDefault();} if(e.key==='ArrowDown'||e.key==='ArrowLeft'){U.turn(K.k,-s);e.preventDefault();}});
});
function refreshKnob(k){ const o=knobEls[k]; if(!o) return; const v=kv(k), a=-135+270*v;
  o.va.setAttribute('d',v>.003?ARC(33,-135,a):''); const r=(a-90)*Math.PI/180; o.pt.setAttribute('cx',(Math.cos(r)*16).toFixed(2)); o.pt.setAttribute('cy',(Math.sin(r)*16).toFixed(2));
  const txt=o.K.f(M.p[k]); o.kv.textContent=txt; o.el.setAttribute('aria-valuenow',Math.round(v*100)); o.el.setAttribute('aria-valuetext',txt); }
const refreshAll=()=>KN.forEach(K=>refreshKnob(K.k));
// ---------- ribbon ----------
const pills=[]; for(let i=0;i<M.K;i++){const b=document.createElement('button');b.className='pill';b.innerHTML='<i class="dot"></i><span class="nm"></span>';
  b.onclick=()=>{M.motif[i].pin=!M.motif[i].pin;drawRibbon();}; $('ribbon').appendChild(b); pills.push(b);}
function drawRibbon(){ const D=M.degCount();
  M.motif.forEach((m,i)=>{const b=pills[i]; const rest=m.deg<0; b.classList.toggle('rest',rest); b.classList.toggle('pin',m.pin); b.classList.toggle('play',M.playhead===i&&!rest);
    if(rest){b.querySelector('.nm').textContent='·';return;}
    const midi=M.degToMidi(m.deg), c=M.NOTE_COLORS[midi%12], conf=Math.min(1,m.conf/6);
    b.style.setProperty('--c',c); b.style.setProperty('--y',(10+70*m.deg/(D-1)).toFixed(1)+'%');
    b.style.background=`linear-gradient(180deg, ${c}${Math.round(20+conf*60).toString(16).padStart(2,'0')}, rgba(255,255,255,.02))`;
    b.style.borderColor=conf>.6?c:'rgba(255,255,255,.08)';
    b.querySelector('.nm').textContent=M.midiName(midi); b.setAttribute('aria-label',`Step ${i+1}: ${M.midiName(midi)}${m.pin?', pinned':''}`);});
}
// ---------- scale wheel ----------
const W=$('wheel'), segs=[], wheelHit=new Float32Array(12); let wheelHTML='';
for(let i=0;i<12;i++){ const a0=i*30-15+1.2,a1=i*30+15-1.2, P=(r,a)=>[Math.cos((a-90)*Math.PI/180)*r,Math.sin((a-90)*Math.PI/180)*r];
  const [x0,y0]=P(98,a0),[x1,y1]=P(98,a1),[x2,y2]=P(64,a1),[x3,y3]=P(64,a0),[tx,ty]=P(81,i*30);
  wheelHTML+=`<path class="seg" data-i="${i}" d="M${x0} ${y0}A98 98 0 0 1 ${x1} ${y1}L${x2} ${y2}A64 64 0 0 0 ${x3} ${y3}Z"/><text x="${tx}" y="${ty}">${M.NOTE_NAMES[i]}</text>`; }
W.innerHTML=wheelHTML+'<circle r="56" fill="rgba(4,5,13,.6)" stroke="rgba(170,190,255,.14)"/><text id="wRoot" y="-8" style="font-size:26px;font-weight:300">D</text><text id="wMode" y="18" style="font-size:11px;letter-spacing:.14em;fill:#A3AED3">DORIAN</text>'+
  '<circle id="wNext" r="56" fill="transparent" style="cursor:pointer"><title>Next scale</title></circle>';
W.querySelectorAll('.seg').forEach(p=>{segs.push(p);p.addEventListener('click',()=>U.setRoot(+p.dataset.i));});
$('wNext').addEventListener('click',()=>U.turn('scale',1/7+.001));
function drawWheel(){ const sc=M.scale(); const C=MS.cur;
  segs.forEach((p,i)=>{const rel=(i-M.root+12)%12, inS=sc.includes(rel), h=wheelHit[i];
    p.setAttribute('fill',inS?M.NOTE_COLORS[i]:'rgba(255,255,255,.04)'); p.setAttribute('fill-opacity',inS?(.45+.55*h).toFixed(2):'1');
    p.setAttribute('stroke',rel===0?'#FFD66B':'rgba(0,0,0,.3)'); p.setAttribute('stroke-width',rel===0?2.5:1);
    p.style.filter=h>.2?`drop-shadow(0 0 ${6*h}px ${M.NOTE_COLORS[i]})`:''; });
  $('wRoot').textContent=M.NOTE_NAMES[M.root]; $('wMode').textContent=M.SCALES[M.p.scale|0][0].toUpperCase();
  $('scaleName').textContent=M.NOTE_NAMES[M.root]+' '+M.SCALES[M.p.scale|0][0]; }
U.setRoot=pc=>{M.root=pc; M.layoutAnchors(); if(window.MA&&MA.setPadRoot) MA.setPadRoot(); drawWheel(); drawRibbon(); MP.touch('Root',M.NOTE_NAMES[pc],pc/11);};
// ---------- fingerprint ----------
const F=$('finger'), fx=F.getContext('2d'); let fpar=[];
function seedFP(){ const r=M.rngFor(M.p.seed+3); fpar=[0,1,2].map(i=>({R:60+r()*40,r:5+((r()*30)|0),d:20+r()*55,ph:r()*6.3,c:i}));
  $('seedCode').textContent=KN[7].f(); $('constName').textContent=M.constName(); }
function drawFP(t){ const C=MS.cur, cols=[C.p,C.s,C.h]; fx.setTransform(1,0,0,1,0,0); fx.clearRect(0,0,400,400); fx.translate(200,200); fx.globalCompositeOperation='lighter';
  const g=fx.createRadialGradient(0,0,0,0,0,190); g.addColorStop(0,rgb(C.p,.18)); g.addColorStop(1,rgb(C.p,0)); fx.fillStyle=g; fx.fillRect(-200,-200,400,400);
  fpar.forEach((q,k)=>{ fx.save(); fx.rotate(q.ph+(M.reduced?0:t*.04*(k%2?-1:1))); fx.strokeStyle=rgb(cols[k],.55); fx.lineWidth=1.1; fx.beginPath();
    const R=q.R,r=q.r,d=q.d,s=(R+r)/r; for(let i=0;i<=720;i++){const a=i/720*6.2832*r/ gcd(R|0,r) ; const x=(R+r)*Math.cos(a)-d*Math.cos(s*a), y=(R+r)*Math.sin(a)-d*Math.sin(s*a); i?fx.lineTo(x*1.15,y*1.15):fx.moveTo(x*1.15,y*1.15);} fx.stroke(); fx.restore(); });
  fx.globalCompositeOperation='source-over'; }
const gcd=(a,b)=>b?gcd(b,a%b):a||1;
// ---------- glyph ----------
let gl=''; for(let i=0;i<9;i++){const a=i*.9, r=4+i*1.9; gl+=`<circle cx="${(20+Math.cos(a)*r).toFixed(2)}" cy="${(20+Math.sin(a)*r).toFixed(2)}" r="${(3.2-i*.28).toFixed(2)}" fill="var(--p)" opacity="${(1-i*.08).toFixed(2)}"/>`;}
$('glyph').innerHTML=gl;
// ---------- header ----------
const steps=[...document.querySelectorAll('.stepper button')];
steps.forEach(b=>b.addEventListener('click',()=>{M.setState(b.dataset.go);if(b.dataset.go==='motif')M.lock=Math.max(M.lock,.6);}));
function drawSteps(){ const i=M.STATES.indexOf(M.state), pr=Math.min(1,M.stateStep/M.stateLen(M.state));
  steps.forEach((b,j)=>{b.classList.toggle('on',j===i);b.classList.toggle('past',j<i);b.querySelector('b').style.width=j===i?(pr*100).toFixed(1)+'%':'0';}); }
const start=$('start'), wake=$('wake');
async function startSound(){ await MA.start(); M.events.length=0; M.resetClock(); MA.setVol(+$('vol').value); MA.setState(M.state); start.textContent='Pause'; start.classList.add('running'); wake.classList.add('gone'); M.running=true; }
start.onclick=()=>{ if(!MA.on) return startSound(); M.running=!M.running; start.textContent=M.running?'Pause':'Play'; };
wake.onclick=startSound;
$('vol').oninput=e=>MA.setVol(+e.target.value);
$('auto').onclick=()=>U.button(11);
$('lockNow').onclick=()=>U.button(13);
$('scatterNow').onclick=()=>U.button(2);
$('rm').onclick=()=>{M.reduced=!M.reduced; $('rm').setAttribute('aria-pressed',M.reduced); body.classList.toggle('reduced',M.reduced);};
$('rm').setAttribute('aria-pressed',M.reduced);
$('newSeed').onclick=()=>{M.setParam('seed',(Math.random()*65535)|0); refreshAll();};
const bpm=$('bpm'); let by=null;
const setBpm=v=>{M.bpm=Math.max(50,Math.min(160,Math.round(v)));bpm.textContent=M.bpm;bpm.setAttribute('aria-valuenow',M.bpm);};
bpm.parentElement.addEventListener('pointerdown',e=>{by=e.clientY;e.target.setPointerCapture&&e.target.setPointerCapture(e.pointerId);});
addEventListener('pointermove',e=>{if(by==null)return;setBpm(M.bpm+(by-e.clientY)/3);by=e.clientY;}); addEventListener('pointerup',()=>by=null);
bpm.addEventListener('keydown',e=>{if(e.key==='ArrowUp')setBpm(M.bpm+1);if(e.key==='ArrowDown')setBpm(M.bpm-1);});
// device buttons/keys (shared with on-screen chips)
U.button=id=>{
  if(id===12){ if(!MA.on) startSound(); else start.onclick(); }
  if(id===13){ M.setState('motif'); M.lock=Math.max(M.lock,.6); }
  if(id===2) M.setState('scatter');
  if(id===11){ M.auto=!M.auto; $('auto').classList.toggle('on',M.auto); $('auto').setAttribute('aria-pressed',M.auto); }
  if(id===3) U.turn('scale',1/7+.001);
  if(id===6) MP.edit=!MP.edit;
  if(id===8) MP.close();
};
const WHITE=[0,2,4,6,7,9,11,12];
U.key=n=>{ const midi=53+n;
  if(MP.edit && WHITE.includes(n)){ const i=WHITE.indexOf(n); M.motif[i].pin=!M.motif[i].pin; drawRibbon(); return; }
  U.setRoot(midi%12); if(MA.on) MA.note({t:MA.ctx.currentTime,midi,state:M.state,vel:.8,dur:.6}); };
addEventListener('keydown',e=>{ if(e.target.tagName==='INPUT'||e.metaKey||e.ctrlKey) return; const k=e.key.toLowerCase();
  if(k===' '){e.preventDefault(); U.button(12);} else if(k==='l')U.button(13); else if(k==='s')U.button(2); else if(k==='n')$('newSeed').onclick();
  else if(k==='r')$('rm').onclick(); else if(k==='m'){const v=$('vol');v.value=+v.value>0?0:.7;MA.setVol(+v.value);}
  else if('1234'.includes(k)&&k) steps[+k-1].click(); });
// ---------- events from engine ----------
M.on('state',o=>{ MS.onState(o.s); $('caption').innerHTML=`<strong>${o.s==='motif'?'Motif locked':o.s[0].toUpperCase()+o.s.slice(1)}</strong><span>${o.s==='motif'?M.constName()+'. ':''}${M.CAPTIONS[o.s]}</span>`; body.dataset.state=o.s; drawRibbon(); });
M.on('seed',()=>{seedFP();drawRibbon();});
M.on('param',k=>{ if(k==='scale'){drawWheel();} if(k==='density') refreshKnob('density'); drawRibbon(); });
// ---------- main loop ----------
let last=performance.now()/1000, frame=0, lastCss='';
function loop(){
  const pt=performance.now()/1000, dt=Math.min(.05,pt-last); last=pt; frame++;
  const now=M.now();
  M.update(dt,pt);
  for(const e of M.due(now)){ if(e.kind==='tick'){M.playhead=e.slot;drawRibbon();continue;} MS.onNote(e); MP.onNote(e); wheelHit[e.midi%12]=1; }
  if(M.pendingNext!=null && now>=M.pendingNext){ M.pendingNext=null; M.next(); }
  MS.draw(now,dt,pt); MP.draw(pt,dt);
  if(frame%2===0){ drawFP(pt); for(let i=0;i<12;i++) wheelHit[i]*=.82; drawWheel(); }
  drawSteps();
  $('lockBar').style.width=(M.lock*100).toFixed(1)+'%'; $('lockPct').textContent=Math.round(M.lock*100)+'%';
  if(frame%4===0){ const C=MS.cur, s=css(C.p)+css(C.s)+css(C.h); if(s!==lastCss){ lastCss=s; const r=document.documentElement.style;
    r.setProperty('--p',css(C.p)); r.setProperty('--s',css(C.s)); r.setProperty('--h',css(C.h)); r.setProperty('--g',css(C.g)); } }
  requestAnimationFrame(loop);
}
MS.resize(); seedFP(); refreshAll(); drawWheel(); drawRibbon();
M.emit('state',{s:M.state,prev:null});
if(M.reduced) body.classList.add('reduced');
requestAnimationFrame(loop);
})();
