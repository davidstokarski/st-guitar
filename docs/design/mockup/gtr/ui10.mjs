// The window's controls drawn in the amp's own lines: thin grey lines that take on the amp's colour with the output,
// and the parts that are on (a scale up to its value, a level, the chosen choice, a curve) glowing.
import * as g from './g.mjs';import {A,po,rr,sdRR,sdC,contours} from './amp3.mjs';import {MC,shape} from '../ag/d.mjs';import {icon} from './amp4.mjs';
const {n,T,TX,DM,FT,LB,WH}=g;
const mixC=(a,b,t)=>{const h=s=>[1,3,5].map(i=>parseInt(s.slice(i,i+2),16)),P=h(a),Q=h(b);return'#'+P.map((v,i)=>Math.round(v+(Q[i]-v)*t).toString(16).padStart(2,'0')).join('')};
let uid=0;
export const glowDefs=`<radialGradient id="kdisc" cx=".38" cy=".3" r=".8"><stop offset="0" stop-color="#2a2930"/><stop offset="1" stop-color="#141317"/></radialGradient><filter id="gw3" filterUnits="userSpaceOnUse" x="0" y="0" width="1600" height="1018"><feGaussianBlur stdDeviation="3"/></filter><filter id="gw6" filterUnits="userSpaceOnUse" x="0" y="0" width="1600" height="1018"><feGaussianBlur stdDeviation="6"/></filter>`;

/** A drawing kit: collect lines, lit lines, lit fills and text, then out() layers them like the amp. */
export function kit(c,lv){
 const K={gl:'',hs:'',hf:'',under:'',top:'',t:''},hot=l=>mixC(c,'#ffffff',l);K.hot=hot;
 K.p=(d,op)=>K.gl+=`<path d="${d}" stroke-opacity="${n(op,3)}"/>`;
 K.seg=(x0,y0,x1,y1,op)=>K.p(`M${n(x0,1)} ${n(y0,1)}L${n(x1,1)} ${n(y1,1)}`,op);
 K.circ=(cx,cy,r,op)=>K.gl+=`<circle cx="${n(cx,1)}" cy="${n(cy,1)}" r="${n(r,1)}" stroke-opacity="${n(op,3)}"/>`;
 K.arc=(cx,cy,r,a0,a1)=>{const[p0,q0]=po(cx,cy,r,a0),[p1,q1]=po(cx,cy,r,a1);return`M${n(p0,1)} ${n(q0,1)}A${n(r,1)} ${n(r,1)} 0 ${a1-a0>180?1:0} 1 ${n(p1,1)} ${n(q1,1)}`};
 K.on=(d,wd=1.6)=>K.hs+=`<path d="${d}" stroke-width="${wd}"/>`;
 K.onC=(cx,cy,r,wd=1.1)=>K.hs+=`<circle cx="${n(cx,1)}" cy="${n(cy,1)}" r="${n(r,1)}" stroke-width="${wd}"/>`;
 K.onF=e=>K.hf+=e;
 // a line that fades at its ends, across or down
 K.fade=(x0,x1,y,op=.16)=>{const id='fd'+(uid++);K.under+=`<linearGradient id="${id}" gradientUnits="userSpaceOnUse" x1="${x0}" x2="${x1}" y1="0" y2="0"><stop offset="0" stop-color="#bdbac6" stop-opacity="0"/><stop offset=".25" stop-color="#bdbac6" stop-opacity="${op}"/><stop offset=".75" stop-color="#bdbac6" stop-opacity="${op}"/><stop offset="1" stop-color="#bdbac6" stop-opacity="0"/></linearGradient>`;K.t+=`<line x1="${x0}" x2="${x1}" y1="${n(y,1)}" y2="${n(y,1)}" stroke="url(#${id})"/>`};
 K.pill=(px,py,pw,ph,op=.42)=>K.p(rr(px,py,pw,ph,ph/2),op);
 K.menu=(px,py,pw,ph,op=.42)=>{K.under+=`<path d="${rr(px,py,pw,ph,ph/2)}" fill="#0b0a0d" fill-opacity=".78"/>`;K.pill(px,py,pw,ph,op)};
 K.toggle=(tx,ty,st,s=1)=>{const w=34*s,h=18*s;K.pill(tx,ty,w,h,.5);const cx=st?tx+w-h/2:tx+h/2;if(st){K.under+=`<path d="${rr(tx,ty,w,h,h/2)}" fill="${c}" fill-opacity=".26"/>`;K.on(rr(tx,ty,w,h,h/2),1.1);K.t+=`<circle cx="${n(cx,1)}" cy="${n(ty+h/2,1)}" r="${n(5.2*s,1)}" fill="${WH}"/>`}else K.circ(cx,ty+h/2,4.6*s,.55)};
 K.chev=(cx,cy,op=.75)=>K.p(`M${cx-4.5} ${cy-2.2}L${cx} ${cy+2.3}L${cx+4.5} ${cy-2.2}`,op);
 // the chosen one of a few: an outlined pill, the chosen part outlined in glowing colour
 K.choice=(x,y,w,h,items,sel,fs=14)=>{const k=w/items.length;K.menu(x,y,w,h,.42);const sx=x+sel*k+3;K.on(rr(sx,y+3,k-6,h-6,(h-6)/2),1.1);K.under+=`<path d="${rr(sx,y+3,k-6,h-6,(h-6)/2)}" fill="${c}" fill-opacity=".22"/>`;items.forEach((s,i)=>K.t+=T(x+k*(i+.5),y+h/2+fs*.36,s,fs,i===sel?TX:DM,{a:'middle',w:600}))};
 K.btn=(bx,by,bw,s,st,h=32)=>{K.menu(bx,by,bw,h,.42);if(st){K.on(rr(bx+3,by+3,bw-6,h-6,(h-6)/2),1.1);K.under+=`<path d="${rr(bx+3,by+3,bw-6,h-6,(h-6)/2)}" fill="${c}" fill-opacity=".22"/>`}K.t+=T(bx+bw/2,by+h/2+5,s,14,st?TX:LB,{a:'middle',w:600})};
 // a knob as in the rest of the suite: a dark disc with an open outline, the value as a glowing arc round it
 // (from the middle when it goes both ways), a white pointer; one faint ring inside ties it to the lines
 K.knob=(kx,ky,r,v,bi)=>{const R2=r+6,a1=A(v),a0=bi?0:-135;
  K.p(K.arc(kx,ky,R2,-135,135),.2);
  if(Math.abs(a1-a0)>1)K.on(K.arc(kx,ky,R2,Math.min(a0,a1),Math.max(a0,a1)),2.2);else{const[p0,q0]=po(kx,ky,R2-3,0),[p1,q1]=po(kx,ky,R2+3,0);K.on(`M${n(p0,1)} ${n(q0,1)}L${n(p1,1)} ${n(q1,1)}`,1.8)}
  K.under+=`<circle cx="${n(kx,1)}" cy="${n(ky+1.5,1)}" r="${n(r+1,1)}" fill="#000" fill-opacity=".45" filter="url(#gw3)"/><circle cx="${n(kx,1)}" cy="${n(ky,1)}" r="${n(r,1)}" fill="url(#kdisc)"/>`;
  K.p(K.arc(kx,ky,r,-140,140),.6);K.circ(kx,ky,r*.68,.13);
  const[px,py]=po(kx,ky,r*.86,a1),[qx,qy]=po(kx,ky,r*.4,a1);K.t+=`<path d="M${n(qx,1)} ${n(qy,1)}L${n(px,1)} ${n(py,1)}" stroke="${WH}" stroke-width="2.2" stroke-linecap="round"/>`};
 // a level: two outlined slots, a glowing line in each up to the level, the peak held above it
 K.meter=(x,y,h,v)=>{[0,11].forEach((d,i)=>{const X=x+d+3.5,lv2=v-i*.03,top=y+h*(1-lv2);K.p(rr(x+d,y,7,h,3.5),.4);K.on(`M${X} ${n(y+h-4,1)}L${X} ${n(Math.max(top,y+4),1)}`,2.4);K.seg(X-2.2,y+h*(.9-v),X+2.2,y+h*(.9-v),.95)})};

 // a line down that fades at its ends
 K.vfade=(x,y0,y1,op=.4)=>{const id='vf'+(uid++);K.under+=`<linearGradient id="${id}" gradientUnits="userSpaceOnUse" x1="0" x2="0" y1="${y0}" y2="${y1}"><stop offset="0" stop-color="#bdbac6" stop-opacity="0"/><stop offset=".3" stop-color="#bdbac6" stop-opacity="${op}"/><stop offset=".7" stop-color="#bdbac6" stop-opacity="${op}"/><stop offset="1" stop-color="#bdbac6" stop-opacity="0"/></linearGradient>`;K.t+=`<line x1="${n(x,1)}" x2="${n(x,1)}" y1="${y0}" y2="${y1}" stroke="url(#${id})"/>`};
 // a box drawn like the amp's edges: a line, a fainter one inside, a little glow; lit when it is on
 K.box=(bx,by,bw,bh,r,lit)=>{K.under+=`<path d="${rr(bx,by,bw,bh,r)}" fill="#0d0c10"/><path d="${rr(bx,by,bw,bh,r)}" fill="none" stroke="${c}" stroke-width="4" stroke-opacity="${n((lit?.34:.16)*lv,2)}" filter="url(#gw6)"/>`;
  if(lit)K.on(rr(bx,by,bw,bh,r),1.1);else K.p(rr(bx,by,bw,bh,r),.85);K.p(rr(bx+3,by+3,bw-6,bh-6,Math.max(2,r-3)),.26)};
 // a knob as on the amp: its scale on the panel (lit up to the value, from the middle when it goes both ways),
 // the knob standing out with its ribbed side, rings on its face, the pointer
 K.aknob=(x,y,r,v,bi,dim)=>{const z=r*.3,fy=y+z,va=A(v),lo=bi?Math.min(0,va):-135,hi=bi?Math.max(0,va):va;
  for(let i=0;i<=10;i++){const a=A(i/10),[a0,b0]=po(x,y,r*1.28,a),[a1,b1]=po(x,y,r*(i%5?1.42:1.54),a),d=`M${n(a0,1)} ${n(b0,1)}L${n(a1,1)} ${n(b1,1)}`;
   if(!dim&&a>=lo-.5&&a<=hi+.5&&(bi||v>0))K.on(d,i%5?1.4:1.7);else K.p(d,i%5?.3:.55)}
  K.p(`M${n(x-r,1)} ${n(y,1)}A${r} ${r} 0 0 1 ${n(x+r,1)} ${n(y,1)}`,.55);K.seg(x-r,y,x-r,fy,.55);K.seg(x+r,y,x+r,fy,.55);
  for(let a=-75;a<=75;a+=10){const[a0,b0]=po(x,y,r,a),[a1,b1]=po(x,fy,r,a);K.seg(a0,b0,a1,b1,.24)}
  K.under+=`<circle cx="${n(x,1)}" cy="${n(fy,1)}" r="${n(r,1)}" fill="#100f13"/>`;
  K.circ(x,fy,r,.95);K.circ(x,fy,r*.74,.42);K.circ(x,fy,r*.5,.26);K.circ(x,fy,r*.27,.18);K.p(K.arc(x,fy,r*.87,-70,-15),.6);
  const[px,py]=po(x,fy,r*.93,va),[qx,qy]=po(x,fy,r*.22,va);K.t+=`<path d="M${n(qx,1)} ${n(qy,1)}L${n(px,1)} ${n(py,1)}" stroke="${dim?'#8f8d98':'#ece9f2'}" stroke-width="2" stroke-linecap="round"/>`;
  return fy+r};
 // a filled slider in the same lines: the box, filled up to the value with a lit line along its foot; empty reads Off
 K.slider=(sx,sy,sw,sh,f,txt,u)=>{K.box(sx,sy,sw,sh,12,0);const id='sl'+(uid++),X1=sx+sw*f;
  if(f>0){K.under+=`<clipPath id="${id}"><path d="${rr(sx+3,sy+3,sw-6,sh-6,9)}"/></clipPath><g clip-path="url(#${id})"><rect x="${sx}" y="${sy}" width="${n(X1-sx,1)}" height="${sh}" fill="${c}" fill-opacity=".16"/>${[.3,.5,.7].map(k=>`<path d="M${sx} ${n(sy+sh*k,1)}H${n(X1,1)}" stroke="${c}" stroke-opacity=".16"/>`).join('')}</g>`;
   K.on(`M${sx+9} ${sy+sh-5}H${n(X1-1,1)}`,1.8);K.on(`M${n(X1-1,1)} ${sy+7}V${sy+sh-7}`,1.4)}
  K.t+=T(sx+15,sy+sh/2+5.5,f>0?`${txt} <tspan fill="${FT}" font-weight="500">${u}</tspan>`:'Off',15,f>0?TX:FT,{w:600})};
 K.out=()=>K.under+
  `<g fill="none" stroke-linecap="round" stroke-linejoin="round"><g stroke="#bdbac6" stroke-width="1">${K.gl}</g><g stroke="${c}" stroke-width="1.05" opacity="${n(.55*lv,2)}">${K.gl}</g>`+
  `<g stroke="${c}" stroke-opacity=".5" filter="url(#gw3)">${K.hs.replace(/stroke-width="([\d.]+)"/g,(q,v)=>`stroke-width="${+v+3}"`)}</g><g stroke="${hot(.18)}">${K.hs}</g></g>`+
  `<g fill="${c}" fill-opacity=".55" filter="url(#gw3)">${K.hf}</g><g fill="${hot(.3)}">${K.hf}</g>`+K.top+K.t;
 return K}

/** The settings of one side of the cab, laid out like the reference: the microphone (or an IR) with its power in one
 *  control, four knobs like the amp's, the room send as a filled slider that reads Off at the left, phase. Everything is
 *  drawn like the amp's edges; behind it, lines run from the edge round the knobs, like the cab's. */
export function side(x,y,w,h,c,lv,o){
 // a side that is off: faded, nothing lit, no glow
 const off=!o.on;if(off){c='#a9a7b1';lv=0}
 const K=kit(c,lv);if(off)K.on=d=>K.p(d,.8);const m=MC.find(q=>q.k===o.mic),X=x+22,W=w-44,{p,on}=K,clear=[],loops=[],cxp=x+w/2;
 const ink=mixC('#b6b3bf',c,.32*lv),E=(ex,ey,t,s=10.5,a='middle',col=ink)=>K.t+=T(ex,ey,t.toUpperCase(),s,col,{a,w:600,x:'letter-spacing=".14em"'});
 const frame=`<path d="${rr(x,y,w,h,22)}" fill="#100f13" fill-opacity=".9"/><path d="${rr(x,y,w,h,22)}" fill="none" stroke="${c}" stroke-width="5" stroke-opacity="${n(.26*lv,2)}" filter="url(#gw8)"/>`;
 p(rr(x,y,w,h,22),.95);p(rr(x+3.5,y+3.5,w-7,h-7,18.5),.3);
 // the microphone (its menu also loads an IR) and its power: one control, a line between them
 const ty=y+22,bh=40,pw=48,dx=X+W-pw;K.box(X,ty,W,bh,12,0);K.t+=T(X+16,ty+26,m.t,16,TX,{w:600});K.chev(dx-18,ty+20,.85);K.vfade(dx,ty+5,ty+bh-5,.55);
 const pc=dx+pw/2-.5,pcy=ty+bh/2+1,pd=`M${n(pc-5.2,1)} ${n(pcy-5,1)}A7.4 7.4 0 1 0 ${n(pc+5.2,1)} ${n(pcy-5,1)}M${n(pc,1)} ${pcy-9}V${pcy-1}`;
 p(pd,.85);clear.push([X-6,ty-6,W+12,bh+12]);
 // the cab this side plays through
 K.t+=T(X+2,y+92,`<tspan fill="${DM}">Cab</tspan>  ${o.cab}`,13.5,TX,{w:600});K.chev(X+W-8,y+87,.7);clear.push([X-6,y+76,W+12,24]);
 // four knobs like the amp's: value, then the engraved caption
 const cols=[x+w*.27,x+w*.73],rows=[y+178,y+342],r=25;
 o.dials.forEach(([name,f,v,u,bi],i)=>{const kx=cols[i%2],ky=rows[Math.floor(i/2)],fb=K.aknob(kx,ky,r,f,bi);K.t+=g.vt(kx,fb+24,v,u);E(kx,fb+42,name);
  loops.push(['c',kx,ky+4,r*1.54+12]);clear.push([kx-46,fb+6,92,44])});
 // the room: a filled slider, Off at the left
 K.fade(X,X+W,y+466);const ry=y+508;E(cxp,ry,'Room send',11,'middle',o.roomF>0?'#d9d6df':ink);clear.push([X+20,ry-18,W-40,26]);
 K.slider(X,ry+16,W,38,o.roomF,o.room,'dB');loops.push(['r',X-10,ry+6,W+20,58,22]);clear.push([X-6,ry+10,W+12,50]);
 // phase
 K.fade(X,X+W,y+604);const bw=118,bx=cxp-bw/2,by=y+632;K.box(bx,by,bw,34,17,o.phase);E(cxp-10,by+22,'Phase',11,'middle',o.phase?'#f4f2f7':'#d9d6df');
 const ph=`M${cxp+38} ${by+11}A6 6 0 1 1 ${cxp+38} ${by+23}A6 6 0 1 1 ${cxp+38} ${by+11}ZM${cxp+32} ${by+25}L${cxp+44} ${by+9}`;if(o.phase)on(ph,1.4);else p(ph,.85);clear.push([bx-8,by-8,bw+16,50]);loops.push(['r',bx-12,by-12,bw+24,58,29]);
 // the lines behind: from the edge in, round the knobs; cleared where there is text or a control
 const inside=(px,py)=>sdRR(px,py,x+7,y+7,w-14,h-14,16),feat=(px,py)=>{let e=0;for(const L of loops)e+=Math.exp(-(L[0]==='c'?sdC(px,py,L[1],L[2],L[3]):sdRR(px,py,L[1],L[2],L[3],L[4],L[5]))/16);return -16*Math.log(e)};
 let bg='';contours([x,y,w,h],inside,feat,9,2,1.1).forEach(({lv:t,d})=>bg+=`<path d="${d}" stroke-opacity="${n(.36-.2*t,3)}"/>`);
 const bm='bm'+(uid++),back=`<mask id="${bm}" maskUnits="userSpaceOnUse" x="${x}" y="${y}" width="${w}" height="${h}"><rect x="${x}" y="${y}" width="${w}" height="${h}" fill="#fff"/><g fill="#000" filter="url(#gw3)">${clear.map(([a,b,cw,ch])=>`<rect x="${n(a,1)}" y="${n(b,1)}" width="${n(cw,1)}" height="${n(ch,1)}" rx="10"/>`).join('')}</g></mask>`+
  `<g mask="url(#${bm})" fill="none" stroke-linecap="round" stroke-linejoin="round"><g stroke="#bdbac6" stroke-width=".9">${bg}</g><g stroke="${c}" stroke-width=".95" opacity="${n(.55*lv,2)}">${bg}</g></g>`;
 const all=frame+back+K.out();return off?`<g opacity=".42">${all}</g>`:all}
