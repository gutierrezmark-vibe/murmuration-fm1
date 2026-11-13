/* Murmuration sky: aurora, stars, birds with trails, scale lines, constellation, ripples, sparks. */
(function(){
const S = window.MS = {};
const $ = id=>document.getElementById(id);
const cvA=$('aurora'), cvS=$('stars'), cv=$('sky');
const ax=cvA.getContext('2d'), sx=cvS.getContext('2d'), cx=cv.getContext('2d');
const hex = h=>[parseInt(h.slice(1,3),16),parseInt(h.slice(3,5),16),parseInt(h.slice(5,7),16)];
const mix=(a,b,t)=>[a[0]+(b[0]-a[0])*t,a[1]+(b[1]-a[1])*t,a[2]+(b[2]-a[2])*t];
const rgba=(c,a)=>`rgba(${c[0]|0},${c[1]|0},${c[2]|0},${a})`;
S.cur = {}; for(const k of ['p','s','h','g']) S.cur[k]=hex(M.PAL[M.state][k]);
let W=0,H=0,dpr=1, reg={x:0,y:0,w:1,h:1}, ripples=[], sparks=[], twinkles=[], shake=0, aur={I:.35};
S.reg = ()=>reg;
S.resize = ()=>{
  dpr = Math.min(2,window.devicePixelRatio||1); W=innerWidth; H=innerHeight;
  cv.width=W*dpr; cv.height=H*dpr; cvS.width=W*dpr; cvS.height=H*dpr;
  cvA.width=Math.ceil(W/6); cvA.height=Math.ceil(H/6);
  const L=document.querySelector('.left').getBoundingClientRect(), Rr=document.querySelector('.right').getBoundingClientRect(),
        T=document.querySelector('.top').getBoundingClientRect(), D=document.querySelector('.dock').getBoundingClientRect();
  reg = {x:L.right+30, y:T.bottom+70, w:Rr.left-L.right-60, h:D.top-T.bottom-96};
  // static stars
  sx.setTransform(dpr,0,0,dpr,0,0); sx.clearRect(0,0,W,H);
  const r = M.rngFor(9);
  for(let i=0;i<420;i++){const x=r()*W,y=r()*H,s=r()*r()*1.6+.2,a=.15+r()*.55;sx.fillStyle=`rgba(${200+r()*55|0},${210+r()*45|0},255,${a})`;sx.beginPath();sx.arc(x,y,s,0,7);sx.fill();}
  for(let i=0;i<14;i++){const x=r()*W,y=r()*H,l=4+r()*7;const g=sx.createRadialGradient(x,y,0,x,y,l);g.addColorStop(0,'rgba(220,230,255,.7)');g.addColorStop(1,'rgba(220,230,255,0)');
    sx.fillStyle=g;sx.fillRect(x-l,y-l,l*2,l*2);sx.strokeStyle='rgba(220,230,255,.35)';sx.lineWidth=.6;sx.beginPath();sx.moveTo(x-l,y);sx.lineTo(x+l,y);sx.moveTo(x,y-l);sx.lineTo(x,y+l);sx.stroke();}
  twinkles=[];for(let i=0;i<46;i++)twinkles.push({x:r()*W,y:r()*H,s:.6+r()*1.2,ph:r()*6.3,f:.5+r()*1.5});
};
S.px = b=>[reg.x+b.u*reg.w, reg.y+b.v*reg.h];
S.onNote = e=>{
  const b=e.bird; if(!b) return; b.flash=1; const [x,y]=S.px(b);
  const c = e.kind==='motif'?S.cur.h:hex(M.NOTE_COLORS[e.midi%12]);
  if(ripples.length<40) ripples.push({x,y,r:4,life:1,c,w:e.kind==='grace'?.6:1.4});
  if(e.anchor!=null && M.lock>.4) M.anchors[e.anchor].glow=1;
  if(e.kind==='spark' && !M.reduced) burst(x,y,14,1.2);
};
function burst(x,y,n,f){ const P=[S.cur.p,S.cur.s,S.cur.h]; for(let i=0;i<n&&sparks.length<500;i++){const a=Math.random()*6.283,v=(40+Math.random()*260)*f;
  sparks.push({x,y,vx:Math.cos(a)*v,vy:Math.sin(a)*v-60,life:1,d:.5+Math.random()*.9,c:P[(Math.random()*3)|0]});} }
S.onState = s=>{
  if(s==='scatter'){ if(!M.reduced){ M.anchors.forEach(a=>burst(reg.x+a.u*reg.w,reg.y+a.v*reg.h,40,1.6)); shake=1; } }
};
function drawAurora(t,dt){
  const st=M.state, tgt={wander:.4,flock:1,motif:.6,scatter:.85}[st];
  aur.I += (tgt-aur.I)*Math.min(1,dt*.8);
  const w=cvA.width,h=cvA.height, I=aur.I*(st==='scatter'&&!M.reduced?(.8+.2*Math.sin(t*23)):1), tt=M.reduced?0:t;
  const g=ax.createLinearGradient(0,0,0,h); g.addColorStop(0,'#04050D'); g.addColorStop(.55,rgba(mix([4,5,13],S.cur.g,.7),1)); g.addColorStop(1,rgba(S.cur.g,1));
  ax.globalCompositeOperation='source-over'; ax.fillStyle=g; ax.fillRect(0,0,w,h);
  ax.globalCompositeOperation='lighter';
  const cols=[S.cur.p,S.cur.s,S.cur.h,S.cur.p,S.cur.s];
  for(let i=0;i<5;i++){
    const bx = w*(.18+.16*i+.06*Math.sin(tt*.07+i*1.7)), by = h*(.36+.12*Math.sin(tt*.05+i*2.3)), rx=w*(.14+.05*Math.sin(tt*.09+i)), ry=h*(.5+.1*Math.cos(tt*.06+i));
    ax.save(); ax.translate(bx,by); ax.rotate(.25*Math.sin(tt*.04+i)); ax.scale(rx/100,ry/100);
    const rg=ax.createRadialGradient(0,0,0,0,0,100); rg.addColorStop(0,rgba(cols[i],.32*I)); rg.addColorStop(.5,rgba(cols[i],.12*I)); rg.addColorStop(1,rgba(cols[i],0));
    ax.fillStyle=rg; ax.fillRect(-100,-100,200,200); ax.restore();
  }
  if(I>.5){ // curtains
    for(let x=0;x<w;x+=2){ const k=Math.sin(x*.05+tt*.4)*.5+Math.sin(x*.013-tt*.2)*.5; if(k<.1) continue;
      const top=h*(.14+.08*Math.sin(x*.02+tt*.3)), len=h*(.25+.2*k), cc=mix(S.cur.p,S.cur.h,(Math.sin(x*.03+tt*.2)+1)/2);
      const lg=ax.createLinearGradient(0,top,0,top+len); lg.addColorStop(0,rgba(cc,0)); lg.addColorStop(.3,rgba(cc,.16*k*(I-.4))); lg.addColorStop(1,rgba(cc,0));
      ax.fillStyle=lg; ax.fillRect(x,top,2,len); }
  }
}
S.draw = (now,dt,t)=>{
  const T=M.PAL[M.state], k=Math.min(1,dt/1.1);
  for(const key of ['p','s','h','g']) S.cur[key]=mix(S.cur[key],hex(T[key]),k);
  drawAurora(t,dt);
  cx.setTransform(dpr,0,0,dpr,0,0); cx.clearRect(0,0,W,H);
  if(shake>0){ cx.translate((Math.random()-.5)*4*shake,(Math.random()-.5)*4*shake); shake*=Math.exp(-dt*6); if(shake<.02)shake=0; }
  cx.globalCompositeOperation='lighter';
  // twinkles
  for(const s of twinkles){const a=M.reduced?.35:.25+.25*Math.sin(t*s.f+s.ph);cx.fillStyle=`rgba(230,236,255,${a})`;cx.fillRect(s.x,s.y,s.s,s.s);}
  // scale latitude lines
  const D=M.degCount(), L=M.scale().length;
  cx.font='600 10px -apple-system,BlinkMacSystemFont,sans-serif'; cx.textAlign='left'; cx.textBaseline='middle';
  for(let d=0;d<D;d++){ const y=reg.y+M.degToV(d)*reg.h, root=d%L===0;
    cx.strokeStyle= root?rgba(S.cur.p,.22):'rgba(160,180,255,.05)'; cx.lineWidth=root?1:1;
    cx.setLineDash(root?[]:[2,6]); cx.beginPath(); cx.moveTo(reg.x-10,y); cx.lineTo(reg.x+reg.w+10,y); cx.stroke();
    if(root||D<=16){ cx.fillStyle=root?rgba(S.cur.h,.75):'rgba(163,174,211,.38)'; cx.fillText(M.midiName(M.degToMidi(d)),reg.x+reg.w+16,y); } }
  cx.setLineDash([]);
  // constellation
  const Lk=M.lock, cA=Math.max(0,(Lk-.45)/.55);
  if(cA>0){
    cx.lineWidth=1.2; cx.strokeStyle=rgba(S.cur.h,.5*cA); cx.shadowColor=rgba(S.cur.p,.8); cx.shadowBlur=8*cA;
    cx.beginPath(); let first=true;
    M.anchors.forEach((a,i)=>{ if(M.motif[i].deg<0) return; const x=reg.x+a.u*reg.w,y=reg.y+a.v*reg.h; if(first){cx.moveTo(x,y);first=false;} else cx.lineTo(x,y); });
    cx.stroke(); cx.shadowBlur=0;
    M.anchors.forEach((a,i)=>{ if(M.motif[i].deg<0) return; const x=reg.x+a.u*reg.w,y=reg.y+a.v*reg.h, r=10+18*a.glow;
      const g=cx.createRadialGradient(x,y,0,x,y,r*2.2); g.addColorStop(0,rgba(S.cur.h,.85*cA)); g.addColorStop(.25,rgba(S.cur.p,.35*cA)); g.addColorStop(1,rgba(S.cur.p,0));
      cx.fillStyle=g; cx.fillRect(x-r*2.2,y-r*2.2,r*4.4,r*4.4);
      cx.strokeStyle=rgba(S.cur.h,.7*cA); cx.lineWidth=1; const l=6+14*a.glow; cx.beginPath(); cx.moveTo(x-l,y); cx.lineTo(x+l,y); cx.moveTo(x,y-l); cx.lineTo(x,y+l); cx.stroke();
      if(M.motif[i].pin){cx.strokeStyle=rgba(S.cur.h,.8);cx.beginPath();cx.arc(x,y,14,0,7);cx.stroke();} });
  } else { // faint anchor hints while wandering
    M.anchors.forEach((a,i)=>{const x=reg.x+a.u*reg.w,y=reg.y+a.v*reg.h;cx.strokeStyle=rgba(S.cur.h,.08+.1*Lk);cx.lineWidth=1;cx.beginPath();cx.arc(x,y,5,0,7);cx.stroke();});
  }
  // birds + trails
  const TL = M.reduced?6:{wander:28,flock:22,motif:10,scatter:16}[M.state], K=M.K;
  for(const b of M.birds){
    const [x,y]=S.px(b); b.trail.push(x,y); while(b.trail.length>TL*2) b.trail.splice(0,2);
    const base = M.state==='motif'?mix(S.cur.p,S.cur.h,(b.slot%3)/3): mix(S.cur.p,S.cur.s,(b.slot/(K-1))*.8);
    const col = mix(base,S.cur.h,b.flash*.7), n=b.trail.length/2;
    cx.lineCap='round';
    for(let i=1;i<n;i++){ const a=i/n; cx.strokeStyle=rgba(col,a*a*.55); cx.lineWidth=.5+a*2.2*b.m;
      cx.beginPath(); cx.moveTo(b.trail[i*2-2],b.trail[i*2-1]); cx.lineTo(b.trail[i*2],b.trail[i*2+1]); cx.stroke(); }
    const r=(5+b.m*4)*(1+b.flash*1.4);
    const g=cx.createRadialGradient(x,y,0,x,y,r*2.4); g.addColorStop(0,rgba(mix(col,[255,255,255],.6+b.flash*.4),1)); g.addColorStop(.18,rgba(col,.75)); g.addColorStop(.5,rgba(col,.16)); g.addColorStop(1,rgba(col,0));
    cx.fillStyle=g; cx.fillRect(x-r*2.4,y-r*2.4,r*4.8,r*4.8);
  }
  // ripples
  ripples=ripples.filter(p=>{p.life-=dt*(M.reduced?3:2.2); if(p.life<=0) return false; if(!M.reduced) p.r+=dt*90;
    cx.strokeStyle=rgba(p.c,p.life*.7); cx.lineWidth=p.w; cx.beginPath(); cx.arc(p.x,p.y,M.reduced?10:p.r,0,7); cx.stroke(); return true;});
  // sparks
  sparks=sparks.filter(s=>{s.life-=dt/s.d; if(s.life<=0) return false; s.vy+=180*dt; s.vx*=Math.exp(-dt*1.6); s.vy*=Math.exp(-dt*1.6);
    const ox=s.x,oy=s.y; s.x+=s.vx*dt; s.y+=s.vy*dt; cx.strokeStyle=rgba(s.c,s.life); cx.lineWidth=1.6*s.life+.4; cx.beginPath(); cx.moveTo(ox,oy); cx.lineTo(s.x,s.y); cx.stroke(); return true;});
  cx.globalCompositeOperation='source-over';
};
addEventListener('resize',S.resize);
})();
