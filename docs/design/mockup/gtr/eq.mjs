// ST Guitar: the EQ after the cab, ST EQ built in. The display is framed like the mic panels, the analyser is drawn as
// lines that take on the amp's colour with the output, each band is woven from thin lines, the curve itself glows,
// and the chosen band's panel floats over the display with the frequency along its arched top, knobs like the amp's.
import * as g from './g.mjs';import {A,po,rr} from './amp3.mjs';import {kit} from './ui10.mjs';import {mixC} from './hw.mjs';
import {smooth,rng,ic} from '../lib.mjs';
const {n,T,TX,DM,FT,LB}=g;
const clamp=(v,a,b)=>Math.max(a,Math.min(b,v));

const resp=(b,f)=>{const w=f/b.f;
 if(b.k==='lc')return 20*Math.log10(Math.max(1e-6,w**4/((1-w*w)**2+(w/b.q)**2)));
 if(b.k==='hc')return 20*Math.log10(Math.max(1e-6,1/((1-w*w)**2+(w/b.q)**2)));
 const G=10**(b.g/40),a=(1-w*w)**2;return 10*Math.log10((a+(w*G/b.q)**2)/(a+(w/(G*b.q))**2))};
// a rhythm tone after the cab: low cut, a little thump, less mud, more bite (dynamic), less fizz, high cut
const BANDS=[{k:'lc',f:82,q:.75,g:0},{k:'bell',f:125,q:1.1,g:2.2},{k:'bell',f:420,q:1.3,g:-3.6},{k:'bell',f:2600,q:1.05,g:3.4,sel:1,dyn:-3},{k:'bell',f:6300,q:3.2,g:-3.4},{k:'hc',f:11500,q:.75,g:0}];
const total=f=>BANDS.reduce((s,b)=>s+resp(b,f),0);
const fl=f=>f>=1000?f/1000+'k':''+f;

export function eqView(c,lv,o={}){
 const K=kit(c,lv),hot=K.hot,{p,on}=K;
 const x=28,y=o.y??186,w=1544,h=o.h??764,gx0=36,gx1=1514,f0=17,f1=23000,y0=y+252,px=196,bot=y+h-42;
 const X=f=>gx0+(gx1-gx0)*Math.log(f/f0)/Math.log(f1/f0),F=xx=>f0*(f1/f0)**((xx-gx0)/(gx1-gx0)),Y=d=>y0-d/12*px;
 const pts=(fn,step=4)=>{const r=[];for(let xx=x+6;xx<=x+w-6;xx+=step)r.push([xx,Y(clamp(fn(F(xx)),-30,30))]);return r};
 const line=q=>q.map((z,i)=>(i?'L':'M')+n(z[0],1)+' '+n(z[1],1)).join('');
 let s='';
 // the frame, as the mic panels
 const cp='eqc';s+=`<clipPath id="${cp}"><path d="${rr(x+3.5,y+3.5,w-7,h-7,18.5)}"/></clipPath><path d="${rr(x,y,w,h,22)}" fill="#100f13" fill-opacity=".92"/><path d="${rr(x,y,w,h,22)}" fill="none" stroke="${c}" stroke-width="5" stroke-opacity="${n(.26*lv,2)}" filter="url(#gw8)"/>`;
 p(rr(x,y,w,h,22),.95);p(rr(x+3.5,y+3.5,w-7,h-7,18.5),.3);
 // the grid: faint lines that fade at their ends
 let gr=`<linearGradient id="eqv" gradientUnits="userSpaceOnUse" x1="0" x2="0" y1="${y+14}" y2="${bot}"><stop offset="0" stop-color="#bdbac6" stop-opacity="0"/><stop offset=".12" stop-color="#bdbac6"/><stop offset=".88" stop-color="#bdbac6"/><stop offset="1" stop-color="#bdbac6" stop-opacity="0"/></linearGradient><linearGradient id="eqh" gradientUnits="userSpaceOnUse" x1="${x+14}" x2="${x+w-14}" y1="0" y2="0"><stop offset="0" stop-color="#bdbac6" stop-opacity="0"/><stop offset=".06" stop-color="#bdbac6"/><stop offset=".94" stop-color="#bdbac6"/><stop offset="1" stop-color="#bdbac6" stop-opacity="0"/></linearGradient>`;
 for(const M of[10,100,1000,10000])for(let k=1;k<10;k++){const f=M*k;if(f<20||f>20000)continue;const maj=[1,2,5].includes(k);gr+=`<line x1="${n(X(f),1)}" x2="${n(X(f),1)}" y1="${y+14}" y2="${bot}" stroke="url(#eqv)" stroke-opacity="${maj?(k===1?.1:.07):.035}"/>`}
 for(let d=-12;d<=12;d+=3)gr+=`<line x1="${x+14}" x2="${x+w-14}" y1="${n(Y(d),1)}" y2="${n(Y(d),1)}" stroke="url(#eqh)" stroke-opacity="${d?(d%6?.035:.06):.18}"/>`;
 s+=gr;
 // the analyser: the guitar after the cab, drawn as lines under its edge that take on the amp's colour
 const r=rng(7),wob=[];for(let i=0;i<34;i++)wob.push([4+i*2.6+r()*3,r()*6.28,(.5+r()*.6)/(1+i*.06)]);
 const sp=f=>{const t=Math.log10(f);let v=.5*clamp((t-1.62)/.45,0,1)**.7;v+=.13*Math.exp(-(((t-2.06)/.07)**2))+.1*Math.exp(-(((t-2.75)/.18)**2))+.09*Math.exp(-(((t-3.38)/.12)**2))+.05*Math.exp(-(((t-3.62)/.06)**2));
  v-=.5*clamp((t-3.68)/.5,0,1)**1.3;let q=0;for(const[fq,ph,a]of wob)q+=a*Math.sin(t*fq*2.2+ph);v+=q*.008*(.6+.5*clamp(t-2,0,2));return clamp(v,0,1)};
 const sline=(k,dy)=>{const q=[];for(let xx=x+6;xx<=x+w-6;xx+=6){const f=F(xx),db=total(f)*.9;q.push([xx,Math.min(bot,bot-sp(f)*(430*k)*10**(db/40)+dy)])}return q};
 const top=sline(1,0);s+=`<linearGradient id="eqs" x1="0" x2="0" y1="0" y2="1"><stop offset="0" stop-color="#bdbac6" stop-opacity=".09"/><stop offset="1" stop-color="#bdbac6" stop-opacity="0"/></linearGradient><path d="${smooth(top)}L${x+w-6} ${bot}L${x+6} ${bot}Z" fill="url(#eqs)"/>`;
 let an='';for(let k=0;k<8;k++)an+=`<path d="${smooth(sline(1-k*.07,k*7))}" stroke-opacity="${[.62,.3,.22,.16,.12,.09,.06,.04][k]}"/>`;
 s+=`<path d="${smooth(top)}" fill="none" stroke="${c}" stroke-width="5" stroke-opacity="${n(.18*lv,2)}" filter="url(#gw6)"/>`;
 const anm='eqam';s+=`<linearGradient id="${anm}g" gradientUnits="userSpaceOnUse" x1="${x}" x2="${x+w}" y1="0" y2="0"><stop offset="0" stop-color="#fff" stop-opacity="0"/><stop offset=".05" stop-color="#fff"/><stop offset=".95" stop-color="#fff"/><stop offset="1" stop-color="#fff" stop-opacity="0"/></linearGradient><mask id="${anm}" maskUnits="userSpaceOnUse" x="${x}" y="${y}" width="${w}" height="${h}"><rect x="${x}" y="${y}" width="${w}" height="${h}" fill="url(#${anm}g)"/></mask>`;
 s+=`<g mask="url(#${anm})" clip-path="url(#${cp})" fill="none" stroke-linecap="round"><g stroke="#bdbac6" stroke-width="1">${an}</g><g stroke="${c}" stroke-width="1.05" opacity="${n(.55*lv,2)}">${an}</g></g>`;
 // each band, woven from thin lines from zero up to its curve; the chosen one lit
 let bd='';BANDS.forEach((b,i)=>{const N=b.sel?9:5,fn=f=>clamp(resp(b,f),-30,16),full=pts(fn),act=full.filter(z=>Math.abs(z[1]-y0)>.6);if(act.length<2)return;
  const e0=act[0][0],e1=act[act.length-1][0],gid='eqb'+i;
  s+=`<linearGradient id="${gid}" gradientUnits="userSpaceOnUse" x1="${n(e0,1)}" x2="${n(e1,1)}" y1="0" y2="0"><stop offset="0" stop-color="#fff" stop-opacity="${e0<x+12?1:0}"/><stop offset=".25" stop-color="#fff"/><stop offset=".75" stop-color="#fff"/><stop offset="1" stop-color="#fff" stop-opacity="${e1>x+w-12?1:0}"/></linearGradient><mask id="${gid}m" maskUnits="userSpaceOnUse" x="${x}" y="${y}" width="${w}" height="${h}"><rect x="${x}" y="${y}" width="${w}" height="${h}" fill="url(#${gid})"/></mask>`;
  let th='';const cut=b.k!=='bell';for(let k=1;k<=N;k++){const u=k/N,q=pts(cut?f=>clamp(resp({...b,f:b.f*2**((b.k==='lc'?-1:1)*(1-u)*1.6)},f),-30,16):f=>fn(f)*u).filter(z=>Math.abs(z[1]-y0)>.6);if(q.length>2)th+=`<path d="${line(q)}" stroke-opacity="${n(k===N?(b.sel?.0:.5):(b.sel?.34:.16)*(.4+.6*u),3)}"/>`}
  bd+=`<g mask="url(#${gid}m)"><path d="${line(full)}L${x+w-6} ${y0}L${x+6} ${y0}Z" fill="${c}" fill-opacity="${b.sel?.13:.035}"/><g fill="none" stroke-linecap="round"><g stroke="${b.sel?c:'#bdbac6'}" stroke-width="1">${th}</g>${b.sel?'':`<g stroke="${c}" opacity="${n(.55*lv,2)}">${th}</g>`}</g></g>`;
  if(b.dyn){const q=pts(f=>clamp(resp({...b,g:b.g+b.dyn},f),-30,16));bd+=`<g mask="url(#${gid}m)"><path d="${line(q)}" fill="none" stroke="${hot(.2)}" stroke-opacity=".55" stroke-width="1.1" stroke-dasharray="3 5" stroke-linecap="round"/></g>`}});
 s+=`<linearGradient id="eqfg" gradientUnits="userSpaceOnUse" x1="0" x2="0" y1="${bot-46}" y2="${bot+4}"><stop offset="0" stop-color="#fff"/><stop offset="1" stop-color="#fff" stop-opacity="0"/></linearGradient><mask id="eqfl" maskUnits="userSpaceOnUse" x="${x}" y="${y}" width="${w}" height="${h}"><rect x="${x}" y="${y}" width="${w}" height="${bot-46-y}" fill="#fff"/><rect x="${x}" y="${bot-46}" width="${w}" height="50" fill="url(#eqfg)"/></mask><g clip-path="url(#${cp})" mask="url(#eqfl)">${bd}</g>`;
 // the curve: lit like everything that is on
 const t=smooth(pts(f=>clamp(total(f),-30,20),5));
 s+=`<g clip-path="url(#${cp})" mask="url(#eqfl)"><path d="${t}" fill="none" stroke="#060508" stroke-width="5" stroke-opacity=".7" filter="url(#gw3)" transform="translate(0 2)"/><path d="${t}" fill="none" stroke="${c}" stroke-width="5" stroke-opacity=".5" filter="url(#gw3)"/><path d="${t}" fill="none" stroke="${hot(.3)}" stroke-width="2" stroke-linecap="round"/></g>`;
 // the band handles: rings on the curve; the chosen one glowing
 BANDS.forEach(b=>{const hx=X(b.f),hy=Y(clamp(total(b.f),-30,20));
  if(b.sel)s+=`<circle cx="${n(hx,1)}" cy="${n(hy,1)}" r="16" fill="${c}" fill-opacity=".35" filter="url(#gw6)"/><circle cx="${n(hx,1)}" cy="${n(hy,1)}" r="7.5" fill="#100f13" stroke="${hot(.35)}" stroke-width="2"/><circle cx="${n(hx,1)}" cy="${n(hy,1)}" r="3" fill="${hot(.45)}"/>`
  +`<path d="M${n(hx-4,1)} ${n(Y(b.g+b.dyn)+2,1)}l4 4 4-4" fill="none" stroke="${hot(.25)}" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"/>`;
  else s+=`<circle cx="${n(hx,1)}" cy="${n(hy,1)}" r="5.6" fill="#100f13" stroke="${mixC('#bdbac6',c,.45)}" stroke-width="1.5"/>`});
 // scale: frequencies along the foot, gain on the right, the range
 [20,50,100,200,500,1000,2000,5000,10000,20000].forEach(f=>s+=T(X(f),y+h-16,fl(f),12,FT,{a:'middle',w:500}));
 [-12,-9,-6,-3,0,3,6,9,12].forEach(d=>{if(d!==12)s+=T(x+w-14,Y(d)-5,d?(d>0?'+':'\u2212')+Math.abs(d):'0',12,d?FT:'#b9b7c0',{a:'end',w:600})});
 K.box(x+w-96,y+16,72,30,10,0);K.t+=T(x+w-60,y+36,'12 dB',13,TX,{a:'middle',w:600});
 s+=ic('pen',x+28,y+h-84,DM,.9)+ic('bars',x+28,y+h-52,DM,.9);
 // the chosen band's panel: floats over the display, the frequency along its arched top
 const sel=BANDS.find(b=>b.sel),cx=X(sel.f),HW=318,yt=y+h-252,ye=yt+24,yb=y+h-50,rc=20,x0=cx-HW,x1=cx+HW;
 const body=(i)=>{const H2=HW-i,Rr=(H2*H2+(ye-yt)**2)/(2*(ye-yt)),a=x0+i,b2=x1-i,r2=rc-i,t2=yt+i,e2=ye+i,bb=yb-i;return`M${n(a,1)} ${n(bb-r2,1)}V${n(e2+r2,1)}Q${n(a,1)} ${n(e2+1,1)} ${n(a+r2,1)} ${n(e2-2,1)}A${n(Rr,1)} ${n(Rr,1)} 0 0 1 ${n(b2-r2,1)} ${n(e2-2,1)}Q${n(b2,1)} ${n(e2+1,1)} ${n(b2,1)} ${n(e2+r2,1)}V${n(bb-r2,1)}Q${n(b2,1)} ${n(bb,1)} ${n(b2-r2,1)} ${n(bb,1)}H${n(a+r2,1)}Q${n(a,1)} ${n(bb,1)} ${n(a,1)} ${n(bb-r2,1)}Z`};
 const Rr=(HW*HW+(ye-yt)**2)/(2*(ye-yt)),cy=yt+Rr,am=Math.asin((HW-rc)/Rr)*180/Math.PI;
 K.under+=`<path d="${body(0)}" fill="#000" fill-opacity=".5" filter="url(#gw8)" transform="translate(0 6)"/><path d="${body(0)}" fill="#100f13" fill-opacity=".96"/><path d="${body(0)}" fill="none" stroke="${c}" stroke-width="5" stroke-opacity="${n(.3*lv,2)}" filter="url(#gw8)"/>`;
 p(body(0),.95);p(body(3.5),.3);
 // the frequency scale along the arch, fading towards its ends; the band's frequency marked in the middle
 const per=62/Rr*180/Math.PI;for(const M of[10,100,1000,10000])for(let k=1;k<10;k++){const f=M*k,a=Math.log2(f/sel.f)*per;if(Math.abs(a)>am-3||f>20000||f<20)continue;
  const maj=[1,2,5].includes(k),op=clamp((am-3-Math.abs(a))/(am*.3),0,1),[ax,ay]=po(cx,cy,Rr-7,a),[bx,by]=po(cx,cy,Rr-(maj?18:13),a);
  K.p(`M${n(ax,1)} ${n(ay,1)}L${n(bx,1)} ${n(by,1)}`,(maj?.75:.4)*op);const dpx=Rr*a*Math.PI/180;if(maj&&op>.3&&Math.abs(dpx)>62){const[lx,ly]=po(cx,cy,Rr-31,a);K.t+=T(lx,ly+4,fl(f),12,FT,{a:'middle',w:500,x:`opacity="${n(op,2)}"`})}}
 on(`M${n(cx,1)} ${yt+2}V${yt+20}`,2.2);K.t+=T(cx,yt+40,'2.60 kHz',15,TX,{a:'middle',w:600});
 // three knobs like the amp's: Q, gain with its dynamic range round it, depth
 const ink=mixC('#b6b3bf',c,.32*lv),E=(ex,ey,tx)=>K.t+=T(ex,ey,tx.toUpperCase(),10.5,ink,{a:'middle',w:600,x:'letter-spacing=".14em"'});
 const ky=yt+108,gb=K.aknob(cx,ky-6,27,.5+3.4/24,1),qb=K.aknob(cx-122,ky,21,.42,0),db=K.aknob(cx+122,ky,21,.3,0);
  K.t+=g.vt(cx,gb+20,'+3.4','dB',undefined,14)+g.vt(cx-122,qb+20,'1.05','',undefined,14)+g.vt(cx+122,db+20,'20','%',undefined,14);
 E(cx,gb+36,'Gain · Range −3');E(cx-122,qb+36,'Q');E(cx+122,db+36,'Depth');
 // left: the shape and the band's switches; right: the channels and the way through the bands
 const lx=x0+22,rx=x1-22-128,by=yt+74;K.box(lx,by,128,34,12,0);K.p(`M${lx+14} ${by+23}c5 0 5.6-11 10-11s5 11 10 11`,.9);K.t+=T(lx+44,by+22,'Bell',14,TX,{w:600});K.chev(lx+110,by+16,.8);
 K.box(rx,by,128,34,12,0);K.p(`M${rx+18} ${by+17}m-5 0a5 5 0 1 0 10 0a5 5 0 1 0 -10 0M${rx+26} ${by+17}m-5 0a5 5 0 1 0 10 0a5 5 0 1 0 -10 0`,.9);K.t+=T(rx+40,by+22,'Stereo',14,TX,{w:600});K.chev(rx+110,by+16,.8);
 const iy=by+62;s+='';K.top+=ic('power',lx+18,iy,hot(.25),.95)+ic('dyn',lx+60,iy,hot(.25),.95)+ic('ear',lx+102,iy,'#bcbac3',.95);
 K.onF(`<circle cx="${lx+18}" cy="${iy}" r="15" fill-opacity=".14"/><circle cx="${lx+60}" cy="${iy}" r="15" fill-opacity=".14"/>`);
 K.top+=ic('left',rx+14,iy,'#bcbac3',.75)+T(rx+36,iy+5,'4',14,TX,{a:'middle',w:600})+ic('right',rx+58,iy,'#bcbac3',.75)+ic('split',rx+90,iy,'#bcbac3',.95)+ic('close',rx+120,iy,'#bcbac3',.9);
 return s+K.out()}
