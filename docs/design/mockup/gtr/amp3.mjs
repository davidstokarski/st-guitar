// ST Guitar, round 3: the whole stack drawn in faded contour lines, like ST AG's guitar; the lines glow with the output level
import * as g from './g.mjs';
const {n,clamp,lerp,P,C,R,L,T,TX,DM,FT,WH,lit,dk,shape}=g;
let uid=0;
// ---- shapes as signed distances (negative inside)
export const sdRR=(px,py,x,y,w,h,r)=>{const cx=x+w/2,cy=y+h/2,qx=Math.abs(px-cx)-(w/2-r),qy=Math.abs(py-cy)-(h/2-r);return Math.hypot(Math.max(qx,0),Math.max(qy,0))+Math.min(Math.max(qx,qy),0)-r};
export const sdC=(px,py,x,y,r)=>Math.hypot(px-x,py-y)-r;
/** Contour lines of a region whose lines run from its outline (t=0) in to its features (t=1), like a guitar's top into its soundhole. */
export function contours(box,inside,feat,N,step=2.5,o_exp=1){const [x0,y0,w,h]=box,nx=Math.ceil(w/step)+2,ny=Math.ceil(h/step)+2,V=new Float64Array(nx*ny);
 for(let j=0;j<ny;j++)for(let i=0;i<nx;i++){const x=x0-step+i*step,y=y0-step+j*step,a=-inside(x,y),b=feat(x,y);V[j*nx+i]=a<=0?-1:b<=0?2:a/(a+b)}
 const P0=(i,j)=>[x0-step+i*step,y0-step+j*step],out=[];
 for(let k=1;k<=N;k++){const lv=Math.pow(k/(N+1),o_exp),pt=new Map(),adj=new Map();
  const ep=(key,i,j,hor)=>{if(!pt.has(key)){const a=V[j*nx+i],b=hor?V[j*nx+i+1]:V[(j+1)*nx+i],t=(lv-a)/(b-a),[x,y]=P0(i,j);pt.set(key,hor?[x+t*step,y]:[x,y+t*step])}return key};
  const link=(p,q)=>{(adj.get(p)||adj.set(p,[]).get(p)).push(q);(adj.get(q)||adj.set(q,[]).get(q)).push(p)};
  for(let j=0;j<ny-1;j++)for(let i=0;i<nx-1;i++){const a=V[j*nx+i],b=V[j*nx+i+1],c=V[(j+1)*nx+i+1],d=V[(j+1)*nx+i],id=(a>lv?8:0)|(b>lv?4:0)|(c>lv?2:0)|(d>lv?1:0);if(!id||id===15)continue;
   const Tp=()=>ep((j*nx+i)*2,i,j,1),Bt=()=>ep(((j+1)*nx+i)*2,i,j+1,1),Lf=()=>ep((j*nx+i)*2+1,i,j,0),Rt=()=>ep((j*nx+i+1)*2+1,i+1,j,0),m=(a+b+c+d)/4>lv;
   switch(id){case 1:case 14:link(Lf(),Bt());break;case 2:case 13:link(Bt(),Rt());break;case 3:case 12:link(Lf(),Rt());break;case 4:case 11:link(Tp(),Rt());break;case 6:case 9:link(Tp(),Bt());break;case 7:case 8:link(Lf(),Tp());break;
    case 5:if(m){link(Lf(),Tp());link(Bt(),Rt())}else{link(Tp(),Rt());link(Lf(),Bt())}break;case 10:if(m){link(Tp(),Rt());link(Lf(),Bt())}else{link(Lf(),Tp());link(Bt(),Rt())}break}}
  const walk=s=>{const o=[];let cur=s;for(;;){const nb=adj.get(cur);if(!nb||!nb.length)break;const nx_=nb.pop(),bk=adj.get(nx_);bk.splice(bk.indexOf(cur),1);o.push(nx_);cur=nx_}return o};
  let d='';for(const s of adj.keys()){if(!adj.get(s).length)continue;const fw=walk(s),bw=walk(s),ch=bw.reverse().concat([s],fw).map(q=>pt.get(q)),closed=fw.length&&fw[fw.length-1]===s;
   const q=ch.filter((_,i)=>i%2===0||i===ch.length-1);if(q.length<3)continue;d+='M'+q.map(([x,y])=>n(x,1)+' '+n(y,1)).join('L')+(closed?'Z':'')}
  out.push({k,lv,d})}
 return out}
export const rr=(x,y,w,h,r)=>`M${n(x+r)} ${n(y)}H${n(x+w-r)}A${r} ${r} 0 0 1 ${n(x+w)} ${n(y+r)}V${n(y+h-r)}A${r} ${r} 0 0 1 ${n(x+w-r)} ${n(y+h)}H${n(x+r)}A${r} ${r} 0 0 1 ${n(x)} ${n(y+h-r)}V${n(y+r)}A${r} ${r} 0 0 1 ${n(x+r)} ${n(y)}Z`;
const p=(d,o)=>`<path d="${d}" stroke-opacity="${n(o,3)}"/>`,c0=(x,y,r,o)=>`<circle cx="${n(x,1)}" cy="${n(y,1)}" r="${n(r,1)}" stroke-opacity="${n(o,3)}"/>`;
// ---- a dial drawn in lines: ring, pointer, tick marks; the value in the amp's colour
export const A=v=>-135+270*v,po=(x,y,r,a)=>[x+r*Math.sin(a*Math.PI/180),y-r*Math.cos(a*Math.PI/180)];
const arc=(x,y,r,a0,a1)=>{const[x0,y0]=po(x,y,r,a0),[x1,y1]=po(x,y,r,a1);return`M${n(x0,1)} ${n(y0,1)}A${r} ${r} 0 ${a1-a0>180?1:0} 1 ${n(x1,1)} ${n(y1,1)}`};
function ldial(x,y,r,v,c,label){let s='',l='';for(let i=0;i<=10;i++){const a=A(i/10),[a0,b0]=po(x,y,r+5,a),[a1,b1]=po(x,y,r+(i%5===0?10:8),a);l+=p(`M${n(a0,1)} ${n(b0,1)}L${n(a1,1)} ${n(b1,1)}`,i%5===0?.55:.32)}
 l+=c0(x,y,r,.85)+c0(x,y,r*.72,.3);const[px,py]=po(x,y,r*.82,A(v)),[qx,qy]=po(x,y,r*.25,A(v));
 s+=`<circle cx="${n(x,1)}" cy="${n(y,1)}" r="${r}" fill="#0d0c10"/>`+`<g fill="none" stroke="#c9c6d0" stroke-width="1.1">${l}</g>`+`<path d="${arc(x,y,r+2.5,-135,A(v))}" fill="none" stroke="${c}" stroke-width="2.2" stroke-linecap="round"/>`+L(qx,qy,px,py,'#eceaf1',1.8,'stroke-linecap="round"');
 return s+T(x,y+r+27,label,10,'#a29fab',{a:'middle',w:600})}
const ltoggle=(x,y,on,label)=>`<g fill="none" stroke="#c9c6d0" stroke-width="1.1">${c0(x,y,9,.8)+c0(x,y,5,.45)}</g>`+L(x,y,x+(on?3:-3),y+(on?-15:15),'#eceaf1',2.4,'stroke-linecap="round"')+C(x+(on?3:-3),y+(on?-15:15),2.6,'#eceaf1')+(label?T(x,y+37,label,10.5,'#a29fab',{a:'middle',w:600}):'');
const ljack=(x,y)=>`<g fill="none" stroke="#c9c6d0" stroke-width="1.1">${c0(x,y,10,.8)+c0(x,y,6.5,.55)+c0(x,y,3,.4)}</g>`;
/** The stack. o: level 0..1, c: the amp's colour, name, knobs [[label,v]], sw [[label,on]], mics */
export function stack(o){const id='s'+(uid++),c=o.c,lv=o.level??.8,{hx,hy,hw,hh,cx0,cy0,cw,ch}=o;let geo='',det='',top='',d='';
 const cx=hx+hw/2;
 // ---- head: outline, handle with its caps, feet; contour lines flow into the control panel
 const pw=o.pw||hw*.83,ph=o.ph||98,px=cx-pw/2,py=hy+hh-44-ph,hr=28;
 geo+=p(rr(hx,hy,hw,hh,hr),.95);
 const cap=(x)=>p(`M${n(x-34)} ${n(hy)}L${n(x-28)} ${n(hy-14)}H${n(x+28)}L${n(x+34)} ${n(hy)}`,.85),hl=hw*.21;geo+=cap(cx-hl)+cap(cx+hl)+p(`M${n(cx-hl+22)} ${n(hy-14)}C${n(cx-hl*.55)} ${n(hy-42)} ${n(cx+hl*.55)} ${n(hy-42)} ${n(cx+hl-22)} ${n(hy-14)}`,.85)+p(`M${n(cx-hl+22)} ${n(hy-8)}C${n(cx-hl*.55)} ${n(hy-35)} ${n(cx+hl*.55)} ${n(hy-35)} ${n(cx+hl-22)} ${n(hy-8)}`,.45);
 [hx+hw*.1,hx+hw*.83].forEach(x=>geo+=p(rr(x,hy+hh,hw*.07,10,3),.6));
 const hc=contours([hx,hy,hw,hh],(x,y)=>sdRR(x,y,hx+9,hy+9,hw-18,hh-18,56),(x,y)=>sdRR(x,y,px-6,py-6,pw+12,ph+12,34),o.hN||9);
 hc.forEach(({k,lv:t,d:dd})=>geo+=p(dd,.34-.2*t));
 geo+=p(rr(px,py,pw,ph,14),.9)+p(rr(px+5,py+5,pw-10,ph-10,10),.3);
 // ---- cab: outline, frame, corner caps with screws, feet; contour lines flow round the speakers
 const cr=20;geo+=p(rr(cx0,cy0,cw,ch,cr),.95)+p(rr(cx0+13,cy0+13,cw-26,ch-26,cr-8),.45);
 const corner=(x,y,sx,sy)=>{const s=46;geo+=p(`M${n(x)} ${n(y+sy*s)}V${n(y+sy*12)}Q${n(x)} ${n(y)} ${n(x+sx*12)} ${n(y)}H${n(x+sx*s)}Q${n(x+sx*(s-2))} ${n(y+sy*16)} ${n(x+sx*(s-14))} ${n(y+sy*18)}H${n(x+sx*24)}Q${n(x+sx*18)} ${n(y+sy*18)} ${n(x+sx*18)} ${n(y+sy*24)}V${n(y+sy*(s-14))}Q${n(x+sx*16)} ${n(y+sy*(s-2))} ${n(x)} ${n(y+sy*s)}`,.8)+c0(x+sx*10,y+sy*10,2.6,.7)};
 corner(cx0,cy0,1,1);corner(cx0+cw,cy0,-1,1);corner(cx0,cy0+ch,1,-1);corner(cx0+cw,cy0+ch,-1,-1);
 [cx0+cw*.07,cx0+cw*.86].forEach(x=>geo+=p(rr(x,cy0+ch,cw*.07,9,3),.6));
 const N=o.n||2,SR=o.sr||Math.min(ch*.34,cw/(N*2)*.74),sp=N===2?[[cx0+cw*.28,cy0+ch*.52],[cx0+cw*.72,cy0+ch*.52]]:[[cx0+cw*.3,cy0+ch*.29],[cx0+cw*.7,cy0+ch*.29],[cx0+cw*.3,cy0+ch*.73],[cx0+cw*.7,cy0+ch*.73]];
 const cc=contours([cx0,cy0,cw,ch],(x,y)=>sdRR(x,y,cx0+20,cy0+20,cw-40,ch-40,80),(x,y)=>{let e=0;for(const[X,Y]of sp)e+=Math.exp(-sdC(x,y,X,Y,SR+9)/34);return -34*Math.log(e)},o.cN||14);
 cc.forEach(({lv:t,d:dd})=>geo+=p(dd,.36-.2*t));
 // speakers: basket rim with four screws, surround, cone rings fading to the dust cap
 sp.forEach(([X,Y])=>{geo+=c0(X,Y,SR+9,.85)+c0(X,Y,SR,.55);for(let i=1;i<=13;i++)geo+=c0(X,Y,SR*(.93-i*.05),.26-.013*i);geo+=c0(X,Y,SR*.24,.4)+c0(X,Y,SR*.2,.18);
  [0,90,180,270].forEach(a=>{const[sx,sy]=po(X,Y,SR+9,a);det+=`<circle cx="${n(sx,1)}" cy="${n(sy,1)}" r="4.4" fill="#0f0e12" stroke="#c9c6d0" stroke-opacity=".8" stroke-width="1.1"/>`+C(sx,sy,1.2,'#c9c6d0','fill-opacity=".7"')})});
 // ---- the lines: once faded, once in the amp's colour as loud as the output, and a soft glow round the outline
 d+=`<g id="${id}g">${geo}</g>`;
 let s=`<ellipse cx="${n(cx)}" cy="${n(cy0+ch+8)}" rx="${n(cw*.55)}" ry="20" fill="${c}" fill-opacity="${n(.2*lv,2)}" filter="url(#gw30)"/>`;
 s+=`<path d="${rr(hx,hy,hw,hh,hr)}" fill="#100f13" fill-opacity=".7"/><path d="${rr(cx0,cy0,cw,ch,cr)}" fill="#100f13" fill-opacity=".7"/>`;
 s+=`<path d="${rr(hx,hy,hw,hh,hr)+rr(cx0,cy0,cw,ch,cr)}" fill="none" stroke="${c}" stroke-width="6" stroke-opacity="${n(.3*lv,2)}" filter="url(#gw8)"/>`;
 s+=`<use href="#${id}g" fill="none" stroke="#bdbac6" stroke-width="1.05"/>`+`<use href="#${id}g" fill="none" stroke="${c}" stroke-width="1.15" opacity="${n(.6*lv,2)}"/>`;
 s+=det+`<path d="${rr(px+1,py+1,pw-2,ph-2,13)}" fill="#0d0c10" fill-opacity=".55"/>`;
 // ---- the controls: power light, power and standby, dials, switches, inputs with a cable
 const K=o.knobs,SW=o.sw||[],ky=py+ph*.43,jx=px+pw-34;s+=C(px+32,ky,13,c,`fill-opacity="${n(.45*lv,2)}" filter="url(#gw8)"`)+C(px+32,ky,7.5,lit(c,.25))+`<g fill="none" stroke="#c9c6d0" stroke-width="1.1">${c0(px+32,ky,11,.7)}</g>`;
 s+=ltoggle(px+72,ky,1,'Power')+ltoggle(px+118,ky,1,'Standby');
 const k0=px+158,k1=jx-30-SW.length*40,st=(k1-k0)/K.length;K.forEach(([t,v],i)=>s+=ldial(k0+st*(i+.5),ky,o.kr||16,v,c,t));
 SW.forEach(([t,on],i)=>s+=ltoggle(k1+20+i*40,ky,on,t));
 s+=ljack(jx,py+ph*.3)+ljack(jx,py+ph*.68)+T(jx-18,py+ph*.3+4,'I',10,'#a29fab',{a:'end',w:600})+T(jx-18,py+ph*.68+4,'II',10,'#a29fab',{a:'end',w:600});
 const cy1=py+ph*.68,cab=`M${n(jx)} ${n(cy1)}C${n(jx+6)} ${n(cy1+40)} ${n(jx+40)} ${n(hy+hh+6)} ${n(jx+120)} ${n(hy+hh+12)}S${n(jx+230)} ${n(hy+hh+18)} ${n(jx+260)} ${n(hy+hh+16)}`;
 s+=`<path d="${cab}" fill="none" stroke="#c9c6d0" stroke-opacity=".75" stroke-width="6.5" stroke-linecap="round"/><path d="${cab}" fill="none" stroke="#0f0e12" stroke-width="4.3" stroke-linecap="round"/>`;
 // the name, ours: the mark and the amp's name, small, top right
 s+=g.mark(hx+hw-150,hy+40,'#d9d6df',.8)+T(hx+hw-48,hy+46,(o.name||'').toUpperCase(),17,'#d9d6df',{a:'end',w:500,x:'letter-spacing=".32em"'});
 // ---- microphones drawn in lines on the speakers
 (o.mics||[]).forEach(([i,dx,dy,rot,k,sc,label,sub,side])=>{const X=sp[i][0]+SR*dx,Y=sp[i][1]+SR*dy;s+=`<g transform="translate(${n(X,1)} ${n(Y,1)}) rotate(${rot})"><g opacity=".95">${shape(k,0,0,'#e4e1ea',sc)}</g></g>`;
  if(label){const tx=X+side*58,a=side>0?'start':'end';s+=T(tx,Y-4,label,14,TX,{a,w:600,x:'paint-order="stroke" stroke="#0e0d11" stroke-width="5" stroke-linejoin="round"'})+T(tx,Y+15,sub,12.5,lit(c,.25),{a,w:600,x:'paint-order="stroke" stroke="#0e0d11" stroke-width="5" stroke-linejoin="round"'})}});
 return{d,s,sp,SR}}
/** A small line icon of a head on a 2x12, for the amp button. */
export const icon=(x,y,w,c)=>{const h=w*.78,hh=h*.3,cy=y+hh+4;return`<g fill="none" stroke="${c}" stroke-width="1.6" stroke-linecap="round">${`<path d="${rr(x+w*.08,y+4,w*.84,hh,4)}"/>`+`<path d="M${n(x+w*.38)} ${n(y+4)}q${n(w*.12)} -7 ${n(w*.24)} 0"/>`+`<path d="${rr(x+w*.2,y+4+hh*.52,w*.6,hh*.3,2)}" stroke-opacity=".7"/>`+`<path d="${rr(x,cy,w,h-hh-4,5)}"/>`+[.28,.72].map(u=>`<circle cx="${n(x+w*u)}" cy="${n(cy+(h-hh-4)/2)}" r="${n(w*.17)}"/><circle cx="${n(x+w*u)}" cy="${n(cy+(h-hh-4)/2)}" r="${n(w*.05)}"/>`).join('')}</g>`};
