/* Murmuration audio: 2-operator FM voices, per-state timbre, delay + generated reverb, a root pad. */
(function(){
const A = window.MA = {ctx:null, on:false};
const TIMBRE = {
  wander:{ratio:1, idx:1.2, idxEnd:.4, atk:.03, rel:1.4, bright:2400},
  flock:{ratio:2, idx:2.0, idxEnd:.6, atk:.012, rel:1.0, bright:3600},
  motif:{ratio:3.5, idx:3.4, idxEnd:.2, atk:.004, rel:1.3, bright:6000},
  scatter:{ratio:1.414, idx:5.5, idxEnd:1.2, atk:.002, rel:.35, bright:8000}
};
A.start = async ()=>{
  if(A.ctx){ if(A.ctx.state!=='running') await A.ctx.resume(); A.on=true; return; }
  const ctx = A.ctx = new (window.AudioContext||window.webkitAudioContext)();
  const master = A.master = ctx.createGain(); master.gain.value = .7;
  const comp = ctx.createDynamicsCompressor(); comp.threshold.value=-16; comp.ratio.value=3; comp.attack.value=.01; comp.release.value=.2;
  master.connect(comp).connect(ctx.destination);
  const bus = A.bus = ctx.createGain(); bus.gain.value = .5; bus.connect(master);
  // delay
  const dl = ctx.createDelay(2), fb = ctx.createGain(), lp = ctx.createBiquadFilter(), dsend = A.dsend = ctx.createGain();
  lp.type='lowpass'; lp.frequency.value=2600; fb.gain.value=.38; dsend.gain.value=.28;
  bus.connect(dsend).connect(dl); dl.connect(lp).connect(fb).connect(dl); lp.connect(master);
  A.delay = dl;
  // reverb from generated noise
  const len = ctx.sampleRate*3.2, ir = ctx.createBuffer(2,len,ctx.sampleRate);
  for(let c=0;c<2;c++){const d=ir.getChannelData(c);for(let i=0;i<len;i++){const x=i/len;d[i]=(Math.random()*2-1)*Math.pow(1-x,3.2)*(i<200?i/200:1);}}
  const rv = ctx.createConvolver(); rv.buffer = ir; const rsend = A.rsend = ctx.createGain(); rsend.gain.value=.5;
  bus.connect(rsend).connect(rv).connect(master);
  // pad (root + fifth), swells in Motif
  const pad = A.pad = ctx.createGain(); pad.gain.value = 0; const plp = ctx.createBiquadFilter(); plp.type='lowpass'; plp.frequency.value=900;
  pad.connect(plp).connect(rsend); plp.connect(master);
  A.padOsc = [0,7,12].map((iv,k)=>{const o=ctx.createOscillator(),m=ctx.createOscillator(),mg=ctx.createGain(),g=ctx.createGain();
    o.type='sine';m.type='sine';mg.gain.value=40;g.gain.value=k===2?.12:.25;m.connect(mg).connect(o.frequency);o.connect(g).connect(pad);o.start();m.start();
    o.detune.value=(k-1)*6; return {o,m,iv};});
  A.setPadRoot();
  A.on = true;
  M.audioNow = ()=>ctx.currentTime;
  M.resetClock();
};
A.setPadRoot = ()=>{ if(!A.ctx) return; const t=A.ctx.currentTime; const f0 = 440*Math.pow(2,(M.root+36+12-69)/12);
  A.padOsc.forEach(p=>{const f=f0*Math.pow(2,p.iv/12);p.o.frequency.setTargetAtTime(f,t,.3);p.m.frequency.setTargetAtTime(f*2,t,.3);}); };
A.setState = s=>{ if(!A.ctx) return; const t=A.ctx.currentTime;
  A.pad.gain.setTargetAtTime(s==='motif'?.07:s==='flock'?.03:s==='wander'?.012:0,t,1.2);
  A.dsend.gain.setTargetAtTime(s==='scatter'?.5:s==='motif'?.3:.24,t,.4);
  A.delay.delayTime.setTargetAtTime(60/M.bpm*.75,t,.2); };
A.setVol = v=>{ if(A.master) A.master.gain.setTargetAtTime(v,A.ctx.currentTime,.05); };
let voices = 0;
A.note = e=>{
  if(!A.on || !A.ctx || voices>14) return;
  const ctx = A.ctx, T = TIMBRE[e.state]||TIMBRE.wander, t = Math.max(e.t, ctx.currentTime);
  const f = 440*Math.pow(2,(e.midi-69)/12), dur = e.dur||.5, vel = (e.vel||.6)*.32;
  const c = ctx.createOscillator(), m = ctx.createOscillator(), mg = ctx.createGain(), g = ctx.createGain(), pan = ctx.createStereoPanner? ctx.createStereoPanner():null;
  c.frequency.value = f; m.frequency.value = f*T.ratio;
  const idx = T.idx*(.6+M.p.bloom*.6);
  mg.gain.setValueAtTime(f*idx,t); mg.gain.exponentialRampToValueAtTime(Math.max(1,f*T.idxEnd),t+dur*.8);
  g.gain.setValueAtTime(0,t); g.gain.linearRampToValueAtTime(vel,t+T.atk);
  g.gain.setTargetAtTime(vel*.55,t+T.atk,dur*.3); g.gain.setTargetAtTime(0,t+dur*.6,T.rel*.35);
  m.connect(mg).connect(c.frequency);
  if(pan){ pan.pan.value = e.bird? (e.bird.u*2-1)*.7 : 0; c.connect(g).connect(pan).connect(A.bus); } else c.connect(g).connect(A.bus);
  const end = t+dur*.6+T.rel*2.2;
  c.start(t); m.start(t); c.stop(end); m.stop(end); voices++;
  c.onended = ()=>{voices--; g.disconnect(); if(pan) pan.disconnect();};
};
M.on('schedule', e=>{ if(e.kind!=='tick') A.note(e); });
M.on('state', o=>A.setState(o.s));
})();
