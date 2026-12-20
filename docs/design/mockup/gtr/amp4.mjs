// ST Guitar, round 4: a high-gain head in its real proportions on a 4x12, all in faded lines that glow with the output
import * as g from './g.mjs';
import {contours,rr,sdRR,sdC,A,po} from './amp3.mjs';
const {n,C,R,L,T,TX,lit,shape}=g;
const p=(d,o)=>`<path d="${d}" stroke-opacity="${n(o,3)}"/>`,c0=(x,y,r,o)=>`<circle cx="${n(x,1)}" cy="${n(y,1)}" r="${n(r,1)}" stroke-opacity="${n(o,3)}"/>`;
const LBL='#a3a0ac',lab=(x,y,t,a='middle',s=5.2)=>{const w=t.length*s*.74+6;F.h+=`<rect x="${n(x-w/2,1)}" y="${n(y-s-1.6,1)}" width="${n(w,1)}" height="${n(s+4,1)}" rx="3" fill="#000"/>`;return T(x,y,t.toUpperCase(),s,LBL,{a,w:600,x:'letter-spacing=".06em"'})};
const hole=(x,y,r)=>{F.h+=`<circle cx="${n(x,1)}" cy="${n(y,1)}" r="${n(r,1)}" fill="#000"/>`};
const arc=(x,y,r,a0,a1)=>{const[x0,y0]=po(x,y,r,a0),[x1,y1]=po(x,y,r,a1);return`M${n(x0,1)} ${n(y0,1)}A${r} ${r} 0 ${a1-a0>180?1:0} 1 ${n(x1,1)} ${n(y1,1)}`};
// the faceplate's controls, drawn like the rest: thin faded lines that join the amp's lines and glow with them (F.g); only names and lamp light on top (F.s)
const F={g:'',s:'',h:''};
const hex=(x,y,r)=>{let d='';for(let i=0;i<6;i++){const t=Math.PI/3*i;d+=(i?'L':'M')+n(x+r*Math.cos(t),1)+' '+n(y+r*Math.sin(t),1)}return d+'Z'};
const seg=(x0,y0,x1,y1,o)=>p(`M${n(x0,1)} ${n(y0,1)}L${n(x1,1)} ${n(y1,1)}`,o);
function knob(x,y,r,v,c,label,ly){hole(x,y,r+6.6);
 for(let i=0;i<=10;i++){const a=A(i/10),[a0,b0]=po(x,y,r+3.6,a),[a1,b1]=po(x,y,r+(i%5?4.8:5.9),a);F.g+=seg(a0,b0,a1,b1,i%5?.28:.5)}
 for(let i=0;i<30;i++){const a=i*12,[a0,b0]=po(x,y,r+.5,a),[a1,b1]=po(x,y,r+2,a);F.g+=seg(a0,b0,a1,b1,.32)}
 F.g+=c0(x,y,r+2,.45)+c0(x,y,r,.9)+c0(x,y,r*.78,.42)+c0(x,y,r*.58,.28)+c0(x,y,r*.38,.18);
 const[px,py]=po(x,y,r+1.2,A(v)),[qx,qy]=po(x,y,r*.2,A(v));F.g+=seg(qx,qy,px,py,.95);
 F.s+=lab(x,ly,label);return''}
const mini=(x,y,on,label,ly)=>{const s=on?-1:1,tx=x+(on?1.6:-1.6),ty=y+s*8;hole(x,y,6.4);hole((x+tx)/2,(y+ty)/2,4);hole(tx,ty,3.2);F.g+=p(hex(x,y,4.4),.7)+c0(x,y,2.6,.4)+seg(x-1,y,tx-.7,ty,.8)+seg(x+1,y,tx+.7,ty,.8)+c0(tx,ty,1.5,.85);F.s+=lab(x,ly,label);return''};
const jack=(x,y,label,ly)=>{hole(x,y,8.4);F.g+=p(hex(x,y,6.2),.6)+c0(x,y,4.4,.75)+c0(x,y,3,.45)+c0(x,y,1.6,.3);F.s+=lab(x,ly,label);return''};
const led=(x,y,c,on)=>{hole(x,y,7);F.g+=p(hex(x,y,4.6),.55)+c0(x,y,3.2,.8)+c0(x,y,1.9,.45);for(let i=0;i<6;i++){const[a0,b0]=po(x,y,1.9,i*60+30),[a1,b1]=po(x,y,3.2,i*60+30);F.g+=seg(a0,b0,a1,b1,.3)}
 if(on)F.s+=`<radialGradient id="ledg"><stop offset="0" stop-color="${c}" stop-opacity=".75"/><stop offset=".35" stop-color="${c}" stop-opacity=".3"/><stop offset="1" stop-color="${c}" stop-opacity="0"/></radialGradient><circle cx="${n(x,1)}" cy="${n(y,1)}" r="10" fill="url(#ledg)"/>`;return''};
const rocker=(x,y,on,label,ly)=>{F.h+=`<rect x="${n(x-8,1)}" y="${n(y-11,1)}" width="16" height="22" rx="4" fill="#000"/>`;F.g+=p(rr(x-5.5,y-8.5,11,17,2.2),.85)+p(rr(x-3.8,y-6.8,7.6,13.6,1.6),.4)+seg(x-3.8,y,x+3.8,y,.3);
 const t=on?y-6.8:y;for(let i=1;i<=3;i++)F.g+=seg(x-3,t+i*1.7,x+3,t+i*1.7,.22);
 F.g+=seg(x,y-5.4,x,y-2,on?.85:.4)+c0(x,y+3.4,1.5,on?.4:.85);F.s+=lab(x,ly,label);return''};
/** o: c colour, level 0..1, name, cx, top (of the handle), hw (head width; the rest follows from it), knobs, mics */
export function stack(o){const c=o.c,lv=o.level??.8,cx=o.cx,hw=o.hw,hh=hw/2.95,cw=hw*1.13,ch=cw*.98;
 const hx=cx-hw/2,hy=o.top+14,fy=hy+hh,cx0=cx-cw/2,cy0=fy+7;let geo='',det='',s='';F.g='';F.s='';F.h='';
 // ---- head: covered box, handle, feet; the front is one frame: grille above, faceplate below
 const fx0=hx+hw*.034,fw=hw*.932,gy0=hy+hh*.094,gy1=hy+hh*.665,py1=hy+hh*.915,ph=py1-gy1;
 geo+=p(rr(hx,hy,hw,hh,11),.95)+p(rr(hx+3.5,hy+3.5,hw-7,hh-7,8.5),.3);
 hc(contours([hx,hy,hw,hh],(x,y)=>sdRR(x,y,hx+5,hy+5,hw-10,hh-10,8),(x,y)=>sdRR(x,y,fx0-2,gy0-2,fw+4,py1-gy0+4,5),5,1.2));
 function hc(cs){cs.forEach(({lv:t,d})=>geo+=p(d,.3-.12*t))}
 geo+=p(rr(fx0,gy0,fw,py1-gy0,4),.9);
 const hl=hw*.15;geo+=p(rr(cx-hl-9,hy-7,20,8,2.5),.8)+p(rr(cx+hl-11,hy-7,20,8,2.5),.8)+p(`M${n(cx-hl+9)} ${n(hy-5)}Q${n(cx)} ${n(hy-17)} ${n(cx+hl-9)} ${n(hy-5)}`,.85)+p(`M${n(cx-hl+9)} ${n(hy-1)}Q${n(cx)} ${n(hy-12)} ${n(cx+hl-9)} ${n(hy-1)}`,.45);
 [hx+hw*.07,hx+hw*.87].forEach(x=>geo+=p(rr(x,fy,hw*.06,6,2),.6));
 // grille: contour lines from its frame in to the middle, where the valves glow behind it
 const by=(gy0+py1)/2,GH=py1-gy0;let meshGlow='';
 // a few lines across the grille: they drift, gather at a waist in the middle, and fade out at both ends
 const N=12,H=GH/2-7;let gl='';
 for(let k=0;k<N;k++){const u=-1+2*k/(N-1);let d='';
  for(let i=0;i<=120;i++){const t=i/120,x=fx0+6+t*(fw-12),w=1-.42*Math.exp(-Math.pow((t-.5)/.13,2)),sw=Math.cos(Math.PI*u/2);
   const y=by+H*u*w*(1-.12*Math.sin(2*Math.PI*(t*1.3+.15)))+10*sw*Math.sin(2*Math.PI*(t*1.15)+.9+.45*u)+4*sw*Math.sin(2*Math.PI*(t*2.6)+2.1-.5*u);
   d+=(i?'L':'M')+n(x,1)+' '+n(y,1)}
  gl+=`<path d="${d}" stroke-opacity="${n(.42-.16*Math.abs(u),3)}"/>`;meshGlow+=d}
 geo+=`<g mask="url(#gfade)">${gl}</g>`;
 s+=`<radialGradient id="tube" gradientUnits="userSpaceOnUse" cx="${n(cx)}" cy="${n(by)}" r="${n(fw*.5)}"><stop offset="0" stop-color="${c}" stop-opacity="${n(.95*lv,2)}"/><stop offset=".6" stop-color="${c}" stop-opacity="${n(.35*lv,2)}"/><stop offset="1" stop-color="${c}" stop-opacity="0"/></radialGradient>`;
 s+=`<rect x="${n(fx0+40)}" y="${n(by-14)}" width="${n(fw-80)}" height="28" rx="14" fill="${c}" fill-opacity="${n(.14*lv,2)}" filter="url(#gw30)"/>`;
 // faceplate: brushed metal, sections with their names, the controls
 const ky=gy1+ph*.5,kr=Math.min(8.2,ph*.2),ly=py1-4.2,tY=gy1+6.6,U=u=>fx0+fw*u,X=v=>U(v/462);
 const sec=(u0,u1,t)=>{const m=(X(u0)+X(u1))/2;F.s+=lab(m,tY+2,t,'middle',5);return''};
 let fp='';
 fp+=sec(8,50,'Input')+jack(X(18),ky,'Hi',ly)+jack(X(40),ky,'Lo',ly);
 fp+=sec(58,150,'Preamp')+led(X(64),ky-6,c,1)+knob(X(84),ky,kr,o.knobs[0][1],c,o.knobs[0][0],ly)+mini(X(112),ky,0,'Bright',ly)+mini(X(138),ky,1,'Crunch',ly);
 fp+=sec(158,246,'Equalization');[1,2,3].forEach((k,i)=>fp+=knob(X(172+i*30),ky,kr,o.knobs[k][1],c,o.knobs[k][0],ly));
 fp+=sec(254,366,'Power amp');[4,5,6].forEach((k,i)=>fp+=knob(X(272+i*39),ky,kr,o.knobs[k][1],c,o.knobs[k][0],ly));
 fp+=led(X(388),ky-1,c,1)+rocker(X(416),ky-1,1,'Standby',ly)+rocker(X(446),ky-1,1,'Power',ly);geo+=F.g;fp+=F.s;
 s+=`<linearGradient id="gfadeG" gradientUnits="userSpaceOnUse" x1="${n(fx0)}" x2="${n(fx0+fw)}" y1="0" y2="0"><stop offset="0" stop-color="#000"/><stop offset=".14" stop-color="#fff"/><stop offset=".86" stop-color="#fff"/><stop offset="1" stop-color="#000"/></linearGradient><mask id="gfade" maskUnits="userSpaceOnUse" x="${n(fx0)}" y="${n(gy0)}" width="${n(fw)}" height="${n(GH)}"><rect x="${n(fx0)}" y="${n(gy0)}" width="${n(fw)}" height="${n(GH)}" fill="url(#gfadeG)"/>${F.h}</mask>`;
 // ---- cab: covered box, metal corners, casters; grille cloth behind a piped frame, four speakers seen through it
 const b=cw*.062,gx=cx0+b,gyc=cy0+b,gw=cw-2*b,gh=ch-2*b;
 geo+=p(rr(cx0,cy0,cw,ch,10),.95)+p(rr(cx0+3.5,cy0+3.5,cw-7,ch-7,7.5),.3);
 hc(contours([cx0,cy0,cw,ch],(x,y)=>sdRR(x,y,cx0+6,cy0+6,cw-12,ch-12,7),(x,y)=>sdRR(x,y,gx-3,gyc-3,gw+6,gh+6,6),6,1.4));
 geo+=p(rr(gx,gyc,gw,gh,5),.85)+p(rr(gx+3,gyc+3,gw-6,gh-6,3),.3);
 const corner=(x,y,sx,sy)=>{const k=34;geo+=p(`M${n(x)} ${n(y+sy*k)}V${n(y+sy*9)}Q${n(x)} ${n(y)} ${n(x+sx*9)} ${n(y)}H${n(x+sx*k)}Q${n(x+sx*(k-2))} ${n(y+sy*12)} ${n(x+sx*(k-11))} ${n(y+sy*13)}H${n(x+sx*18)}Q${n(x+sx*13)} ${n(y+sy*13)} ${n(x+sx*13)} ${n(y+sy*18)}V${n(y+sy*(k-11))}Q${n(x+sx*12)} ${n(y+sy*(k-2))} ${n(x)} ${n(y+sy*k)}`,.8)+c0(x+sx*7.5,y+sy*7.5,2,.7)};
 corner(cx0,cy0,1,1);corner(cx0+cw,cy0,-1,1);corner(cx0,cy0+ch,1,-1);corner(cx0+cw,cy0+ch,-1,-1);
 [cx0+cw*.08,cx0+cw*.84].forEach(x=>geo+=p(rr(x,cy0+ch,cw*.08,9,3),.6));
 const ox=cw*.232,oy=gh*.245,SR=cw*.183,sp=[[cx-ox,cy0+ch/2-oy],[cx+ox,cy0+ch/2-oy],[cx-ox,cy0+ch/2+oy],[cx+ox,cy0+ch/2+oy]];
 hc(contours([gx,gyc,gw,gh],(x,y)=>sdRR(x,y,gx+4,gyc+4,gw-8,gh-8,40),(x,y)=>{let e=0;for(const[X,Y]of sp)e+=Math.exp(-sdC(x,y,X,Y,SR+6)/20);return -20*Math.log(e)},9,2));
 sp.forEach(([X,Y])=>{geo+=c0(X,Y,SR+6,.85)+c0(X,Y,SR,.55)+c0(X,Y,SR-5,.3);for(let i=1;i<=9;i++)geo+=c0(X,Y,(SR-5)*(1-i*.075),.24-.015*i);geo+=c0(X,Y,SR*.26,.45)+c0(X,Y,SR*.21,.2);
  [45,135,225,315].forEach(a=>{const[sx,sy]=po(X,Y,SR+6,a);det+=`<circle cx="${n(sx,1)}" cy="${n(sy,1)}" r="3.4" fill="#0f0e12" stroke="#c9c6d0" stroke-opacity=".8" stroke-width=".9"/>`+C(sx,sy,1,'#c9c6d0','fill-opacity=".7"')})});
 // ---- the picture: faded grey lines, the same lines in the amp's colour as loud as the output, a soft light round the outlines
 const id='st'+Math.round(cx);let out=`<defs><g id="${id}">${geo}</g></defs>`;
 out+=`<ellipse cx="${n(cx)}" cy="${n(cy0+ch+10)}" rx="${n(cw*.6)}" ry="18" fill="${c}" fill-opacity="${n(.22*lv,2)}" filter="url(#gw30)"/>`;
 out+=`<path d="${rr(hx,hy,hw,hh,11)}" fill="#100f13"/><path d="${rr(cx0,cy0,cw,ch,10)}" fill="#100f13"/>`;
 out+=`<path d="${rr(hx,hy,hw,hh,11)+rr(cx0,cy0,cw,ch,10)}" fill="none" stroke="${c}" stroke-width="5" stroke-opacity="${n(.3*lv,2)}" filter="url(#gw8)"/>`;
 out+=s+`<use href="#${id}" fill="none" stroke="#bdbac6" stroke-width="1"/><use href="#${id}" fill="none" stroke="${c}" stroke-width="1.05" opacity="${n(.55*lv,2)}"/>`;
 out+=`<path d="${meshGlow}" fill="none" stroke="url(#tube)" stroke-width="1" mask="url(#gfade)"/>`+det+fp;
 // the cable from the high input, down past the cab to the floor
 const jx=X(18),cy1=ky,cab=`M${n(jx)} ${n(cy1)}C${n(jx-2)} ${n(cy1+26)} ${n(hx-6)} ${n(fy-6)} ${n(cx0-12)} ${n(cy0+40)}S${n(cx0-16)} ${n(cy0+ch*.4)} ${n(cx0-18)} ${n(cy0+ch*.75)}S${n(cx0-40)} ${n(cy0+ch+15)} ${n(cx0-150)} ${n(cy0+ch+16)}`;
 out+=`<path d="${cab}" fill="none" stroke="#c9c6d0" stroke-opacity=".7" stroke-width="5" stroke-linecap="round"/><path d="${cab}" fill="none" stroke="#0f0e12" stroke-width="3.2" stroke-linecap="round"/>`;
 // microphones in lines, labels outside the cab
 (o.mics||[]).forEach(([i,dx,dy,rot,k,sc,label,sub,side])=>{const X=sp[i][0]+SR*dx,Y=sp[i][1]+SR*dy;out+=`<g transform="translate(${n(X,1)} ${n(Y,1)}) rotate(${rot})">${shape(k,0,0,'#e4e1ea',sc)}</g>`;
  const tx=side<0?cx0-44:cx0+cw+30,a=side>0?'start':'end';out+=T(tx,sp[i][1]-4,label,14,TX,{a,w:600})+T(tx,sp[i][1]+15,sub,12.5,lit(c,.25),{a,w:600})});
 return out}
/** The amp button's icon: a head on a 4x12, in lines. */
export const icon=(x,y,w,col)=>{const hh=w*.3,cy=y+hh+3,ch=w*.92,hw=w*.86;return`<g fill="none" stroke="${col}" stroke-width="1.5" stroke-linecap="round">`+`<path d="${rr(x+(w-hw)/2,y,hw,hh,3)}"/><path d="M${n(x+(w-hw)/2+3)} ${n(y+hh*.66)}H${n(x+(w+hw)/2-3)}" stroke-opacity=".7"/>`+`<path d="${rr(x,cy,w,ch,4)}"/>`+[[.29,.28],[.71,.28],[.29,.72],[.71,.72]].map(([u,v])=>`<circle cx="${n(x+w*u)}" cy="${n(cy+ch*v)}" r="${n(w*.16)}"/>`).join('')+`</g>`};
