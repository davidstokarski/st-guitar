// ST AG mockups: modules, pictures, icons and controls shared by the ten layouts (1600 x 1018, like ST Vox)
import * as p from './parts.mjs';
const {n,clamp,lerp,smooth,pol,arc,P,Arc,C,R,L,T,lg,shadow,ic,rng,resp,hx,TX,DM,FT,LB,WH,WW,PU,pl,back,halo,tri,lit,dk,mk,A,face,val,ticks,field,sw,seg,pill,meter,run,gauss,smooths,glassbar,box}=p;
export * from './parts.mjs';
export const AM='#f0a04a',BL='#62a6f5',VI='#a873f2';
export const ST={clean:BL,tone:AM,space:VI};
export const M=[
 {k:'noise',t:'De-Noise',g:'clean',l:'Amount',v:'60',u:'%',f:.6,on:1},
 {k:'squeak',t:'Squeak',g:'clean',l:'Amount',v:'45',u:'%',f:.45,on:1},
 {k:'body',t:'Body',g:'tone',l:'Amount',v:'55',u:'%',f:.55,on:1},
 {k:'eq',t:'EQ',g:'tone',l:'Scale',v:'100',u:'%',f:.5,on:1},
 {k:'comp',t:'Compress',g:'tone',l:'Amount',v:'40',u:'%',f:.4,on:1},
 {k:'sat',t:'Saturate',g:'tone',l:'Drive',v:'18',u:'%',f:.18,on:1},
 {k:'widen',t:'Widen',g:'space',l:'Width',v:'35',u:'%',f:.35,on:1},
 {k:'chorus',t:'Chorus',g:'space',l:'Mix',v:'20',u:'%',f:.2,on:0},
 {k:'delay',t:'Delay',g:'space',l:'Mix',v:'12',u:'%',f:.12,on:1},
 {k:'reverb',t:'Reverb',g:'space',l:'Mix',v:'28',u:'%',f:.28,on:1}];
export const by=Object.fromEntries(M.map(m=>[m.k,m]));
// ---- a guitar body as a closed curve: x from the end block (0) to the neck joint (1), w = half width
const W0=[[-.14,.70],[0,.745],[.14,.785],[.28,.775],[.42,.675],[.56,.565],[.70,.55],[.84,.59],[.98,.585],[1.12,.56]];
const wid=u=>{const z=clamp((u+.14)/.14,1,7.999),i=Math.floor(z),t=z-i,g=j=>W0[clamp(j,0,9)][1],a=g(i-1),b=g(i),c=g(i+1),d=g(i+2);const v=.5*(2*b+(c-a)*t+(2*a-5*b+4*c-d)*t*t+(3*b-a-3*c+d)*t*t*t);const e=(x,k,q)=>x>=k?1:Math.pow(1-Math.pow(1-x/k,q),1/q);return v*e(u,.30,2.2)*e(1-u,.2,2.3)};
export const bodyPts=(cx,cy,len,k=1,N=64)=>{const o=.47,up=[],dn=[];for(let i=0;i<=N;i++){const u=.5-.5*Math.cos(Math.PI*i/N),x=cx+((u-.5)*k+(1-k)*(o-.5)*.2)*len,w=wid(u)*len*.5*k;up.push([x,cy-w]);dn.push([x,cy+w])}return[...up,...dn.reverse().slice(1)]};
export const bodyD=(cx,cy,len,k=1,N=40)=>smooth(bodyPts(cx,cy,len,k,N))+'Z';
// ---- icons in a 24 box around 0,0
const IC={
 noise:'M-11 0l2-4 2 7 2-8 2 8 2-5 1 2H11',squeak:'M-11-6H11M-11 0H11M-11 6H11',eq:'M-11 5c5 0 5-10 10-10s4 9 8 9 2-2 4-2',
 comp:'M-10-9.5H10M-10 9.5H10M0-7v4.500M-3-5l3 3 3-3M0 7V2.500M-3 5l3-3 3 3',sat:'M-11 1C-10-7-9-7.500-7-7.500h3.500c3 0 3.500 15 6.500 15h4c2 0 3-2 4-8',
 widen:'M-5-5.500l-6 5.500 6 5.500M5-5.500l6 5.500-6 5.500M0-9V9',chorus:'M-11 4c4 0 4-10 8-10s5 12 9 12 3-4 5-6',delay:'M-10-9V9M-4-6V6M2-4V4M8-2V2',
 reverb:'M-10 8V1.500a10 10 0 0 1 20 0V8M-5 8V2.500a5 5 0 0 1 10 0V8M0 8V5',
 jack:'M-12 0h4M1-3.500h6l0 0M1 3.500h6M7-3.500c2 0 5 1.500 5 3.500s-3 3.500-5 3.500zM3.500-3.500v7',mic:'M-7-1a7 7 0 0 0 14 0M0 6v5M-4 11h8',out:'M-8-5v10M-4-8V8M0-4v8M4-9V9M8-5v10',guitar:''};
export const mi=(k,x,y,c,s=1,w=1.8)=>{let e='';const W=n(w/s,2),S=`stroke="${c}" stroke-width="${W}" stroke-linecap="round" stroke-linejoin="round"`;
 if(k==='body')e=P(bodyD(0,0,24,1,14),S)+C(3.6,0,2.4,'none',S);else e=P(IC[k],S);
 if(k==='chorus')e+=P('M-11-3c4 0 5 9 9 9s4-12 8-12 3 3 5 5',S+' stroke-opacity=".45"');
 if(k==='squeak')e+=P('M-6 10L7-10',`stroke="${c}" stroke-width="${n(2.8*w/1.8/s,2)}" stroke-linecap="round"`);
 if(k==='jack')e+=R(-8,-5.500,9,11,2.2,'none',S);if(k==='mic')e+=R(-4,-11.500,8,14,4,'none',S);
 return`<g transform="translate(${n(x,2)} ${n(y,2)}) scale(${s})">${e}</g>`};
export const grab=(x,y,c='#6d6b75')=>[-4.5,0,4.5].map(d=>C(x-2.6,y+d,1.35,c)+C(x+2.6,y+d,1.35,c)).join('');
// ---- level of a plucked guitar over time, 0..1
const PL=[[.02,.95,.16],[.10,.6,.1],[.165,.72,.1],[.23,.55,.1],[.30,.9,.17],[.385,.5,.09],[.44,.66,.12],[.52,.0,.1],[.56,.98,.18],[.65,.58,.1],[.71,.7,.1],[.78,.5,.12],[.86,.0,.1],[.885,.86,.2]];
export const pluck=u=>{let v=0;for(const[a,l,d]of PL){const t=u-a;if(t>=0)v=Math.max(v,l*Math.min(1,t/.004)*Math.exp(-t/d*1.15))}return v};
// ---- spectrum of a guitar, t = 0..1 from 20 Hz to 20 kHz
const PK=[[82,.26,.012],[98,.30,.013],[123,.2,.012],[147,.22,.011],[196,.30,.012],[247,.22,.010],[294,.16,.009],[330,.22,.009],[392,.17,.009],[494,.17,.009],[587,.12,.008],[660,.17,.009],[784,.12,.009],[988,.13,.009],[1175,.09,.009],[1480,.11,.012],[1970,.1,.014],[2640,.1,.018],[3500,.07,.018],[5100,.07,.022],[7600,.05,.02]].map(([f,a,w])=>[Math.log(f/20)/Math.log(1000),a,w]);
const WB=(()=>{const r=rng(8),o=[];for(let i=0;i<40;i++)o.push([6+i*3.1+r()*3,r()*6.28,(.5+r()*.6)/(1+i*.06)]);return o})();
export const gs=t=>{let v=.06+.40*smooths((t-.10)/.13)-.10*Math.max(0,t-.4)-.42*Math.max(0,t-.62)-1.6*Math.max(0,t-.93);for(const[c,a,w]of PK)v+=a*Math.exp(-(((t-c)/w)**2));let s=0;for(const[f,q,a]of WB)s+=a*Math.sin(t*f*2.2+q);return clamp(v+s*.010*(.5+t),.01,1)};
// spectrum area made of threads
export const spec=(id,x0,x1,y0,y1,o={})=>{const f=o.f||(()=>1),q=run(x0,x1-x0,u=>lerp(y1,y0,gs(u)*f(u)),o.N||360),c=o.c||'#d9d7e0',B=o.bot||y1;let s=`<defs>${lg(id,[[0,c,o.a??.34],[1,c,.02]],`0 ${y0} 0 ${B}`,1)}</defs>`+(o.pre?P(smooth(run(x0,x1-x0,u=>lerp(y1,y0,gs(u)*(o.pre===1?1:o.pre(u))),o.N||360)),'stroke="#d9d7e0" stroke-opacity=".28" stroke-width="1.2"'):'')+`<path d="${smooth(q)}L${x1} ${B}L${x0} ${B}Z" fill="${o.fill||`url(#${id})`}"/>`;
 for(let k=0;k<(o.k??6);k++)s+=P(smooth(q.map(z=>[z[0],lerp(z[1],B,k*.11)])),`stroke="${o.line||c}" stroke-opacity="${n((k?.26:.85)*(1-k*.13)*(o.la??1),2)}" stroke-width="${k?1:1.8}"`);return s};
// ---- pictures: what a module does, in a box of any size
export const pic={
 noise(x,y,w,h,c,q){const b=y+h-12,r=rng(6),N=Math.floor((w-20)/6.2);let s='';for(let i=0;i<N;i++){const u=i/(N-1),e=pluck(u*.55),nf=.10+.07*r(),X=x+12+i*(w-24)/(N-1),H=h-30;s+=L(X,b,X,b-Math.max(3,nf*H),'#6f6d78',2.6,'stroke-linecap="round" stroke-opacity=".75"');if(e>.17)s+=L(X,b-nf*H-5,X,b-Math.max(nf*H+6,e*H),lit(c,.05),2.6,'stroke-linecap="round"')}return s+L(x+10,b-.21*(h-30),x+w-10,b-.21*(h-30),q,1.6,'stroke-dasharray="1.500 5" stroke-linecap="round"')},
 squeak(x,y,w,h,c,q){const b=y+h-12,N=Math.floor((w-22)/9);let s='';for(let i=0;i<N;i++){const u=i/(N-1),hot=Math.exp(-(((u-.7)/.11)**2)),X=x+13+i*(w-26)/(N-1),H=(h-32)*(.95-.62*u+.14*Math.sin(i*1.9)),T0=H+hot*(h-32)*.42;if(hot>.25)s+=L(X,b,X,b-T0,q,3.4,'stroke-linecap="round" stroke-opacity=".38"');s+=L(X,b,X,b-H*(hot>.25?.86:1),hot>.25?lit(q,.12):'#8b8994',3.4,'stroke-linecap="round"')}return s},
 body(x,y,w,h,c,q){const len=Math.min(w-18,(h-14)/.80),cx=x+w/2,cy=y+h/2;let s=`<path d="${bodyD(cx,cy,len,1,30)}" fill="${c}" fill-opacity=".08"/>`;[1,.86,.72,.58,.44].forEach((k,i)=>s+=P(bodyD(cx,cy,len,k,26),`stroke="${i?q:lit(c,.1)}" stroke-width="${i?1.1:2}" stroke-opacity="${i?n(.62-.1*i,2):1}"`));return s+C(cx+len*.13,cy,len*.085,'#0c0b0e',`stroke="${lit(c,.1)}" stroke-width="1.6"`)},
 eq(x,y,w,h,c,q){const m=y+h*.52,f=u=>clamp(m+h*.42*(1-smooths((u-.08)/.13))+h*.20*gauss(u,.32,.08)-h*.17*gauss(u,.66,.11)-h*.16*smooths((u-.78)/.16),y+6,y+h-5),z=run(x,w,f,70);return[.33,.67].map(k=>L(x+w*k,y+8,x+w*k,y+h-8,'#fff',1,'stroke-opacity=".06"')).join('')+`<path d="${pl(z)}L${x+w} ${m}H${x}Z" fill="${c}" fill-opacity=".14"/>`+P(pl(z),`stroke="${lit(c,.12)}" stroke-width="2.1"`)+[.21,.32,.66,.93].map(k=>C(x+w*k,f(k),3.8,'#19181c',`stroke="${lit(c,.3)}" stroke-width="1.7"`)).join('')},
 comp(x,y,w,h,c,q){const a=Math.min(w-24,(h-18)*1.35),X=x+(w-a)/2,b=y+h-9,H=h-18,g=u=>{const t=.5,r=.32,d=u-t;return d<-.1?u:d>.1?t+d*r:u-(1-r)*((d+.1)**2)/.4},z=run(X,a,u=>b-g(u)*H,40);return L(X,b,X+a,b-H,'#fff',1.2,'stroke-opacity=".2" stroke-dasharray="2 5" stroke-linecap="round"')+`<path d="${pl(z)}L${n(X+a)} ${n(b-H)}L${n(X+a*.4)} ${n(b-H*.4)}Z" fill="${q}" fill-opacity=".2"/>`+[.33,.66].map(k=>P(pl(run(X+a*.4,a*.6,v=>{const u=.4+.6*v;return b-lerp(g(u),u,k)*H},30)),`stroke="${q}" stroke-opacity=".42"`)).join('')+P(pl(z),`stroke="${lit(c,.12)}" stroke-width="2.3" stroke-linecap="round"`)+C(X+a*.78,b-g(.78)*H,4.2,WH)},
 sat(x,y,w,h,c,q){const m=y+h/2,a=h*.31,sn=u=>Math.sin(u*Math.PI*(w<90?2.6:4)),tn=u=>Math.tanh(2.5*sn(u)),A1=run(x+10,w-20,u=>m-a*1.12*sn(u),70),B1=run(x+10,w-20,u=>m-a*tn(u),70);return L(x+10,m,x+w-10,m,'#fff',1,'stroke-opacity=".1"')+`<path d="${pl(A1)}${back(B1)}Z" fill="${q}" fill-opacity=".26"/>`+P(pl(A1),`stroke="${q}" stroke-opacity=".6" stroke-width="1.3"`)+P(pl(B1),`stroke="${lit(c,.12)}" stroke-width="2.2"`)},
 widen(x,y,w,h,c,q){const cx=x+w/2,b=y+h-12,Rm=Math.min(h-22,w/2-8);let s='';for(let i=-12;i<=12;i++){const a=i*6.6,r=Rm*(.42+.5*Math.exp(-(((Math.abs(a)-52)/22)**2))+.34*Math.exp(-((a/13)**2)))*(.94+.06*Math.sin(i*2.1));s+=L(...pol(cx,b,10,a),...pol(cx,b,Math.min(r,Rm),a),Math.abs(a)>24?lit(q,.08):'#c9c7d0',2.4,`stroke-linecap="round" stroke-opacity="${Math.abs(a)>24?.95:.7}"`)}return s+P(arc(cx,b,Rm,-84,84),'stroke="#fff" stroke-opacity=".1"')},
 chorus(x,y,w,h,c,q){const m=y+h/2;return[0,1.9].map((d,j)=>[0,1,2].map(k=>P(smooth(run(x+10,w-20,u=>m+(h*.27-k*h*.055)*-Math.sin(u*(w<90?6.6:10)+d),40)),`stroke="${j?lit(c,.1):q}" stroke-width="${k?1:2.1}" stroke-opacity="${k?n(.4/k,2):.95}"`)).join('')).join('')},
 delay(x,y,w,h,c,q){const m=y+h/2,g=Math.min(w/5.4,74),x0=x+(w-g*4)/2;return L(x+12,m,x+w-12,m,'#fff',1,'stroke-opacity=".09"')+[.82,.66,.42,.24,.12].map((k,i)=>[-1,1].map(e=>{const a=k*(i?(i%2^(e>0)?1:.72):1);return L(x0+i*g,m+e*5,x0+i*g,m+e*Math.max(7,h/2*a),i?lit(q,.08):'#c9c7d0',Math.min(7,g*.16+1.6),`stroke-linecap="round" stroke-opacity="${i?n(1.05-.16*i,2):.85}"`)}).join('')).join('')},
 reverb(x,y,w,h,c,q){const m=y+h/2,r=rng(4),N=Math.floor((w-34)/6);let s=L(x+14,m-h*.36,x+14,m+h*.36,'#c9c7d0',5,'stroke-linecap="round" stroke-opacity=".85"');for(let i=0;i<N;i++){const a=h*.32*Math.exp(-i/N*2.6)*(.72+.5*r()),X=x+26+i*(w-38)/(N-1||1);s+=L(X,m-a,X,m+a,lit(q,.1),2.8,`stroke-linecap="round" stroke-opacity="${n(1-.72*i/N,2)}"`)}return s}};
export const screen=(k,x,y,w,h,c,q,r=14)=>R(x,y,w,h,r,'#0a090c','fill-opacity=".55"')+R(x+.5,y+.5,w-1,h-1,r,'none','stroke="#fff" stroke-opacity=".06"')+pic[k](x,y,w,h,c,q);
// ---- controls
export const tsw=(x,y,on,c,s=.8)=>`<g transform="translate(${x} ${y}) scale(${s})">${sw(0,0,on,c)}</g>`;
export const cap=(x,y,t,s=14.5,k=LB)=>T(x,y,t,s,k,{a:'middle',w:600});
export const vu=(x,y,v,u,s=15,o={})=>T(x,y,`${v} <tspan fill="${FT}" font-weight="500">${u}</tspan>`,s,TX,{w:600,...o});
export const chip=(x,y,w,t,o={})=>{const h=o.h||34;return R(x,y,w,h,o.r??10,o.on?hx(o.c,'#1c1b20',.74):'#26242b',`fill-opacity=".92" stroke="${o.on?o.c:'#fff'}" stroke-opacity="${o.on?.6:.13}"`)+(o.icon?(o.ic?ic:mi)(o.icon,x+(t?20:w/2),y+h/2,o.on||o.tint?lit(o.c,.2):DM,o.is||.8,1.7):'')+(t?(o.menu?T(x+(o.icon?38:14),y+h/2+5.2,t,14.5,TX,{w:600})+tri(x+w-18,y+h/2):T(x+w/2+(o.icon?12:0),y+h/2+5.2,t,14.5,o.on?TX:'#c4c2cb',{a:'middle',w:600})):'')};
// Plugged In / Mic'd Up
export const source=(x,y,w,on,c,o={})=>{const h=o.h||46,k=w/2;return R(x,y,w,h,h/2,'#0a090c','fill-opacity=".62"')+R(x+.5,y+.5,w-1,h-1,h/2,'none','stroke="#fff" stroke-opacity=".12"')+R(x+on*k+4,y+4,k-8,h-8,(h-8)/2,dk(c,.7),`stroke="${c}" stroke-opacity=".75" stroke-width="1.3"`)+[['jack','Plugged In'],['mic','Mic\u2019d Up']].map(([i,t],j)=>{const X=x+k*(j+.5),tw=t.length*7.9,q=j===on;return mi(i,X-tw/2-6,y+h/2,q?lit(c,.25):DM,.92)+T(X+13,y+h/2+5.3,t,o.s||15,q?TX:DM,{a:'middle',w:600})}).join('')};
// knob of the family: value inside, name below
export const kn=(x,y,r,v,c,t,name,o={})=>face(x,y,r)+(o.bi?val(x,y,r,v,1,c,r>36?4.2:3.2):val(x,y,r,v,0,c,r>36?4.2:3.2))+(t?T(x,y+(r>36?6.5:5),t,o.s||(r>36?19:13.5),TX,{a:'middle',w:600}):'')+(name?cap(x,y+r+(o.d||24),name,o.ns||14.5):'');
// the big dial: value in the middle, live ring of ticks
export const dial=(x,y,r,v,live,c,t,u,o={})=>{const w=o.ring??r*.42,N=o.N??72,q=o.lc||c;let s=C(x,y,r+w,'#131216',`stroke="#fff" stroke-opacity=".14" filter="url(#sh)"`);for(let i=0;i<=N;i++){const a=-140+280*i/N,on=i/N<=live,h=(i%(N/6)===0?1.6:1)*w*.29;s+=L(...pol(x,y,r+w*.22,a),...pol(x,y,r+w*.22+h,a),on?q:'#4b4952',o.tw??2.2,'stroke-linecap="round"')}
 return s+face(x,y,r)+Arc(x,y,r-r*.13,-140,A(v),c,r*.062)+mk(x,y,A(v),r-r*.21,r-r*.05,WH,2.8)+T(x,y+r*.1,t,n(r*.43),TX,{a:'middle',w:600})+T(x,y+r*.37,u,n(Math.max(13,r*.17)),DM,{a:'middle'})+(o.live?T(x,y+r+w*.12,o.live,14,q,{a:'middle',w:600}):'')};
export const under=(x,y,w,c)=>[0,1,2].map(j=>L(x-w/2+j*w*.11,y+j*3.4,x+w/2-j*w*.11,y+j*3.4,c,1.7,`stroke-linecap="round" stroke-opacity="${[1,.45,.2][j]}"`)).join('');
export const foot=(mid='2.7 ms latency',l='')=>R(0,972,1600,46,0,'#161518')+L(0,972.5,1600,972.5,'#fff',1,'stroke-opacity=".07"')+T(53,1001,'Bypass',16,'#b4b2bb',{w:600})+l+T(800,1000.5,mid,14.5,FT,{a:'middle'})+T(1547,1000.5,'120.0 BPM',14.5,FT,{a:'end'});
// tuner: the note and how far it is off
export const tuner=(x,y,w,note,ct,c)=>{let s=T(x,y+6,note,26,TX,{w:600})+T(x+w,y+4,`${ct>0?'+':'\u2212'}${Math.abs(ct)} <tspan fill="${FT}" font-weight="500">ct</tspan>`,14.5,lit(c,.15),{a:'end',w:600});const b=y+42;for(let i=0;i<=20;i++){const X=x+2+(w-4)*i/20,m=i===10;s+=L(X,b,X,b-(m?17:i%5?7:11),m?WH:'#5a5862',m?2.4:1.8,'stroke-linecap="round"')}const X=x+2+(w-4)*(.5+ct/50);return s+L(X,b+1,X,b-19,lit(c,.1),3,'stroke-linecap="round"')};
export const strip=(dx=[])=>R(0,66,1600,135,0,'#17161a','fill-opacity=".55"')+dx.map(x=>`<line x1="${x}" x2="${x}" y1="86" y2="186" stroke="url(#dv)"/>`).join('')+L(0,200.5,1600,200.5,'#fff',1,'stroke-opacity=".07"');
export const dvd=lg('dv',[[0,'#fff',0],[.3,'#fff',.14],[.7,'#fff',.14],[1,'#fff',0]],'0 86 0 186',1);
export const ik=(x,y,c,f=.5,t='0.0 dB')=>face(x,y,27)+val(x,y,27,f,1,c,3.2)+T(x,y+50,t,14.5,TX,{a:'middle',w:600});
export const panel=(x,y,w,h)=>glassbar(x,y,w,h);
export const vline=(x,a,b)=>L(x,a,x,b,'#fff',1,'stroke-opacity=".09"');
