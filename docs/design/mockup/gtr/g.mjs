// ST Guitar mockups: amps, cabinets, speakers, mics and the glow, in the family's graphite style (1600 x 1018)
import * as b from '../ag/base.mjs';
import {MC,shape} from '../ag/d.mjs';
import {rg} from '../lib.mjs';
export * from '../ag/base.mjs';
export {MC,shape};
const {n,clamp,lerp,smooth,pol,arc,P,Arc,C,R,L,T,lg,hx,TX,DM,FT,LB,WH,WW,PU,pl,lit,dk,face,val,sw,run,gauss,smooths,gs,tri,mark,ic,gear,rng}=b;
const ER=(()=>{let s=11;const r=()=>(s=(s*16807)%2147483647)/2147483647;return Array.from({length:64},()=>r())})();
/** An electric guitar through a cab: a broad hump from 100 Hz to 4 kHz, rolled off above 5 kHz, with small ripples. */
export const esp=(u,k=0)=>{const i=u*63,a=ER[(Math.floor(i)+k*7)%64],b=ER[(Math.floor(i)+1+k*7)%64],t=i-Math.floor(i),rp=a+(b-a)*(t*t*(3-2*t));return Math.max(0,Math.min(1,(b0(u)*(.84+.2*rp))))};
const b0=u=>{const s=x=>x<=0?0:x>=1?1:x*x*(3-2*x);return s((u-.16)/.2)*(1-.85*s((u-.66)/.16))*(.72+.28*Math.exp(-Math.pow((u-.42)/.12,2)))+.04};
export const RS='#f2809c',AM='#f0a04a',CY='#62a6f5';
let uid=0;const id=p=>p+(uid++);
// ---- the header (text only) and the footer
export const head=(preset,name='Guitar')=>`<g transform="scale(${1600/1300})">`+R(0,0,1300,54,0,'url(#hd)')+`<path d="M0 0H176C156 2 158 37 132 37H14Q0 37 0 24Z" fill="url(#tab)" stroke="#fff" stroke-opacity=".07"/>`+mark(23,19,WH,1)+T(41,24,`ST <tspan fill="${DM}" font-weight="500">${name}</tspan>`,14.5,TX,{w:700})+ic('undo',312,28,DM)+ic('redo',355,28,'#626069')+T(412,32.5,`A<tspan fill="#7c7a84">/B</tspan>`,14,TX,{w:600})+T(463,32.5,'Copy',14,'#cfcdd5')+ic('left',548,28,TX,.85)+T(737,32.5,preset,15,TX,{a:'middle',w:600})+ic('right',926,28,TX,.85)+T(963,32.5,'Save',14,'#cfcdd5')+[0,6,12].map((d,i)=>R(1216,20+d,i===2?10:16,4,1.5,'none',`stroke="${DM}" stroke-width="1.4"`)).join('')+gear(1267,28,DM)+'</g>';
export const foot=(lat='2x oversampling, 1.3 ms latency')=>R(0,972,1600,46,0,'#161518')+L(0,972.5,1600,972.5,'#fff',1,'stroke-opacity=".07"')+T(53,1001,'Bypass',16,'#b4b2bb',{w:600})+T(150,1001,'Tuner',16,'#b4b2bb',{w:600})+T(800,1000,lat,14.5,FT,{a:'middle',w:500})+T(1567,1000,'120.0 BPM',14.5,FT,{a:'end'});
// ---- small parts
export const div=(x,y0=86,y1=186)=>L(x,y0,x,y1,'url(#dv)',1.2);
export const lab=(x,y,t,c=DM,a='start',s=14)=>T(x,y,t,s,c,{a,w:600});
export const vt=(x,y,v,u,a='middle',s=15)=>T(x,y,`${v}${u?` <tspan fill="${FT}" font-weight="500">${u}</tspan>`:''}`,s,TX,{a,w:600});
/** A dial of the family: dark face, value arc. o.ring: second value as an outer ring (0..1), o.rc its colour. */
export const dial=(x,y,r,f,c,o={})=>{let s='';if(o.glow)s+=C(x,y,r+10,c,`fill-opacity="${n(.16*o.glow,2)}" filter="url(#gw8)"`);
 if(o.ring!==undefined){const rr=r+9,rc=o.rc||PU;s+=Arc(x,y,rr,-140,140,'#000',4.6,'stroke-opacity=".55"')+Arc(x,y,rr,-140,b.A(o.ring),rc,3.4)+C(...pol(x,y,rr,b.A(o.ring)),3.6,lit(rc,.25))}
 s+=face(x,y,r)+val(x,y,r,f,o.bi,c,r>36?4.4:r>20?3.2:2.6);if(o.dot!==false&&r<24)s+=L(...pol(x,y,r*.3,b.A(f)),...pol(x,y,r*.72,b.A(f)),'#d9d7df',r<16?1.6:2,'stroke-linecap="round"');return s};
export const knobL=(x,y,r,label,f,c,o={})=>dial(x,y,r,f,c,o)+(label?T(x,y+r+(o.ring!==undefined?24:17),label,o.ls||12,o.lc||DM,{a:'middle',w:600}):'')+(o.v?T(x,y+(r>30?7:5),o.v,r>30?18:13,TX,{a:'middle',w:600}):'');
export const toggle=(x,y,on,c,label)=>R(x-6,y-11,12,22,6,'#0a090c','fill-opacity=".7" stroke="#fff" stroke-opacity=".14"')+C(x,on?y-5:y+5,4.2,on?lit(c,.3):'#77757f')+(label?T(x,y+26,label,11.5,DM,{a:'middle',w:600}):'');
export const jack=(x,y)=>C(x,y,7.5,'#0b0a0d','stroke="#4a4851" stroke-width="2"')+C(x,y,3,'#000');
export const lamp=(x,y,c,k=1)=>C(x,y,13,c,`fill-opacity="${n(.35*k,2)}" filter="url(#gw8)"`)+C(x,y,4.6,lit(c,.4))+C(x,y,7.5,'none',`stroke="${c}" stroke-opacity=".5"`);
export const linkIc=(x,y,c,on=1)=>`<g transform="translate(${x} ${y})" fill="none" stroke="${c}" stroke-width="1.8" stroke-linecap="round" ${on?'':'stroke-opacity=".5"'}><path d="M-2 4l-2.5 2.500a3.500 3.500 0 0 1-5-5L-7 -1"/><path d="M2-4l2.500-2.500a3.500 3.500 0 0 1 5 5L7 1"/><path d="M-3.500 3.500l7-7"/></g>`;
export const segm=(x,y,w,items,on,c,h=34,fs=14)=>{const k=w/items.length;return R(x,y,w,h,h/2,'#0a090c','fill-opacity=".6"')+R(x+.5,y+.5,w-1,h-1,h/2,'none','stroke="#fff" stroke-opacity=".1"')+R(x+on*k+3,y+3,k-6,h-6,(h-6)/2,dk(c,.72),`stroke="${c}" stroke-opacity=".6"`)+items.map((t,i)=>T(x+k*(i+.5),y+h/2+5,t,fs,i===on?TX:DM,{a:'middle',w:600})).join('')};
// ---- glow: threads lit like a spectrum (as the EQ's), rings that ripple out of a shape
/** A horizontal gradient whose brightness follows the spectrum of what is played. */
export const specGrad=(k,c,q,x0,x1,o={})=>{const g=id('sg'),st=[];for(let i=0;i<=28;i++){const u=i/28,v=esp(.08+u*.86)*(o.f?o.f(u):1),e=smooths(u/.08)*smooths((1-u)/.08);st.push(`<stop offset="${n(u,3)}" stop-color="${hx(c,q,clamp(u*1.2-.1,0,1))}" stop-opacity="${n(clamp((.04+.85*v)*k*e,0,1),3)}"/>`)}return{g,d:`<linearGradient id="${g}" x1="${x0}" y1="0" x2="${x1}" y2="0" gradientUnits="userSpaceOnUse">${st.join('')}</linearGradient>`}};
/** Rounded outlines around a box, fading outwards. */
export const ripples=(x,y,w,h,r,c,k=1,N=5,gap=10)=>{let s='';for(let i=1;i<=N;i++){const d=i*gap;s+=R(x-d,y-d,w+2*d,h+2*d,r+d,'none',`stroke="${c}" stroke-width="${i===1?1.4:1}" stroke-opacity="${n(k*.5*Math.pow(.66,i),3)}"`)}return s};
export const cripples=(x,y,r,c,k=1,N=6,gap=9)=>{let s='';for(let i=1;i<=N;i++)s+=C(x,y,r+i*gap,'none',`stroke="${c}" stroke-width="${i===1?1.5:1}" stroke-opacity="${n(k*.55*Math.pow(.7,i),3)}"`);return s};
// ---- an amp head (or the front of a combo). o: panel 'bottom' | 'top', ph (0..1), tint, knobs [[label, 0..1]], sw [[label,on]],
//      eq [5 values] (graphic EQ), grille 'h' | 'v' | 'dots', glow 0..1, c, q (glow colours), name, sel, dim
export function amp(x,y,w,h,o={}){const c=o.c||WW,q=o.q||PU,gl=o.glow??.8,r=o.r??16,ph=o.ph??.36,pt=o.panel==='top',pad=o.pad??12;
 const gid=id('g'),bh=h,body=id('bd');let d=lg(body,[[0,'#2a282e'],[.08,'#1d1c21'],[1,'#131216']]);
 let s='';if(o.rip)s+=ripples(x,y,w,h,r,q,gl*o.rip,o.ripN||5,o.ripGap||11);
 s+=R(x,y+10,w,h,r,'#000','fill-opacity=".55" filter="url(#gw14)"')+R(x,y,w,h,r,`url(#${body})`)+R(x+.5,y+.5,w-1,h-1,r,'none','stroke="url(#ge)" stroke-width="1.2"');
 const Ph=Math.round((h-2*pad)*ph),gy=pt?y+pad+Ph+8:y+pad,gh=h-2*pad-Ph-8,gx=x+pad,gw=w-2*pad,py=pt?y+pad:y+h-pad-Ph;
 // grille: dark cloth, light from inside that follows the spectrum, fine threads over it
 const S=specGrad(gl,c,q,gx,gx+gw,{f:o.sf});d+=S.d+`<clipPath id="${gid}"><rect x="${gx}" y="${gy}" width="${gw}" height="${gh}" rx="${r-6}"/></clipPath>`+rg(gid+'r',[[0,q,.55*gl],[.55,q,.16*gl],[1,q,0]]);
 s+=R(gx,gy,gw,gh,r-6,'#09080b')+`<g clip-path="url(#${gid})">`;
 const base=gy+gh+gh*.1,top=gy+gh*.12,sp=run(gx,gw,u=>lerp(base,top,esp(.08+u*.86)*(o.sf?o.sf(u):1)),90);
 s+=`<ellipse cx="${n(gx+gw*.5)}" cy="${n(gy+gh*.95)}" rx="${n(gw*.62)}" ry="${n(gh*.95)}" fill="url(#${gid}r)" opacity=".6"/>`+`<path d="${smooth(sp)}L${gx+gw} ${base}H${gx}Z" fill="${q}" fill-opacity="${n(.16*gl,2)}" filter="url(#gw14)"/>`;
 const thr=()=>{let t='';for(let i=0;i<6;i++)t+=P(smooth(sp.map(([a,b2])=>[a,b2+i*Math.max(4,gh*.035)])),`stroke="${i?q:lit(q,.35)}" stroke-width="${i?1:1.6}" stroke-opacity="${n((i?.45*Math.pow(.7,i):.85)*gl,3)}"`);return t};
 const gap=o.grille==='v'?7:6;if(o.grille==='dots'){d+=`<pattern id="${gid}pt" width="7" height="7" patternUnits="userSpaceOnUse" x="${gx}" y="${gy}"><circle cx="2" cy="2" r="1.45" fill="#fff"/><circle cx="5.5" cy="5.5" r="1.45" fill="#fff"/></pattern><mask id="${gid}m" maskUnits="userSpaceOnUse" x="${gx}" y="${gy}" width="${gw}" height="${gh}"><rect x="${gx}" y="${gy}" width="${gw}" height="${gh}" fill="url(#${gid}pt)"/></mask>`;s+=`<g mask="url(#${gid}m)">${R(gx,gy,gw,gh,0,'#fff','fill-opacity=".05"')+R(gx,gy,gw,gh,0,`url(#${S.g})`,'opacity=".6"')}</g>`}
 else if(o.grille==='v'){for(let xx=gx+3;xx<gx+gw;xx+=gap)s+=L(xx,gy,xx,gy+gh,'#fff',1,'stroke-opacity=".045"');s+=`<g>${Array.from({length:Math.floor(gh/6)},(_,i)=>L(gx,gy+3+i*6,gx+gw,gy+3+i*6,`url(#${S.g})`,1.1)).join('')}</g>`}
 else for(let yy=gy+3;yy<gy+gh;yy+=gap)s+=L(gx,yy,gx+gw,yy,`url(#${S.g})`,1.3)+L(gx,yy+2.4,gx+gw,yy+2.4,'#fff',.6,'stroke-opacity=".03"');
 s+=(o.threads===false?'':thr())+`</g>`+R(gx+.5,gy+.5,gw-1,gh-1,r-6.5,'none','stroke="#000" stroke-opacity=".6" stroke-width="1.5"')+R(gx+1.5,gy+1.5,gw-3,gh-3,r-7.5,'none','stroke="#fff" stroke-opacity=".05"');
 if(o.name)s+=mark(gx+gw-o.name.length*8.6-44,gy+28,WH,.85)+T(gx+gw-22,gy+33,o.name,15.5,'#e9e6ef',{a:'end',w:600,x:'letter-spacing=".02em"'});
 // panel
 const pc=o.tint?hx('#1d1c21',o.tint,.16):'#1a191e';d+=lg(gid+'p',[[0,hx(pc,'#ffffff',.06)],[1,hx(pc,'#000000',.25)]]);
 s+=R(gx,py,gw,Ph,r-6,`url(#${gid}p)`)+R(gx+.5,py+.5,gw-1,Ph-1,r-6.5,'none',`stroke="${o.tint||'#fff'}" stroke-opacity="${o.tint?.28:.08}"`)+L(gx+18,py+1,gx+gw-18,py+1,'url(#hl)',1);
 const K=o.knobs||[],SW=o.sw||[],kr=o.kr||clamp(Ph*.2,9,26),cy=py+Ph*(o.ky??.42),left=gx+(o.jack===false?28:70),right=gx+gw-(o.lamp===false?28:70)-SW.length*(kr>16?46:36)-(o.eq?o.eqW||190:0);
 if(o.jack!==false)s+=jack(gx+34,cy-6)+(gw>500?T(gx+34,cy+kr+17,'Input',11,FT,{a:'middle',w:600}):'');
 const step=K.length>1?(right-left)/(K.length):0;K.forEach(([t,f],i)=>{const X=left+step*(i+.5);s+=knobL(X,cy,kr,o.labels===false?'':t,f,o.kc||c,{ls:kr>16?12.5:11,lc:o.tint?'#c9c4bb':DM,glow:o.kglow?gl:0,dot:o.dot,ring:o.rings?o.rings[i]:undefined,rc:q})});
 let sx=right+(SW.length?24:0);SW.forEach(([t,on])=>{s+=toggle(sx,cy-4,on,q,o.labels===false?'':t);sx+=kr>16?46:36});
 if(o.eq){const ex=right+(SW.length?SW.length*(kr>16?46:36)+16:12),ew=(o.eqW||190)-24,eh=Ph*.62,ey=py+Ph*.17;s+=R(ex,ey,ew,eh,8,'#0a090c','fill-opacity=".55" stroke="#fff" stroke-opacity=".07"');const fq=['80','240','750','2.2k','6.6k'];o.eq.forEach((v,i)=>{const X=ex+ew*(i+.5)/5,Y0=ey+10,Y1=ey+eh-20,Y=lerp(Y1,Y0,v);s+=L(X,Y0,X,Y1,'#000',3.4,'stroke-linecap="round" stroke-opacity=".6"')+L(X,(Y0+Y1)/2,X,Y,q,2.4,'stroke-linecap="round"')+R(X-7,Y-4,14,8,3,'#2a282f',`stroke="${lit(q,.2)}" stroke-width="1.2"`)+T(X,ey+eh-5,fq[i],9.5,FT,{a:'middle',w:600})});s+=P(smooth(o.eq.map((v,i)=>[ex+ew*(i+.5)/5,lerp(ey+eh-20,ey+10,v)])),`stroke="${q}" stroke-opacity=".35" stroke-width="1.2"`)}
 if(o.lamp!==false)s+=lamp(gx+gw-34,cy-6,q,gl)+(gw>500?T(gx+gw-34,cy+kr+17,'On',11,FT,{a:'middle',w:600}):'');
 if(o.sel)s+=R(x-4,y-4,w+8,h+8,r+4,'none',`stroke="${q}" stroke-opacity=".55" stroke-width="1.4"`);
 if(o.dim)s=`<g opacity="${o.dim}">${s}</g>`;
 return{d,s}}
// ---- a speaker seen from the front: rim, surround, cone with rings, dust cap; it shines with what it plays
export function speaker(cx,cy,r,k=.8,q=PU,o={}){const g=id('sp');let d=rg(g+'c',[[0,'#2b2930'],[.55,'#141317'],[1,'#0b0a0d']])+rg(g+'d',[[0,'#55525c'],[.6,'#2a282f'],[1,'#17161a']],'cx=".4" cy=".35"')+rg(g+'l',[[0,q,.5*k],[.6,q,.12*k],[1,q,0]]);
 let s=(o.rip!==false?cripples(cx,cy,r,q,k*(o.rip||1),o.ripN||5,o.ripGap||r*.09):'')+C(cx,cy,r,'#0e0d10','stroke="#2e2c33" stroke-width="2"')+C(cx,cy,r*.92,`url(#${g}c)`)+C(cx,cy,r*.92,'none','stroke="#000" stroke-opacity=".7" stroke-width="3"')+C(cx,cy,r*.85,'none','stroke="#fff" stroke-opacity=".07" stroke-width="1.2"');
 s+=C(cx,cy,r*.84,`url(#${g}l)`)+C(cx,cy,r*.885,'none',`stroke="${q}" stroke-opacity="${n(.5*k,2)}" stroke-width="${n(r*.05,1)}" filter="url(#gw8)"`);for(let i=1;i<=7;i++){const rr=r*(.84-i*.075);s+=C(cx,cy,rr,'none',`stroke="${i%2?lit(q,.2):'#fff'}" stroke-opacity="${n((i%2?.42*k:.06)*(1-i*.07),3)}" stroke-width="${i%2?1.2:1}"`)}
 s+=C(cx,cy,r*.27,`url(#${g}d)`)+C(cx,cy,r*.27,'none','stroke="#000" stroke-opacity=".5" stroke-width="1.5"')+C(cx-r*.07,cy-r*.08,r*.08,'#fff','fill-opacity=".06"');
 return{d,s}}
// ---- a cabinet: n speakers (1, 2 or 4) behind an open front, or with cloth (o.cloth)
export function cab(x,y,w,h,o={}){const q=o.q||PU,k=o.glow??.7,N=o.n||4,r=o.r??16,pad=o.pad??16;let d='',s='';const body=id('cb');d+=lg(body,[[0,'#262429'],[.1,'#1b1a1f'],[1,'#111014']]);
 if(o.rip)s+=ripples(x,y,w,h,r,q,k*o.rip,4,12);
 s+=R(x,y+12,w,h,r,'#000','fill-opacity=".5" filter="url(#gw14)"')+R(x,y,w,h,r,`url(#${body})`)+R(x+.5,y+.5,w-1,h-1,r,'none','stroke="url(#ge)" stroke-width="1.2"')+R(x+pad,y+pad,w-2*pad,h-2*pad,r-6,'#09080b')+R(x+pad+.5,y+pad+.5,w-2*pad-1,h-2*pad-1,r-6.5,'none','stroke="#fff" stroke-opacity=".05"');
 const cols=N===1?1:2,rows=N===4?2:1,cw=(w-2*pad)/cols,chh=(h-2*pad)/rows,sr=Math.min(cw,chh)*.42;
 const pos=[];for(let j=0;j<rows;j++)for(let i=0;i<cols;i++)pos.push([x+pad+cw*(i+.5),y+pad+chh*(j+.5)]);
 pos.forEach(([X,Y],i)=>{const sp=speaker(X,Y,sr,k*(o.kk?o.kk[i]:1),q,{rip:o.cloth?false:.55,ripN:3,ripGap:sr*.07});d+=sp.d;s+=sp.s});
 if(o.cloth){const S=specGrad(k*.9,o.c||WW,q,x+pad,x+w-pad);d+=S.d;s+=R(x+pad,y+pad,w-2*pad,h-2*pad,r-6,'#09080b','fill-opacity=".82"');for(let yy=y+pad+3;yy<y+h-pad;yy+=6)s+=L(x+pad,yy,x+w-pad,yy,`url(#${S.g})`,1.2)}
 if(o.name)s+=T(x+w-pad-14,y+pad+26,o.name,13,'#d9d6df',{a:'end',w:600});
 return{d,s,pos,sr}}
/** A microphone on a speaker: round handle with its drawing, a label beside it. */
export const micOn=(x,y,k,c,sel,label,sub,side=1,q=PU)=>{const col=sel?q:'#e6e3ec';let s=(sel?cripples(x,y,22,q,.9,3,7)+C(x,y,32,q,'fill-opacity=".18" filter="url(#gw8)"'):'')+C(x,y,22,'#151418',`fill-opacity=".92" stroke="${col}" stroke-width="${sel?2:1.4}"`)+shape(k,x,y+1,sel?lit(q,.35):'#ece9f2',.36);
 if(label){const tx=side>0?x+34:x-34,a=side>0?'start':'end';s+=T(tx,y-3,label,15,TX,{a,w:600,x:'paint-order="stroke" stroke="#0d0c10" stroke-width="5" stroke-linejoin="round"'})+T(tx,y+16,sub,13.5,sel?lit(q,.3):DM,{a,w:600,x:'paint-order="stroke" stroke="#0d0c10" stroke-width="5" stroke-linejoin="round"'})}return s};
/** The amps (names are ours; sounds in the spirit of classic circuits). */
export const AMPS={
 clean:{t:'Clean',L:{name:'Sparkle',kind:'combo',knobs:[['Volume',.42],['Treble',.62],['Middle',.45],['Bass',.5],['Reverb',.35],['Speed',.4],['Depth',.3]],sw:[['Bright',1]],grille:'h',cab:'2x12 Open'},
                  R:{name:'Chime',kind:'combo',top:1,knobs:[['Volume',.5],['Treble',.68],['Bass',.42],['Cut',.3],['Reverb',.3],['Tremolo',.0]],sw:[['Boost',1]],grille:'v',cab:'2x12 Alnico'}},
 crunch:{t:'Crunch',L:{name:'Seventies',kind:'head',tint:'#e6dccd',knobs:[['Presence',.5],['Bass',.42],['Middle',.62],['Treble',.66],['Master',.55],['Gain',.7]],sw:[],grille:'h',cab:'4x12 Vintage'},
                    R:{name:'Eighties',kind:'head',tint:'#e6dccd',knobs:[['Presence',.6],['Bass',.48],['Middle',.58],['Treble',.62],['Master',.5],['Gain',.82]],sw:[['Boost',1]],grille:'v',cab:'4x12 Classic'}},
 rhythm:{t:'Rhythm',L:{name:'Tight',kind:'head',knobs:[['Gain',.72],['Low',.55],['Mid',.38],['High',.64],['Presence',.58],['Resonance',.5],['Master',.45]],sw:[['Bright',0],['Crunch',1]],grille:'dots',cab:'4x12 Modern'},
                    R:{name:'Thick',kind:'head',knobs:[['Gain',.64],['Bass',.52],['Middle',.5],['Treble',.6],['Presence',.55],['Master',.5]],sw:[['Fat',1],['Tight',1],['Saturate',0]],grille:'h',cab:'4x12 Heavy'}},
 lead:{t:'Lead',L:{name:'Lead',kind:'head',knobs:[['Gain',.66],['Treble',.6],['Middle',.42],['Bass',.5],['Presence',.55],['Master',.48]],sw:[],eq:[.72,.58,.36,.6,.7],grille:'h',cab:'4x12 Lead'},
                 R:{name:'Lead',kind:'head',knobs:[['Gain',.6],['Treble',.62],['Middle',.45],['Bass',.48],['Presence',.5],['Master',.5]],sw:[],eq:[.68,.55,.38,.62,.66],grille:'h',cab:'2x12 Lead'}}};
/** One amp of a pair, drawn whole. */
export const rig=(a,x,y,w,h,o={})=>amp(x,y,w,h,{name:a.name,knobs:a.knobs,sw:a.sw,eq:a.eq,grille:a.grille,tint:a.tint,panel:a.top?'top':'bottom',ph:a.kind==='combo'?(a.top?.24:.27):.42,...o});
/** Small pictures of the four amps (a pair each), for selectors. */
export function mini(kind,x,y,w,c=WW,q=PU,k=.7){const h=w*.62;let d='',s='';const one=(X,Y,W,H,top,head)=>{const a=amp(X,Y,W,H,{panel:top?'top':'bottom',ph:head?.42:.26,knobs:[],sw:[],jack:false,lamp:false,glow:k,c,q,r:5,pad:4,name:''});d+=a.d;s+=a.s};
 if(kind==='clean'){one(x,y+h*.2,w*.47,h*.8,0,0);one(x+w*.53,y+h*.2,w*.47,h*.8,1,0)}else{const hh=h*.32;for(const i of[0,1]){const X=x+i*w*.53,W=w*.47;one(X,y,W,hh,0,1);const cb=cab(X,y+hh+3,W,h-hh-3,{n:4,r:5,pad:4,glow:k*.7,q});d+=cb.d;s+=cb.s}}return{d,s}}
// ---- defs every board needs
export const gdefs=()=>b.defs()+b.dvd+`<filter id="gw8" x="-80%" y="-80%" width="260%" height="260%"><feGaussianBlur stdDeviation="8"/></filter><filter id="gw14" x="-50%" y="-50%" width="200%" height="200%"><feGaussianBlur stdDeviation="14"/></filter><filter id="gw30" x="-60%" y="-60%" width="220%" height="220%"><feGaussianBlur stdDeviation="30"/></filter>`+lg('hl',[[0,'#fff',0],[.5,'#fff',.14],[1,'#fff',0]],'0 0 1 0')+b.shadow('kn1',1,2,.6);
