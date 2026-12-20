// ST Guitar: hardware drawn like the amp and cab (pedals, rack units): faint contour lines from each outline in to
// its controls, knobs standing out with ribbed sides, grey lines that take on the amp's colour with the output.
import * as g from './g.mjs';import {A,po,rr,sdRR,sdC,contours} from './amp3.mjs';
const {n,T,TX,DM,FT,LB,WH}=g;
export const mixC=(a,b,t)=>{const h=s=>[1,3,5].map(i=>parseInt(s.slice(i,i+2),16)),P=h(a),Q=h(b);return'#'+P.map((v,i)=>Math.round(v+(Q[i]-v)*t).toString(16).padStart(2,'0')).join('')};
let uid=0;

export function hwKit(c,lv){
 const H={g:'',under:'',top:'',t:'',hs:''},ink=mixC('#b6b3bf',c,.32*lv),hot=l=>mixC(c,'#ffffff',l);H.ink=ink;H.hot=hot;
 const p=H.p=(d,o)=>H.g+=`<path d="${d}" stroke-opacity="${n(o,3)}"/>`;
 const seg=H.seg=(x0,y0,x1,y1,o)=>p(`M${n(x0,1)} ${n(y0,1)}L${n(x1,1)} ${n(y1,1)}`,o);
 const c0=H.c0=(x,y,r,o)=>H.g+=`<circle cx="${n(x,1)}" cy="${n(y,1)}" r="${n(r,1)}" stroke-opacity="${n(o,3)}"/>`;
 const arc=H.arc=(x,y,r,a0,a1)=>{const[p0,q0]=po(x,y,r,a0),[p1,q1]=po(x,y,r,a1);return`M${n(p0,1)} ${n(q0,1)}A${n(r,1)} ${n(r,1)} 0 ${a1-a0>180?1:0} 1 ${n(p1,1)} ${n(q1,1)}`};
 H.hex=(x,y,r)=>{let d='';for(let i=0;i<6;i++){const t=Math.PI/3*i;d+=(i?'L':'M')+n(x+r*Math.cos(t),1)+' '+n(y+r*Math.sin(t),1)}return d+'Z'};
 H.on=(d,w=1.6)=>H.hs+=`<path d="${d}" stroke-width="${w}"/>`;
 // engraved lettering, as on the amp
 H.E=(x,y,t,s=9,a='middle',ls=.16)=>H.t+=T(x,y,t.toUpperCase(),s,ink,{a,w:600,x:`letter-spacing="${ls}em"`});
 // a knob as on the amp: its scale on the plate, the knob standing out with its ribbed side, rings on its face, the pointer
 H.knob=(x,y,r,v)=>{const z=r*.3,fy=y+z;
  for(let i=0;i<=10;i++){const a=A(i/10),[a0,b0]=po(x,y,r*1.28,a),[a1,b1]=po(x,y,r*(i%5?1.42:1.54),a);seg(a0,b0,a1,b1,i%5?.3:.55)}
  p(`M${n(x-r,1)} ${n(y,1)}A${r} ${r} 0 0 1 ${n(x+r,1)} ${n(y,1)}`,.55);seg(x-r,y,x-r,fy,.55);seg(x+r,y,x+r,fy,.55);
  for(let a=-75;a<=75;a+=10){const[a0,b0]=po(x,y,r,a),[a1,b1]=po(x,fy,r,a);seg(a0,b0,a1,b1,.24)}
  H.under+=`<circle cx="${n(x,1)}" cy="${n(fy,1)}" r="${n(r,1)}" fill="#100f13"/>`;
  c0(x,fy,r,.95);c0(x,fy,r*.74,.42);c0(x,fy,r*.5,.26);c0(x,fy,r*.27,.18);p(arc(x,fy,r*.87,-70,-15),.6);
  const[px,py]=po(x,fy,r*.93,A(v)),[qx,qy]=po(x,fy,r*.22,A(v));seg(qx,qy,px,py,.95)};
 // a lamp: bezel, faceted jewel, its light
 H.led=(x,y,on,r=6)=>{p(H.hex(x,y,r*1.5),.55);c0(x,y,r,.85);c0(x,y,r*.55,.45);
  if(on){const id='hl'+(uid++);H.top+=`<radialGradient id="${id}"><stop offset="0" stop-color="${hot(.35)}" stop-opacity="${n(.55+.35*lv,2)}"/><stop offset=".3" stop-color="${c}" stop-opacity=".35"/><stop offset="1" stop-color="${c}" stop-opacity="0"/></radialGradient><circle cx="${n(x,1)}" cy="${n(y,1)}" r="${n(r*5,1)}" fill="url(#${id})"/><circle cx="${n(x,1)}" cy="${n(y,1)}" r="${n(r*.55,1)}" fill="${hot(.5)}"/>`}};
 // a small bat toggle: nut, lever, ball
 H.mini=(x,y,on)=>{p(H.hex(x,y,6),.6);c0(x,y,3.2,.6);const ty=on?y-12:y+8;seg(x-1.3,y,x-.7,ty,.85);seg(x+1.3,y,x+.7,ty,.85);c0(x,ty,2.1,.9)};
 // a jack: nut and socket
 H.jack=(x,y,r=8)=>{p(H.hex(x,y,r),.6);c0(x,y,r*.62,.85);c0(x,y,r*.36,.45)};
 H.screw=(x,y,r=4.5)=>{c0(x,y,r,.6);seg(x-r*.6,y-r*.6,x+r*.6,y+r*.6,.5)};
 // grip dots: what you drag by
 H.grip=(x,y,cols=2,rows=3)=>{for(let i=0;i<cols;i++)for(let j=0;j<rows;j++)H.t+=`<circle cx="${n(x+(i-(cols-1)/2)*6,1)}" cy="${n(y+(j-(rows-1)/2)*6,1)}" r="1.5" fill="${LB}" fill-opacity=".7"/>`};
 // faint contour lines inside a shape, from just inside its edge in to its controls (cut out with a mask where needed)
 H.field=(box,inside,feats,N=8,o0=.26,o1=.14,step=2)=>{const f=(x,y)=>{let e=0;for(const F of feats)e+=Math.exp(-(F[0]==='c'?sdC(x,y,F[1],F[2],F[3]):sdRR(x,y,F[1],F[2],F[3],F[4],F[5]))/14);return -14*Math.log(e)};
  contours(box,inside,f,N,step,1.1).forEach(({lv:t,d})=>p(d,o0-o1*t))};
 // an outline with the amp's soft glow round it, filled dark
 H.body=(d,fill='#100f13')=>{H.under+=`<path d="${d}" fill="${fill}"/><path d="${d}" fill="none" stroke="${c}" stroke-width="5" stroke-opacity="${n(.26*lv,2)}" filter="url(#gw8)"/>`};
 H.out=()=>H.under+`<g fill="none" stroke-linecap="round" stroke-linejoin="round"><g stroke="#bdbac6" stroke-width="1">${H.g}</g><g stroke="${c}" stroke-width="1.05" opacity="${n(.55*lv,2)}">${H.g}</g>`+
  `<g stroke="${c}" stroke-opacity=".5" filter="url(#gw3)">${H.hs.replace(/stroke-width="([\d.]+)"/g,(q,v)=>`stroke-width="${+v+3}"`)}</g><g stroke="${hot(.18)}">${H.hs}</g></g>`+H.top+H.t;
 return H}

/** A drive pedal seen a little from above: three knobs, its lamp, its name in outlined letters, the footswitch, jacks on top. */
export function pedal(cx,y0,c,lv,o){const H=hwKit(c,lv),w=280,h=470,x0=cx-w/2,r=22,z=18,{p,seg,c0}=H;
 // the enclosure: its top, and its front side showing below
 const side=`M${x0} ${y0+h-r}V${y0+h-r+z}A${r} ${r} 0 0 0 ${x0+r} ${y0+h+z}H${x0+w-r}A${r} ${r} 0 0 0 ${x0+w} ${y0+h-r+z}V${y0+h-r}`;
 H.body(side+'Z','#0c0b0e');H.body(rr(x0,y0,w,h,r));p(side,.7);[6,12].forEach((d,i)=>p(`M${x0+r*.5} ${y0+h+d}H${x0+w-r*.5}`,[.3,.16][i]));
 p(rr(x0,y0,w,h,r),.95);p(rr(x0+3.5,y0+3.5,w-7,h-7,r-3.5),.3);
 // jacks on top: in, power, out
 [[cx-80,'In'],[cx+80,'Out']].forEach(([x,t])=>{H.under+=`<path d="${rr(x-13,y0-14,26,16,3)}" fill="#0c0b0e"/>`;p(rr(x-13,y0-14,26,16,3),.7);H.jack(x,y0-14,7);H.E(x,y0+22,t,8)});
 p(rr(cx-9,y0-10,18,12,2.5),.6);c0(cx,y0-6,3,.6);H.E(cx,y0+22,'9V',8);
 // controls
 const K=[[cx-74,y0+102,29,o.knobs[0]],[cx+74,y0+102,29,o.knobs[2]],[cx,y0+160,23,o.knobs[1]]];
 K.forEach(([x,y,kr,[t,v]])=>{H.knob(x,y,kr,v);H.E(x,y+kr*1.3+kr*.3+16,t,9.5)});
 const ly=y0+238;H.led(cx,ly,o.on,5.5);
 const ny=y0+318;
 const id='pn'+(uid++);H.under+=`<filter id="${id}" filterUnits="userSpaceOnUse" x="${x0}" y="${ny-60}" width="${w}" height="90"><feGaussianBlur stdDeviation="2.5"/></filter>`;
 const name=(st,ex='')=>`<text x="${cx}" y="${ny}" text-anchor="middle" font-size="40" font-weight="700" letter-spacing=".12em" ${st} ${ex}>${o.name.toUpperCase()}</text>`;
 H.top+=name(`fill="none" stroke="${c}" stroke-width="3" stroke-opacity="${n(.35*lv,2)}"`,`filter="url(#${id})"`)+name('fill="none" stroke="#bdbac6" stroke-width="1"')+name(`fill="none" stroke="${c}" stroke-width="1.05" stroke-opacity="${n(.55*lv,2)}"`);
 H.E(cx,ny+24,o.sub,8.5,'middle',.3);
 // the footswitch: nut, then the switch standing out of it
 const fy=y0+400;p(H.hex(cx,fy,27),.6);p(H.hex(cx,fy,22),.3);
 p(`M${cx-15} ${fy}A15 15 0 0 1 ${cx+15} ${fy}`,.55);seg(cx-15,fy,cx-15,fy+6,.55);seg(cx+15,fy,cx+15,fy+6,.55);
 for(let a=-75;a<=75;a+=15){const[a0,b0]=po(cx,fy,15,a),[a1,b1]=po(cx,fy+6,15,a);seg(a0,b0,a1,b1,.24)}
 H.under+=`<circle cx="${cx}" cy="${fy+6}" r="15" fill="#100f13"/>`;c0(cx,fy+6,15,.95);c0(cx,fy+6,10,.4);c0(cx,fy+6,5,.22);
 // behind it all, lines from the edge in to the controls
 H.field([x0,y0,w,h],(x,y)=>sdRR(x,y,x0+7,y0+7,w-14,h-14,r-6),[...K.map(([x,y,kr])=>['c',x,y+4,kr*1.62]),['c',cx,ly,16],['r',x0+22,ny-40,w-44,72,24],['c',cx,fy+3,34],['r',cx-110,y0+8,220,22,10]],9,.26,.15);
 return H.out()}

/** A rack unit: ears with screws and grips, the panel lined in to its controls, its name engraved. kind: comp, delay, reverb */
export function rack(x0,y,w,h,c,lv,o){const H=hwKit(c,lv),{p,seg,c0,hot}=H,ear=46,fx0=x0+ear,fw=w-2*ear,cy=y+h/2;
 H.body(rr(x0,y,w,h,8));p(rr(x0,y,w,h,8),.95);p(rr(x0+3.5,y+3.5,w-7,h-7,5),.3);
 [fx0,x0+w-ear].forEach(x=>{const id='ed'+(uid++);H.under+=`<linearGradient id="${id}" gradientUnits="userSpaceOnUse" x1="0" x2="0" y1="${y}" y2="${y+h}"><stop offset="0" stop-color="#bdbac6" stop-opacity="0"/><stop offset=".2" stop-color="#bdbac6" stop-opacity=".35"/><stop offset=".8" stop-color="#bdbac6" stop-opacity=".35"/><stop offset="1" stop-color="#bdbac6" stop-opacity="0"/></linearGradient>`;H.t+=`<line x1="${x}" x2="${x}" y1="${y+6}" y2="${y+h-6}" stroke="url(#${id})"/>`});
 [x0+ear/2,x0+w-ear/2].forEach(x=>{H.screw(x,y+24);H.screw(x,y+h-24);H.grip(x,cy)});
 // name and power
 H.E(fx0+26,y+30,o.name,10.5,'start',.24);H.led(fx0+38,cy+4,1,4.5);H.E(fx0+38,cy+36,'On',8);
 const feats=[['r',fx0+10,y+12,200,26,12],['c',fx0+38,cy+4,22]],kx=(i)=>o.k0+i*o.dk,ky=cy+2;
 // the window: a meter, a readout or a choice
 const wx=fx0+86,wy=y+38,ww=180,wh=h-62;feats.push(['r',wx-8,wy-8,ww+16,wh+16,16]);
 H.under+=`<path d="${rr(wx,wy,ww,wh,10)}" fill="#0b0a0d"/>`;p(rr(wx,wy,ww,wh,10),.75);p(rr(wx+3,wy+3,ww-6,wh-6,7.5),.22);
 const gid='wg'+(uid++),clip='wc'+(uid++);H.top+=`<clipPath id="${clip}"><path d="${rr(wx+1,wy+1,ww-2,wh-2,9)}"/></clipPath><radialGradient id="${gid}" gradientUnits="userSpaceOnUse" cx="${wx+ww/2}" cy="${wy+wh}" r="${ww*.62}"><stop offset="0" stop-color="${c}" stop-opacity="${n(.34*lv,2)}"/><stop offset="1" stop-color="${c}" stop-opacity="0"/></radialGradient><rect x="${wx}" y="${wy}" width="${ww}" height="${wh}" fill="url(#${gid})" clip-path="url(#${clip})"/>`;
 if(o.kind==='comp'){// a needle meter of the gain reduction
  const px=wx+ww/2,py=wy+wh+26,R=wh+4;for(let i=0;i<=10;i++){const a=-48+9.6*i,[a0,b0]=po(px,py,R-12,a),[a1,b1]=po(px,py,R-(i%5?18:22),a);if(i>=7)H.on(`M${n(a0,1)} ${n(b0,1)}L${n(a1,1)} ${n(b1,1)}`,1.3);else seg(a0,b0,a1,b1,i%5?.4:.7)}
  H.p(H.arc(px,py,R-12,-48,48),.4);const[nx,ny]=po(px,py,R-8,-14),nd=`M${n(px,1)} ${n(py,1)}L${n(nx,1)} ${n(ny,1)}`;H.top+=`<g clip-path="url(#${clip})" fill="none" stroke-linecap="round"><path d="${nd}" stroke="${c}" stroke-width="4.4" stroke-opacity=".5" filter="url(#gw3)"/><path d="${nd}" stroke="${hot(.3)}" stroke-width="1.4"/></g>`;
  H.t+=`<g clip-path="url(#${clip})"></g>`;H.E(px,wy+wh-10,'Gain reduction',7,'middle',.18);H.top+='';
  [['−20',-38],['−5',0],['0',38]].forEach(([s,a])=>{const[tx,ty]=po(px,py,R-30,a);H.t+=T(tx,ty+3,s,8,FT,{a:'middle',w:600})})}
 if(o.kind==='delay'){// the time, lit like a display
  const t=`<text x="${wx+ww/2}" y="${wy+wh/2+8}" text-anchor="middle" font-size="30" font-weight="600" letter-spacing=".02em"`;
  H.top+=`${t} fill="${c}" fill-opacity=".55" filter="url(#gw3)">380<tspan font-size="14" dx="4">ms</tspan></text>${t} fill="${hot(.45)}">380<tspan font-size="14" dx="4" fill="${hot(.2)}">ms</tspan></text>`;
  H.E(wx+ww/2,wy+wh-12,'1/8 dotted · Synced',7,'middle',.16)}
 if(o.kind==='reverb'){// the kind of space: three lamps
  ['Room','Hall','Plate'].forEach((s,i)=>{const lx=wx+30+i*60,ly=wy+wh/2-6;c0(lx,ly,5,.7);if(i===1){H.top+=`<circle cx="${lx}" cy="${ly}" r="16" fill="${c}" fill-opacity=".3" filter="url(#gw3)"/><circle cx="${lx}" cy="${ly}" r="3.6" fill="${hot(.5)}"/>`}H.E(lx,ly+24,s,8,'middle',.14)})}
 // knobs and switches
 o.knobs.forEach(([t,v],i)=>{const x=kx(i);H.knob(x,ky-6,19,v);H.E(x,ky+42,t,8.5);feats.push(['c',x,ky,34])});
 (o.minis||[]).forEach(([t,on],i)=>{const x=kx(o.knobs.length)+i*64-10;H.mini(x,ky-4,on);H.E(x,ky+42,t,8.5);feats.push(['c',x,ky,24])});
 H.field([fx0,y,fw,h],(px,py)=>sdRR(px,py,fx0+6,y+6,fw-12,h-12,4),feats,6,.22,.12);
 return H.out()}
