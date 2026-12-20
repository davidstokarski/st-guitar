// Shared maths + SVG helpers. All ten designs show the same six bands.
export const W=1300,H=776;
export const n=(v,d=1)=>+v.toFixed(d);
export const rng=s=>()=>{s|=0;s=s+0x6D2B79F5|0;let t=Math.imul(s^s>>>15,1|s);t=t+Math.imul(t^t>>>7,61|t)^t;return((t^t>>>14)>>>0)/4294967296};
export const clamp=(v,a,b)=>Math.max(a,Math.min(b,v));
export const lerp=(a,b,t)=>a+(b-a)*t;
export const bands=[
 {k:'lc',f:34,q:.7,g:0,name:'Low Cut'},
 {k:'bell',f:92,q:.95,g:4.2,name:'Bell'},
 {k:'bell',f:330,q:1.1,g:-5.2,name:'Bell'},
 {k:'bell',f:1050,q:1.7,g:2.6,name:'Bell'},
 {k:'bell',f:3200,q:1.15,g:6.4,name:'Bell',dyn:-4,sel:true},
 {k:'hs',f:10500,q:.7,g:4.7,name:'High Shelf'}];
export function resp(b,f,g=b.g){
  const w=f/b.f;
  if(b.k==='lc'){const m=w**4/Math.sqrt((1-w*w)**2+(w/b.q)**2)**2;return 20*Math.log10(Math.max(1e-5,m))}
  const A=10**(g/40);
  if(b.k==='bell'){const a=(1-w*w)**2;return 10*Math.log10((a+(w*A/b.q)**2)/(a+(w/(A*b.q))**2))}
  // high shelf
  const sA=Math.sqrt(A),q=b.q,nr=A-w*w*A*A*1,_=0;
  const num=(A*(1-A*w*w))**2*1+ (A*sA/q*w)**2, den=(A-w*w)**2+(sA/q*w)**2;
  return 10*Math.log10(num/den)-0;
}
export const total=f=>bands.reduce((s,b)=>s+resp(b,f),0);
// axes factory
export function axes({x0=0,x1=W,f0=16,f1=24000,y0=300,db=12,px=240}={}){
  const X=f=>x0+(x1-x0)*Math.log(f/f0)/Math.log(f1/f0);
  const F=x=>f0*(f1/f0)**((x-x0)/(x1-x0));
  const Y=d=>y0-d/db*px;
  return{X,F,Y,x0,x1,y0,f0,f1};
}
export const pts=(ax,fn,step=4)=>{const r=[];for(let x=ax.x0;x<=ax.x1+.01;x+=step)r.push([x,ax.Y(clamp(fn(ax.F(x)),-40,40))]);return r};
export const line=p=>p.map((q,i)=>(i?'L':'M')+n(q[0])+' '+n(q[1])).join('');
// smooth (catmull-rom) path
export function smooth(p,k=.5){let d='M'+n(p[0][0])+' '+n(p[0][1]);for(let i=0;i<p.length-1;i++){const a=p[i-1]||p[i],b=p[i],c=p[i+1],e=p[i+2]||c;d+=`C${n(b[0]+(c[0]-a[0])*k/3)} ${n(b[1]+(c[1]-a[1])*k/3)} ${n(c[0]-(e[0]-b[0])*k/3)} ${n(c[1]-(e[1]-b[1])*k/3)} ${n(c[0])} ${n(c[1])}`}return d}
export const area=(p,y)=>line(p)+`L${n(p[p.length-1][0])} ${y}L${n(p[0][0])} ${y}Z`;
// spectrum 0..1 as a function of position t (0..1 across the display) — musical: kick, bass harmonics, vocal formants, air
export function spectrum(seed=3,rough=1){
  const r=rng(seed),wob=[];for(let i=0;i<46;i++)wob.push([4+i*2.7+r()*3,r()*6.28,(.5+r()*.6)/(1+i*.07)]);
  const pk=[[.145,.016,.30],[.235,.012,.36],[.30,.010,.20],[.345,.009,.22],[.40,.013,.15],[.455,.010,.17],[.52,.018,.12],[.585,.011,.16],[.645,.022,.10],[.72,.02,.13],[.80,.03,.07]];
  return t=>{
    let v=.40-.02*Math.cos(t*5)-.16*Math.max(0,t-.45)-.75*Math.max(0,.12-t)*3.2-2.6*Math.max(0,t-.955)*3;
    for(const[c,w,a]of pk)v+=a*Math.exp(-(((t-c)/w)**2));
    let s=0;for(const[f,p,a]of wob)s+=a*Math.sin(t*f*2.4+p);
    return clamp(v+s*.0125*rough*(.6+t),0.004,1)};
}
export const pol=(cx,cy,r,a)=>{const t=(a-90)*Math.PI/180;return[cx+r*Math.cos(t),cy+r*Math.sin(t)]};
export function arc(cx,cy,r,a0,a1){if(a1<a0)[a0,a1]=[a1,a0];const[x0,y0]=pol(cx,cy,r,a0),[x1,y1]=pol(cx,cy,r,a1);return`M${n(x0,2)} ${n(y0,2)}A${r} ${r} 0 ${a1-a0>180?1:0} 1 ${n(x1,2)} ${n(y1,2)}`}
export const P=(d,a='')=>`<path d="${d}" fill="none" ${a}/>`;
export const Arc=(cx,cy,r,a0,a1,c,w,x='')=>P(arc(cx,cy,r,a0,a1),`stroke="${c}" stroke-width="${w}" stroke-linecap="round" ${x}`);
export const C=(x,y,r,f,x2='')=>`<circle cx="${n(x,2)}" cy="${n(y,2)}" r="${r}" fill="${f}" ${x2}/>`;
export const R=(x,y,w,h,r,f,x2='')=>`<rect x="${n(x,2)}" y="${n(y,2)}" width="${n(w,2)}" height="${n(h,2)}" rx="${r}" fill="${f}" ${x2}/>`;
export const L=(x,y,x1,y1,c,w=1,a='')=>`<line x1="${n(x,2)}" y1="${n(y,2)}" x2="${n(x1,2)}" y2="${n(y1,2)}" stroke="${c}" stroke-width="${w}" ${a}/>`;
export const T=(x,y,s,size,fill,o={})=>`<text x="${n(x)}" y="${n(y)}" font-size="${size}" fill="${fill}" font-weight="${o.w||500}" text-anchor="${o.a||'start'}"${o.ls?` letter-spacing="${o.ls}"`:''}${o.x?' '+o.x:''}>${s}</text>`;
export const lg=(id,stops,v='0 0 0 1',u)=>{const[a,b,c,d]=v.split(' ');return`<linearGradient id="${id}" x1="${a}" y1="${b}" x2="${c}" y2="${d}"${u?' gradientUnits="userSpaceOnUse"':''}>${st(stops)}</linearGradient>`};
export const rg=(id,stops,x='')=>`<radialGradient id="${id}" ${x}>${st(stops)}</radialGradient>`;
const st=s=>s.map(([o,c,a=1])=>`<stop offset="${o}" stop-color="${c}" stop-opacity="${a}"/>`).join('');
export const blur=(id,s,m=60)=>`<filter id="${id}" x="-${m}%" y="-${m}%" width="${100+2*m}%" height="${100+2*m}%"><feGaussianBlur stdDeviation="${s}"/></filter>`;
export const shadow=(id,dy,s,o=.6)=>`<filter id="${id}" x="-120%" y="-150%" width="340%" height="500%"><feDropShadow dx="0" dy="${dy}" stdDeviation="${s}" flood-color="#000" flood-opacity="${o}"/></filter>`;
// 20px-box line icons, drawn from scratch
const I={
 undo:'M4 8h8a4 4 0 0 1 0 8H8M4 8l3.5-3.5M4 8l3.5 3.5',redo:'M16 8H8a4 4 0 0 0 0 8h4M16 8l-3.5-3.5M16 8l-3.5 3.5',
 left:'M12 5l-5 5 5 5',right:'M8 5l5 5-5 5',down:'M5 8l5 5 5-5',up:'M5 12l5-5 5 5',
 power:'M10 3v6M6 5.6a6 6 0 1 0 8 0',close:'M5.5 5.5l9 9M14.5 5.5l-9 9',
 sliders:'M4 6h7M15 6h1M4 14h1M9 14h7M13 4v4M7 12v4',menu:'M4 7h12M4 13h8',
 bell:'M2 14c4 0 4.5-8 8-8s4 8 8 8',hs:'M2 14h4c4 0 4-8 8-8h4',lc:'M3 16c1.5-7 3-10 7-10h8',
 stereo:'M8 5.5a4.5 4.5 0 1 0 0 9a4.5 4.5 0 1 0 0-9M12 5.5a4.5 4.5 0 1 1 0 9a4.5 4.5 0 1 1 0-9',
 ear:'M4 12v-2a6 6 0 0 1 12 0v2M4 12h2v4H4zM14 12h2v4h-2z',pen:'M4 16l1-4 8-8 3 3-8 8zM11.5 5.5l3 3',
 wave:'M3 10h2l2-5 3 10 3-8 1.5 3H17',bars:'M4 15v-4M8 15V6M12 15V9M16 15v-7',split:'M10 17v-6M10 11L5 4M10 11l5-7',
 plus:'M10 4v12M4 10h12',grid:'M4 4h5v5H4zM11 4h5v5h-5zM4 11h5v5H4zM11 11h5v5h-5z',save:'M10 3v9M6 8.5l4 4 4-4M4 16h12',
 dyn:'M3 15l6-6h8M6 4v5M4 6.5L6 4l2 2.5',solo:'M10 6a4 4 0 1 0 0 8a4 4 0 1 0 0-8'};
export const ic=(k,x,y,c,s=1,w=1.5)=>`<g transform="translate(${n(x-10*s,2)} ${n(y-10*s,2)}) scale(${s})"><path d="${I[k]}" fill="none" stroke="${c}" stroke-width="${n(w/s,2)}" stroke-linecap="round" stroke-linejoin="round"/></g>`;
export const pill=(d)=>d;
export const fmtF=f=>f>=1000?n(f/1000,2)+' kHz':f+' Hz';
export const sg=g=>(g>0?'+':g<0?'\u2212':'')+Math.abs(g).toFixed(1);

export const kv=(x,y,a,v,s,ca,cv,o={})=>T(x,y,`<tspan fill="${ca}" font-weight="500">${a}</tspan><tspan dx="7">${v}</tspan>`,s,cv,{w:600,...o});
