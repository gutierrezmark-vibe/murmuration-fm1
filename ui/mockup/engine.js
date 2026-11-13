/* Murmuration engine: birds, scale, motif memory, lifecycle, step scheduler. Shared by every view. */
(function(){
const M = window.M = {};
// ---------- random ----------
function mulberry(a){return function(){a|=0;a=a+0x6D2B79F5|0;let t=Math.imul(a^a>>>15,1|a);t=t+Math.imul(t^t>>>7,61|t)^t;return((t^t>>>14)>>>0)/4294967296;}}
M.rngFor = s => mulberry(s*2654435761>>>0);
// ---------- palettes ----------
const hex = h => [parseInt(h.slice(1,3),16),parseInt(h.slice(3,5),16),parseInt(h.slice(5,7),16)];
M.PAL = {
  wander:{p:'#4FA3FF',s:'#2B4BD8',h:'#9BE7FF',g:'#0B1A4A'},
  flock:{p:'#2EF2B5',s:'#9B5CFF',h:'#FF5FD2',g:'#16123F'},
  motif:{p:'#FFD66B',s:'#FFB13B',h:'#FFF6DC',g:'#1E1630'},
  scatter:{p:'#FF6A3D',s:'#FF2E63',h:'#FFE45C',g:'#2A0E1E'}
};
M.NOTE_COLORS = ['#FF5A6E','#FF7A45','#FFA234','#FFC93C','#E4EA4A','#9BE15D','#3FD98A','#2EDCC8','#3BB8FF','#5B8CFF','#8E6BFF','#D45CFF'];
M.NOTE_NAMES = ['C','C♯','D','D♯','E','F','F♯','G','G♯','A','A♯','B'];
M.SCALES = [
  ['Major',[0,2,4,5,7,9,11]],['Dorian',[0,2,3,5,7,9,10]],['Lydian',[0,2,4,6,7,9,11]],['Mixolydian',[0,2,4,5,7,9,10]],
  ['Minor',[0,2,3,5,7,8,10]],['Phrygian',[0,1,3,5,7,8,10]],['Pentatonic',[0,2,4,7,9]],['Hirajoshi',[0,2,3,7,8]]
];
M.STATES = ['wander','flock','motif','scatter'];
M.CAPTIONS = {
  wander:'Notes drift freely through the scale.',
  flock:'The birds find each other. A tune is forming.',
  motif:'Locked. The constellation is the melody.',
  scatter:'A gust! The flock breaks and a few notes change.'
};
// ---------- params ----------
const q = new URLSearchParams(location.search);
M.p = {drift:.55,settle:.5,gravity:.55,spread:.5,scale:1,bloom:.45,density:.5,seed:+(q.get('seed')||14975)};
M.root = 2; M.bpm = 92; M.K = 8; M.auto = true; M.running = true;
M.reduced = q.get('reduced')==='1' || matchMedia('(prefers-reduced-motion: reduce)').matches;
// ---------- state ----------
M.state = 'wander'; M.stateStep = 0; M.lock = 0; M.stepN = 0; M.playhead = -1;
M.birds = []; M.anchors = []; M.motif = []; M.events = []; M.listeners = {};
M.on = (k,f)=>(M.listeners[k]=M.listeners[k]||[]).push(f);
M.emit = (k,a)=>(M.listeners[k]||[]).forEach(f=>f(a));
M.scale = ()=>M.SCALES[M.p.scale|0][1];
M.octaves = ()=>1+M.p.spread*2;
M.degCount = ()=>Math.floor(M.scale().length*M.octaves())+1;
M.base = ()=>60+M.root-12*Math.floor(M.octaves()/2);
M.degToMidi = d=>{const s=M.scale(),L=s.length;return M.base()+12*Math.floor(d/L)+s[((d%L)+L)%L];};
M.vToDeg = v=>Math.max(0,Math.min(M.degCount()-1,Math.round((.92-v)/.84*(M.degCount()-1))));
M.degToV = d=>.08+.84*(1-d/(M.degCount()-1));
M.midiName = m=>M.NOTE_NAMES[m%12]+(Math.floor(m/12)-1);
let R = M.rngFor(M.p.seed);
M.rand = ()=>R();
const NAMES_A=['Silver','Sleeping','Wandering','Hollow','Ember','Quiet','Northern','Glass','Lantern','Velvet','Paper','Distant','Copper','Winter','Low'];
const NAMES_B=['Heron','Starling','Swift','Lyre','Kestrel','Wren','Moth','Kite','Lantern','Crane','Owl','Finch','Harp','Comet','Willow'];
M.constName = ()=>{const r=M.rngFor(M.p.seed+77);return 'The '+NAMES_A[(r()*NAMES_A.length)|0]+' '+NAMES_B[(r()*NAMES_B.length)|0];};
M.reseed = ()=>{
  R = M.rngFor(M.p.seed);
  const D = M.degCount();
  let d = Math.floor(D*0.45);
  M.motif = [];
  for(let i=0;i<M.K;i++){d=Math.max(0,Math.min(D-1,d+Math.round((R()-.5)*5)));M.motif.push({deg:d,conf:0,pin:false});}
  M.anchors = [];
  for(let i=0;i<M.K;i++) M.anchors.push({u:.1+.8*(i+.5)/M.K+(R()-.5)*.06,v:.5,glow:0});
  M.layoutAnchors();
  M.rebuildBirds(true);
  M.emit('seed');
};
M.layoutAnchors = ()=>{ M.motif.forEach((s,i)=>{ if(s.deg>=0) M.anchors[i].v = M.degToV(Math.min(s.deg,M.degCount()-1)); }); };
M.rebuildBirds = (all)=>{
  const n = Math.round(10+M.p.density*34);
  if(all) M.birds = [];
  while(M.birds.length>n) M.birds.pop();
  while(M.birds.length<n){
    const i=M.birds.length;
    M.birds.push({u:R(),v:.1+R()*.8,vu:(R()-.5)*.1,vv:(R()-.5)*.1,m:.6+R()*.9,slot:i%M.K,ph:R()*6.28,
      ou:(R()-.5)*.09,ov:(R()-.5)*.09,flash:0,trail:[],tw:R()});
  }
};
// ---------- lifecycle ----------
M.stateLen = s=>{const st=M.p.settle;return 8*({wander:Math.round(8-st*6),flock:Math.round(7-st*4),motif:Math.round(4+st*12),scatter:1}[s]);};
M.setState = (s)=>{
  if(s===M.state && M.stateStep===0) return;
  const prev = M.state; M.state = s; M.stateStep = 0;
  if(s==='scatter'){
    M.lock = 0;
    const free = M.motif.map((m,i)=>i).filter(i=>!M.motif[i].pin);
    const nMut = Math.max(1,Math.round(M.p.spread*.6*M.K+.4));
    for(let k=0;k<nMut&&free.length;k++){
      const i = free.splice((R()*free.length)|0,1)[0];
      const nb = M.motif[(i+M.K-1)%M.K].deg;
      M.motif[i].deg = Math.max(0,Math.min(M.degCount()-1,(nb>=0?nb:M.motif[i].deg)+[-3,-2,-1,1,2,3][(R()*6)|0]));
      M.motif[i].conf = 0;
    }
    const f = .6+M.p.spread*1.1;
    M.birds.forEach(b=>{const a=M.anchors[b.slot];let du=b.u-a.u+(R()-.5)*.02,dv=b.v-a.v+(R()-.5)*.02;const l=Math.hypot(du,dv)||1;
      b.vu+=du/l*f*(.5+R())/b.m; b.vv+=dv/l*f*(.5+R())/b.m; });
    M.layoutAnchors();
  }
  M.emit('state',{s,prev});
};
M.next = ()=>{const i=M.STATES.indexOf(M.state);M.setState(M.STATES[(i+1)%4]);};
// ---------- per-frame physics ----------
M.update = (dt,t)=>{
  dt = Math.min(dt,.05);
  const st = M.state, prog = M.stateStep/M.stateLen(st);
  const target = st==='wander'?.04: st==='flock'? .12+.86*Math.pow(Math.min(1,prog),1.3) : st==='motif'?1:0;
  M.lock += (target-M.lock)*Math.min(1,dt*(st==='scatter'?20:2.5));
  const L = M.lock, sp = M.reduced?.35:1, drift = M.p.drift, grav = M.p.gravity;
  const B = M.birds, n = B.length;
  for(let i=0;i<n;i++){
    const b = B[i]; let fu=0,fv=0;
    const a = Math.sin(b.u*4.1+t*.31+b.ph)*1.7+Math.cos(b.v*5.3-t*.23)*1.9+Math.sin((b.u+b.v)*2.7+t*.17);
    const w = (.05+drift*.5)*(1-L*.85)*(st==='scatter'?.3:1);
    fu += Math.cos(a)*w; fv += Math.sin(a)*w*.8;
    let cu=0,cv=0,au=0,av=0,c=0;
    for(let j=0;j<n;j++){ if(i===j) continue; const o=B[j]; const du=b.u-o.u, dv=b.v-o.v, d2=du*du+dv*dv;
      if(d2<.0016&&d2>1e-7){const d=Math.sqrt(d2);fu+=du/d*(.04-d)*6;fv+=dv/d*(.04-d)*6;}
      if(d2<.03){cu+=o.u;cv+=o.v;au+=o.vu;av+=o.vv;c++;} }
    const fl = st==='flock'?L*1.4:L*.5;
    if(c){ fu += ((cu/c-b.u)*.6 + (au/c-b.vu)*.8)*fl; fv += ((cv/c-b.v)*.6 + (av/c-b.vv)*.8)*fl; }
    const an = M.anchors[b.slot], tight = st==='motif'?.18:1-L*.6;
    const k = L*L*(1.5+grav*7);
    fu += (an.u+b.ou*tight-b.u)*k; fv += (an.v+b.ov*tight-b.v)*k;
    if(b.u<.03)fu+=(.03-b.u)*20; if(b.u>.97)fu-=(b.u-.97)*20; if(b.v<.04)fv+=(.04-b.v)*20; if(b.v>.96)fv-=(b.v-.96)*20;
    b.vu += fu/b.m*dt*sp; b.vv += fv/b.m*dt*sp;
    const damp = Math.exp(-dt*(.7+L*3.2+(st==='scatter'?.6:0)));
    b.vu*=damp; b.vv*=damp;
    const vmax = (st==='scatter'?1.4:.35)*sp, s = Math.hypot(b.vu,b.vv); if(s>vmax){b.vu*=vmax/s;b.vv*=vmax/s;}
    b.u += b.vu*dt*sp; b.v += b.vv*dt*sp;
    b.u = Math.max(0,Math.min(1,b.u)); b.v = Math.max(0,Math.min(1,b.v));
    b.flash *= Math.exp(-dt*5);
  }
  M.anchors.forEach(a=>a.glow*=Math.exp(-dt*4));
};
// ---------- step: decide what plays ----------
function pickBird(slot){const c=M.birds.filter(b=>b.slot===slot);return c.length?c[(R()*c.length)|0]:M.birds[0];}
M.step = (time)=>{
  const st = M.state, slot = M.stepN%M.K, L = M.lock, mo = M.motif[slot];
  const stepDur = 60/M.bpm/2, ev = [];
  if(st==='scatter'){
    if(R()<.75){const b=M.birds[(R()*M.birds.length)|0];ev.push({deg:M.vToDeg(b.v),bird:b,vel:.55,kind:'spark'});}
    if(R()<.5){const b=M.birds[(R()*M.birds.length)|0];ev.push({deg:M.vToDeg(b.v)+M.scale().length,bird:b,vel:.3,kind:'spark',dt:stepDur/2});}
  } else if(R()<L){
    if(mo.deg>=0){ev.push({deg:mo.deg,bird:pickBird(slot),vel:.75+(slot%4===0?.15:0),kind:'motif',anchor:slot}); mo.conf=Math.min(8,mo.conf+1);}
  } else if(R()>(1-M.p.density)*.45){
    const b = pickBird(slot), d = M.vToDeg(b.v);
    ev.push({deg:d,bird:b,vel:.5+R()*.3,kind:'free',anchor:slot});
    if(!mo.pin && R()<M.p.drift*(1-L)*.85){
      let nd = d;
      if(R()<M.p.bloom*.8){const nb=M.motif[(slot+M.K-1)%M.K].deg;if(nb>=0) nd=Math.max(0,Math.min(M.degCount()-1,nb+[-2,-1,1,2][(R()*4)|0]));}
      if(nd!==mo.deg){mo.deg=nd;mo.conf=0;} else mo.conf=Math.min(8,mo.conf+1);
      M.layoutAnchors();
    } else if(d===mo.deg) mo.conf=Math.min(8,mo.conf+1); else mo.conf=Math.max(0,mo.conf-.5);
    if(R()<M.p.bloom*.25*(1-L*.5)) ev.push({deg:d+(R()<.5?1:-1),bird:b,vel:.28,kind:'grace',dt:stepDur/2});
  }
  ev.forEach(e=>{e.t=time+(e.dt||0);e.midi=M.degToMidi(Math.max(0,Math.min(M.degCount()+M.scale().length,e.deg)));e.slot=slot;e.state=st;e.dur=stepDur*(st==='motif'?1.8:st==='scatter'?.7:2.4);
    M.events.push(e); M.emit('schedule',e);});
  M.events.push({t:time,kind:'tick',slot});
  M.stepN++; M.stateStep++;
  if(M.auto && M.stateStep>=M.stateLen(st)) M.pendingNext = time;
};
// ---------- clock + scheduler ----------
M.audioNow = null;
M.now = ()=>M.audioNow?M.audioNow():performance.now()/1000;
let nextT = 0;
M.tick = ()=>{
  const now = M.now();
  if(!M.running){nextT=now+.05;return;}
  if(nextT<now-.2) nextT=now+.02;
  while(nextT<now+.12){M.step(nextT);nextT+=60/M.bpm/2;}
};
M.resetClock = ()=>{nextT=M.now()+.05;};
M.due = (now)=>{const out=[];M.events=M.events.filter(e=>{if(e.t<=now){out.push(e);return false;}return true;});return out;};
M.setParam = (k,v)=>{
  M.p[k]=v;
  if(k==='seed') M.reseed();
  if(k==='density') M.rebuildBirds(false);
  if(k==='scale'||k==='spread'){M.motif.forEach(m=>m.deg=Math.min(m.deg,M.degCount()-1));M.layoutAnchors();}
  M.emit('param',k);
};
setInterval(M.tick,25);
M.reseed();
const qs=q.get('state'); if(qs&&M.STATES.includes(qs)){M.state=qs;M.stateStep=qs==='flock'?24:0;M.lock=qs==='motif'?1:qs==='flock'?.7:0;
  if(qs==='motif'||qs==='flock')M.birds.forEach(b=>{const a=M.anchors[b.slot];const k=qs==='motif'?.18:.8;b.u=a.u+b.ou*k;b.v=a.v+b.ov*k;});}
})();
