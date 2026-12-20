// ST Guitar, round 5: the stack seen a little from above (tops showing, knobs standing out of the front);
// the head's lines flow round its controls instead of behind them; the names curve under the knobs and ride the lines.
import * as g from './g.mjs';
import {contours,rr,sdRR,sdC,A,po} from './amp3.mjs';
const {n,C,T,TX,lit,shape}=g;
const p=(d,o)=>`<path d="${d}" stroke-opacity="${n(o,3)}"/>`;
const c0=(x,y,r,o)=>`<circle cx="${n(x,1)}" cy="${n(y,1)}" r="${n(r,1)}" stroke-opacity="${n(o,3)}"/>`;
const seg=(x0,y0,x1,y1,o)=>p(`M${n(x0,1)} ${n(y0,1)}L${n(x1,1)} ${n(y1,1)}`,o);
const hex=(x,y,r)=>{let d='';for(let i=0;i<6;i++){const t=Math.PI/3*i;d+=(i?'L':'M')+n(x+r*Math.cos(t),1)+' '+n(y+r*Math.sin(t),1)}return d+'Z'};
const mixC=(a,b,t)=>{const h=s=>[1,3,5].map(i=>parseInt(s.slice(i,i+2),16)),P=h(a),Q=h(b);return'#'+P.map((v,i)=>Math.round(v+(Q[i]-v)*t).toString(16).padStart(2,'0')).join('')};
let uid=0;

/** Everything the head's front holds: lines (glow with the amp), text and lamp light on top, and the places the flow goes round. */
function front(c,lv){
 const F={g:'',s:'',obs:[]},ink=mixC('#b6b3bf',c,.32*lv);
 // a name engraved round the bottom of a control, letters standing towards its middle
 const under=(x,y,R,t,a=62)=>{const id='tp'+(uid++),s=Math.sin(a*Math.PI/180),k=Math.cos(a*Math.PI/180);
  F.s+=`<path id="${id}" d="M${n(x-R*s,1)} ${n(y+R*k,1)}A${R} ${R} 0 0 0 ${n(x+R*s,1)} ${n(y+R*k,1)}" fill="none"/><text font-size="4.7" font-weight="500" letter-spacing=".1em" fill="${ink}"><textPath href="#${id}" startOffset="50%" text-anchor="middle">${t.toUpperCase()}</textPath></text>`};
 const straight=(x,y,t)=>{F.s+=T(x,y,t.toUpperCase(),4.7,ink,{a:'middle',w:500,x:'letter-spacing=".1em"'})};
 // a knob: the scale on the plate, then the knob standing out of it, its ribbed side showing above its face
 F.knob=(x,y,r,v,label)=>{const z=2.8,fy=y+z;F.obs.push([x,y,r+8.5]);
  for(let i=0;i<=10;i++){const a=A(i/10),[a0,b0]=po(x,y,r+3.6,a),[a1,b1]=po(x,y,r+(i%5?4.9:6),a);F.g+=seg(a0,b0,a1,b1,i%5?.3:.55)}
  F.g+=p(`M${n(x-r,1)} ${n(y,1)}A${r} ${r} 0 0 1 ${n(x+r,1)} ${n(y,1)}`,.55)+seg(x-r,y,x-r,fy,.55)+seg(x+r,y,x+r,fy,.55);
  for(let a=-72;a<=72;a+=12){const[a0,b0]=po(x,y,r,a),[a1,b1]=po(x,fy,r,a);F.g+=seg(a0,b0,a1,b1,.26)}
  F.g+=c0(x,fy,r,.95)+c0(x,fy,r*.74,.42)+c0(x,fy,r*.5,.26)+c0(x,fy,r*.27,.18)+p(`M${n(po(x,fy,r*.87,-70)[0],1)} ${n(po(x,fy,r*.87,-70)[1],1)}A${n(r*.87,1)} ${n(r*.87,1)} 0 0 1 ${n(po(x,fy,r*.87,-15)[0],1)} ${n(po(x,fy,r*.87,-15)[1],1)}`,.6);
  const[px,py]=po(x,fy,r*.93,A(v)),[qx,qy]=po(x,fy,r*.22,A(v));F.g+=seg(qx,qy,px,py,.95);
  under(x,y,r+10.4,label,76)};
 // an input: nut on the plate, the socket standing out
 F.jack=(x,y,label)=>{const fy=y+1.8;F.obs.push([x,y,9]);F.g+=p(hex(x,y,6),.6)+p(`M${n(x-4,1)} ${n(y,1)}A4 4 0 0 1 ${n(x+4,1)} ${n(y,1)}`,.5)+seg(x-4,y,x-4,fy,.5)+seg(x+4,y,x+4,fy,.5)+c0(x,fy,4,.85)+c0(x,fy,2.4,.5)+c0(x,fy,1.2,.3);under(x,y,11.6,label,40)};
 // a toggle: nut, bushing, the bat
 F.mini=(x,y,on,label)=>{const s=on?-1:1,tx=x+(on?1.8:-1.8),ty=y+1.4+s*(on?8.5:6);F.obs.push([x,y,on?11.5:8.5]);
  F.g+=p(hex(x,y,4.4),.6)+c0(x,y+1.4,2.4,.6)+seg(x-1,y+1.4,tx-.6,ty,.85)+seg(x+1,y+1.4,tx+.6,ty,.85)+c0(tx,ty,1.5,.9);under(x,y,16.2,label,64)};
 // a lamp: bezel and a faceted jewel
 F.led=(x,y,on)=>{F.obs.push([x,y,7.5]);F.g+=p(hex(x,y,4.6),.55)+c0(x,y+1,3.2,.85)+c0(x,y+1,1.9,.45);for(let i=0;i<6;i++){const[a0,b0]=po(x,y+1,1.9,i*60+30),[a1,b1]=po(x,y+1,3.2,i*60+30);F.g+=seg(a0,b0,a1,b1,.3)}
  if(on){const id='lg'+(uid++);F.s+=`<radialGradient id="${id}"><stop offset="0" stop-color="${c}" stop-opacity="${n(.45+.35*lv,2)}"/><stop offset=".35" stop-color="${c}" stop-opacity=".25"/><stop offset="1" stop-color="${c}" stop-opacity="0"/></radialGradient><circle cx="${n(x,1)}" cy="${n(y+1,1)}" r="10" fill="url(#${id})"/>`}};
 // a rocker in its bezel, the bezel's floor showing below it
 F.rocker=(x,y,on,label)=>{F.obs.push([x,y,11]);F.g+=p(rr(x-5.5,y-8.5,11,17,2.2),.85)+p(rr(x-3.8,y-6.8,7.6,12.4,1.6),.45)+seg(x-3.8,y+6.8,x+3.8,y+6.8,.3)+seg(x-3.8,y-.4,x+3.8,y-.4,.3);
  const t=on?y-6.8:y-.4;for(let i=1;i<=3;i++)F.g+=seg(x-3,t+i*1.6,x+3,t+i*1.6,.22);F.g+=seg(x,y-5.4,x,y-2.2,on?.85:.4)+c0(x,y+3,1.4,on?.4:.85);straight(x,y+16,label)};
 F.ink=ink;return F}

/** Lines across the front that drift and gather, and part round every control on their way (they never pass behind one). */
function flow(F,x0,y0,w,rowY,N){const top=y0+6,bot=rowY-4.5,mid=(top+bot)/2,lines=[];
 for(let k=0;k<N;k++){const yb=top+(bot-top)*k/(N-1),pts=[];
  for(let i=0;i<=260;i++){const t=i/260,x=x0+5+t*(w-10),damp=Math.min(1,Math.max(0,(rowY-18-yb)/36)),waist=1-.3*Math.exp(-Math.pow((t-.5)/.14,2));
   let y=mid+(yb-mid)*waist+damp*(8*Math.sin(2*Math.PI*1.15*t+.9+.05*k)+3.5*Math.sin(2*Math.PI*2.6*t+2.1-.07*k));
   let S=0;for(const[X,Y,R]of F.obs){const u=(x-X)/(R*.78);S+=R*R*Math.exp(-u*u)}
   const e=Math.min(y-rowY,-.5);y=rowY-Math.sqrt(e*e+S);pts.push([x,y])}
  for(let pass=0;pass<2;pass++){const q=pts.map(v=>v[1]);for(let i=3;i<pts.length-3;i++)pts[i][1]=(q[i-3]+2*q[i-2]+3*q[i-1]+4*q[i]+3*q[i+1]+2*q[i+2]+q[i+3])/16}
  lines.push(pts)}
 return lines}
const dOf=pts=>pts.map(([x,y],i)=>(i?'L':'M')+n(x,1)+' '+n(y,1)).join('');

/** The top of a box seen from a little above: its front edge is the front's top edge, its back edge further up and a touch narrower. */
function topFace(x,y,w,depth,ins,o=.9){const L0=x+1.5,R0=x+w-1.5,L1=x+ins+1,R1=x+w-ins-1,Y1=y-depth;
 let s=p(`M${n(L0,1)} ${n(y+2,1)}L${n(L1,1)} ${n(Y1+5,1)}Q${n(L1+1,1)} ${n(Y1,1)} ${n(L1+8,1)} ${n(Y1,1)}H${n(R1-8,1)}Q${n(R1-1,1)} ${n(Y1,1)} ${n(R1,1)} ${n(Y1+5,1)}L${n(R0,1)} ${n(y+2,1)}`,o);
 for(let k=1;k<=4;k++){const q=k/5,yq=y-depth*q,xl=x+ins*q+5+k*2.2,xr=x+w-ins*q-5-k*2.2;s+=p(`M${n(xl,1)} ${n(yq,1)}Q${n((xl+xr)/2,1)} ${n(yq-1.2,1)} ${n(xr,1)} ${n(yq,1)}`,.3-.04*k)}
 const fill=`M${n(L0,1)} ${n(y+6,1)}L${n(L1,1)} ${n(Y1+5,1)}Q${n(L1+1,1)} ${n(Y1,1)} ${n(L1+8,1)} ${n(Y1,1)}H${n(R1-8,1)}Q${n(R1-1,1)} ${n(Y1,1)} ${n(R1,1)} ${n(Y1+5,1)}L${n(R0,1)} ${n(y+6,1)}Z`;
 return{s,fill}}

/** o: c colour, level 0..1, cx, floor (bottom of the cab), hw (head width; the rest follows), knobs [[name,value]], mics */
export function stack(o){const c=o.c,lv=o.level??.8,cx=o.cx,hw=o.hw,hh=hw/2.95,cw=hw*1.13,ch=cw*.98,tC=30,tH=22;
 const cx0=cx-cw/2,cy0=o.floor-ch,hb=cy0-9,hy=hb-hh,hx=cx-hw/2;
 let gc='',gh='',det='',s='';
 // ================= cab =================
 const ct=topFace(cx0,cy0,cw,tC,tC*.22);gc+=ct.s;
 // metal corners on the top too
 const tcap=(x,sx)=>{gc+=p(`M${n(x,1)} ${n(cy0+1,1)}H${n(x+sx*24,1)}L${n(x+sx*(24+2),1)} ${n(cy0-tC*.32,1)}H${n(x+sx*3.2,1)}Z`,.55)};tcap(cx0+1,1);tcap(cx0+cw-1,-1);
 const b=cw*.062,gx=cx0+b,gyc=cy0+b,gw=cw-2*b,ghh=ch-2*b;
 gc+=p(rr(cx0,cy0,cw,ch,10),.95)+p(rr(cx0+3.5,cy0+3.5,cw-7,ch-7,7.5),.3);
 const hc=(cs,o0=.3,o1=.12)=>{let s2='';cs.forEach(({lv:t,d})=>s2+=p(d,o0-o1*t));return s2};
 gc+=hc(contours([cx0,cy0,cw,ch],(x,y)=>sdRR(x,y,cx0+6,cy0+6,cw-12,ch-12,7),(x,y)=>sdRR(x,y,gx-3,gyc-3,gw+6,ghh+6,6),6,1.4));
 gc+=p(rr(gx,gyc,gw,ghh,5),.85)+p(rr(gx+3,gyc+3,gw-6,ghh-6,3),.3)+seg(gx+5,gyc+ghh-3,gx+gw-5,gyc+ghh-3,.25);
 const corner=(x,y,sx,sy)=>{const k=34;gc+=p(`M${n(x)} ${n(y+sy*k)}V${n(y+sy*9)}Q${n(x)} ${n(y)} ${n(x+sx*9)} ${n(y)}H${n(x+sx*k)}Q${n(x+sx*(k-2))} ${n(y+sy*12)} ${n(x+sx*(k-11))} ${n(y+sy*13)}H${n(x+sx*18)}Q${n(x+sx*13)} ${n(y+sy*13)} ${n(x+sx*13)} ${n(y+sy*18)}V${n(y+sy*(k-11))}Q${n(x+sx*12)} ${n(y+sy*(k-2))} ${n(x)} ${n(y+sy*k)}`,.8)+c0(x+sx*7.5,y+sy*7.5,2,.7)};
 corner(cx0,cy0,1,1);corner(cx0+cw,cy0,-1,1);corner(cx0,cy0+ch,1,-1);corner(cx0+cw,cy0+ch,-1,-1);
 [cx0+cw*.08,cx0+cw*.84].forEach(x=>gc+=p(rr(x,cy0+ch,cw*.08,9,3),.6));
 const ox=cw*.232,oy=ghh*.245,SR=cw*.183,sp=[[cx-ox,cy0+ch/2-oy],[cx+ox,cy0+ch/2-oy],[cx-ox,cy0+ch/2+oy],[cx+ox,cy0+ch/2+oy]];
 gc+=hc(contours([gx,gyc,gw,ghh],(x,y)=>sdRR(x,y,gx+4,gyc+4,gw-8,ghh-8,40),(x,y)=>{let e=0;for(const[X,Y]of sp)e+=Math.exp(-sdC(x,y,X,Y,SR+6)/20);return -20*Math.log(e)},9,2),.3,.12);
 sp.forEach(([X,Y])=>{gc+=c0(X,Y,SR+6,.85)+c0(X,Y,SR,.55)+c0(X,Y,SR-5,.3);for(let i=1;i<=9;i++)gc+=c0(X,Y,(SR-5)*(1-i*.075),.24-.015*i);gc+=c0(X,Y,SR*.26,.45)+c0(X,Y,SR*.21,.2);
  [45,135,225,315].forEach(a=>{const[sx,sy]=po(X,Y,SR+6,a);det+=`<circle cx="${n(sx,1)}" cy="${n(sy,1)}" r="3.4" fill="#0f0e12" stroke="#c9c6d0" stroke-opacity=".8" stroke-width=".9"/>`+C(sx,sy,1,'#c9c6d0','fill-opacity=".7"')})});
 // ================= head =================
 const ht=topFace(hx,hy,hw,tH,tH*.22);gh+=ht.s;
 // the handle lies on the top: two caps and the strap arching up from them
 const hl=hw*.15,hm=hy-tH*.52;gh+=p(rr(cx-hl-10,hm-4,20,8,3),.8)+p(rr(cx+hl-10,hm-4,20,8,3),.8)+p(`M${n(cx-hl+9)} ${n(hm-1)}Q${n(cx)} ${n(hm-19)} ${n(cx+hl-9)} ${n(hm-1)}`,.85)+p(`M${n(cx-hl+9)} ${n(hm+3)}Q${n(cx)} ${n(hm-14)} ${n(cx+hl-9)} ${n(hm+3)}`,.45);
 const fx0=hx+hw*.034,fw=hw*.932,gy0=hy+hh*.094,py1=hy+hh*.92;
 gh+=p(rr(hx,hy,hw,hh,11),.95)+p(rr(hx+3.5,hy+3.5,hw-7,hh-7,8.5),.3);
 gh+=hc(contours([hx,hy,hw,hh],(x,y)=>sdRR(x,y,hx+5,hy+5,hw-10,hh-10,8),(x,y)=>sdRR(x,y,fx0-2,gy0-2,fw+4,py1-gy0+4,5),5,1.2));
 // the front sits a little in: from above you see the floor of the recess
 gh+=p(rr(fx0,gy0,fw,py1-gy0,4),.9)+p(`M${n(fx0+.5,1)} ${n(py1-.5,1)}L${n(fx0+4,1)} ${n(py1-3,1)}H${n(fx0+fw-4,1)}L${n(fx0+fw-.5,1)} ${n(py1-.5,1)}`,.35);
 [hx+hw*.07,hx+hw*.87].forEach(x=>gh+=p(rr(x,hb,hw*.06,5,2),.6));
 // the controls
 const F=front(c,lv),ky=hy+hh*.765,kr=7.4,X=v=>fx0+fw*v/462;
 F.jack(X(18),ky,'Hi');F.jack(X(42),ky,'Lo');
 F.led(X(66),ky-1,1);F.knob(X(88),ky,kr,o.knobs[0][1],o.knobs[0][0]);F.mini(X(116),ky,0,'Bright');F.mini(X(140),ky,1,'Crunch');
 [1,2,3].forEach((k,i)=>F.knob(X(174+i*32),ky,kr,o.knobs[k][1],o.knobs[k][0]));
 [4,5,6].forEach((k,i)=>F.knob(X(282+i*34),ky,kr,o.knobs[k][1],o.knobs[k][0]));
 F.led(X(392),ky-1,1);F.rocker(X(418),ky-1,1,'Standby');F.rocker(X(446),ky-1,1,'Power');
 gh+=F.g;
 // the lines of the front, flowing round the controls; the names of the sections ride one of them
 const L=flow(F,fx0,gy0,fw,ky,12);let lg='',glow='';L.forEach((pts,k)=>{const d=dOf(pts),u=k/(L.length-1);lg+=p(d,.4-.12*Math.abs(u-.45));glow+=d});
 const fadeG='fg'+(uid++),fade='fm'+(uid++);
 s+=`<linearGradient id="${fadeG}" gradientUnits="userSpaceOnUse" x1="${n(fx0)}" x2="${n(fx0+fw)}" y1="0" y2="0"><stop offset="0" stop-color="#000"/><stop offset=".12" stop-color="#fff"/><stop offset=".88" stop-color="#fff"/><stop offset="1" stop-color="#000"/></linearGradient><mask id="${fade}" maskUnits="userSpaceOnUse" x="${n(fx0)}" y="${n(gy0)}" width="${n(fw)}" height="${n(py1-gy0)}"><rect x="${n(fx0)}" y="${n(gy0)}" width="${n(fw)}" height="${n(py1-gy0)}" fill="url(#${fadeG})"/></mask>`;
 gh+=`<g mask="url(#${fade})">${lg}</g>`;
 const ride=L[L.length-4],rid='ride'+(uid++),len=[0];for(let i=1;i<ride.length;i++)len.push(len[i-1]+Math.hypot(ride[i][0]-ride[i-1][0],ride[i][1]-ride[i-1][1]));
 const at=x=>{let i=ride.findIndex(q=>q[0]>=x);if(i<0)i=ride.length-1;return n(len[i],1)};
 let secs=`<path id="${rid}" d="${dOf(ride)}" fill="none"/>`;
 [[X(30),'Input'],[X(114),'Preamp'],[X(206),'Equalization'],[X(316),'Power amp']].forEach(([x,t])=>secs+=`<text font-size="4.6" font-weight="600" letter-spacing=".16em" fill="${F.ink}" dy="-2.4"><textPath href="#${rid}" startOffset="${at(x)}" text-anchor="middle">${t.toUpperCase()}</textPath></text>`);
 // the valves' light behind the front
 const by=(gy0+ky)/2;s+=`<radialGradient id="tube" gradientUnits="userSpaceOnUse" cx="${n(cx)}" cy="${n(by)}" r="${n(fw*.5)}"><stop offset="0" stop-color="${c}" stop-opacity="${n(.95*lv,2)}"/><stop offset=".6" stop-color="${c}" stop-opacity="${n(.35*lv,2)}"/><stop offset="1" stop-color="${c}" stop-opacity="0"/></radialGradient>`;
 // ================= the picture =================
 const idc='sc'+(uid++),idh='sh'+(uid++),lines=(id)=>`<use href="#${id}" fill="none" stroke="#bdbac6" stroke-width="1"/><use href="#${id}" fill="none" stroke="${c}" stroke-width="1.05" opacity="${n(.55*lv,2)}"/>`;
 let out=`<defs><g id="${idc}">${gc}</g><g id="${idh}">${gh}</g></defs>`+s;
 out+=`<ellipse cx="${n(cx)}" cy="${n(o.floor+8)}" rx="${n(cw*.6)}" ry="18" fill="${c}" fill-opacity="${n(.22*lv,2)}" filter="url(#gw30)"/>`;
 // cab, then the head standing on it (its fill hides what of the cab top lies behind it)
 out+=`<path d="${ct.fill+rr(cx0,cy0,cw,ch,10)}" fill="#100f13"/><path d="${ct.fill+rr(cx0,cy0,cw,ch,10)}" fill="none" stroke="${c}" stroke-width="5" stroke-opacity="${n(.26*lv,2)}" filter="url(#gw8)"/>`+lines(idc)+det;
 out+=`<path d="${ht.fill+rr(hx,hy,hw,hh,11)}" fill="#100f13"/><path d="${ht.fill+rr(hx,hy,hw,hh,11)}" fill="none" stroke="${c}" stroke-width="5" stroke-opacity="${n(.26*lv,2)}" filter="url(#gw8)"/>`;
 out+=`<rect x="${n(fx0+40)}" y="${n(by-16)}" width="${n(fw-80)}" height="32" rx="16" fill="${c}" fill-opacity="${n(.13*lv,2)}" filter="url(#gw30)"/>`+lines(idh);
 out+=`<path d="${glow}" fill="none" stroke="url(#tube)" stroke-width="1" mask="url(#${fade})"/>`+F.s;
 // the cable from the high input, over the cab's top and down beside it to the floor
 const jx=X(18),cab=`M${n(jx)} ${n(ky+2)}C${n(jx-2)} ${n(ky+24)} ${n(hx-8)} ${n(hb-2)} ${n(cx0-10)} ${n(cy0+30)}S${n(cx0-16)} ${n(cy0+ch*.4)} ${n(cx0-18)} ${n(cy0+ch*.75)}S${n(cx0-40)} ${n(o.floor+5)} ${n(cx0-150)} ${n(o.floor+6)}`;
 out+=`<path d="${cab}" fill="none" stroke="#c9c6d0" stroke-opacity=".7" stroke-width="5" stroke-linecap="round"/><path d="${cab}" fill="none" stroke="#0f0e12" stroke-width="3.2" stroke-linecap="round"/>`;
 // microphones in lines, names beside the cab
 (o.mics||[]).forEach(([i,dx,dy,rot,k,sc,label,sub,side],mi)=>{out+=(o.micOff||[]).includes(mi)?'<g opacity=".3">':'<g>';const X2=sp[i][0]+SR*dx,Y=sp[i][1]+SR*dy;out+=`<g transform="translate(${n(X2,1)} ${n(Y,1)}) rotate(${rot})">${shape(k,0,0,'#e4e1ea',sc)}</g>`;
  if(o.tags){const bx=X2+side*30,by2=Y-36;out+=`<circle cx="${n(bx,1)}" cy="${n(by2,1)}" r="11" fill="none" stroke="${c}" stroke-width="4" stroke-opacity=".5" filter="url(#gw3)"/><rect x="${n(bx-11,1)}" y="${n(by2-11,1)}" width="22" height="22" rx="11" fill="#141317" fill-opacity=".9" stroke="${c}" stroke-opacity=".75" stroke-width="1.3"/>`+T(bx,by2+4.6,label,12.5,TX,{a:'middle',w:700})+'</g>';return}
  const tx=side<0?cx0-44:cx0+cw+30,a=side>0?'start':'end';out+=T(tx,sp[i][1]-4,label,14,TX,{a,w:600})+T(tx,sp[i][1]+15,sub,12.5,lit(c,.25),{a,w:600})+'</g>'});
 return out}
export {icon} from './amp4.mjs';
