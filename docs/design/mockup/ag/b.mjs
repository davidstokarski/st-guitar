import * as b from './base.mjs';
const {n,clamp,lerp,smooth,pol,arc,P,Arc,C,R,L,T,lg,ic,rng,resp,hx,TX,DM,FT,LB,WH,WW,PU,AM,BL,VI,ST,M,by,pl,back,halo,tri,lit,dk,mk,face,val,field,sw,seg,pill,meter,run,gauss,smooths,box,bodyD,bodyPts,mi,grab,pluck,gs,spec,pic,screen,tsw,cap,vu,chip,source,kn,dial,under,tuner,strip,ik,panel,vline}=b;
// a thin slider with a pill handle
export const thread=(x,y,w,f,c,o={})=>{const X=x+w*f,hX=clamp(X,x+5,x+w-5);return R(x,y-1.5,w,3,1.5,'#000','fill-opacity=".5"')+R(x,y-1.5,w,3,1.5,'#fff','fill-opacity=".1"')+(f>0?R(x,y-1.5,w*f,3,1.5,c):'')+R(hX-5.5,y-10,11,20,5.5,'#26242b',`stroke="${lit(c)}" stroke-width="1.6"`)+L(hX,y-4,hX,y+4,lit(c),1.6,'stroke-linecap="round"')};
// the strip of ST Vox with the source in its middle
export const top=(c,q,on,sc=c)=>strip([192,640,905,1150,1419])+T(26,94,'Input',14,DM,{w:600})+meter(26,108,76,.6)+ik(113,134,c)+T(216,94,'Source',14,DM,{w:600})+source(214,116,402,on,sc,{h:56,s:16.5})+T(665,94,'Guitar',14,DM,{w:600})+pill(665,109,216,'Dreadnought')+pill(665,152,104,'Steel')+pill(777,152,104,'Strum')+T(930,94,'Tuner',14,DM,{w:600})+tuner(930,122,196,'E2',4,q)+T(1175,94,'Limiter',14,DM,{w:600})+sw(1356,79,1,c)+ik(1242,134,c,1,'\u22120.5 dB')+R(1362,112,8,72,4,'#000','fill-opacity=".5"')+R(1362,112,8,9,4,q)+[['0',122],['3',137],['6',152],['12',182]].map(([t,y])=>T(1383,y,t,13,FT,{a:'middle'})).join('')+T(1437,94,'Output',14,DM,{w:600})+ik(1486,134,c)+meter(1556,108,76,.7);

// ===================== 4  microphones on the guitar
export function mics(){const c=AM,cx=606,cy=402,len=900;let s='',o='';const ux=u=>cx+(u-.5)*len;
 const A=[ux(1.03),cy-92],B=[ux(.2),cy+150],neck0=ux(.985);
 const conts=[1,.93,.86,.79,.72,.65,.58,.51,.44,.37,.30,.23];
 const g=(col,a0,w0)=>conts.map((k,i)=>P(bodyD(cx,cy,len,k,44),`stroke="${col}" stroke-width="${i?w0:w0+1}" stroke-opacity="${n(a0*(i?1-.045*i:1.6),3)}"`)).join('');
 s+=`<path d="${bodyD(cx,cy,len,1,44)}" fill="url(#bf)"/>`+g('#d9d7e0',.17,1.1);
 // close to a microphone the threads light up
 s+=`<g mask="url(#mA)">${g(lit(c,.1),.85,1.5)}</g>`;
 // neck, frets, hole, bridge, strings
 s+=`<path d="M${neck0} ${cy-40}L1600 ${cy-32}V${cy+32}L${neck0} ${cy+40}Z" fill="#17161a" fill-opacity=".9" stroke="#fff" stroke-opacity=".13"/>`;
 for(let i=0;i<9;i++){const x=ux(1.03)+lerp(0,470,1-Math.pow(1-i/9,1.0))+i*i*.9;if(x<1600)s+=L(x,cy-38,x,cy+38,'#fff',i?1.2:1.8,`stroke-opacity="${i?.14:.3}"`)}
 s+=C(ux(.665),cy,66,'#0b0a0d',`stroke="#d9d7e0" stroke-opacity=".4" stroke-width="1.4"`)+[74,80,90].map((r,i)=>C(ux(.665),cy,r,'none',`stroke="${i===1?c:'#d9d7e0'}" stroke-opacity="${[.22,.4,.16][i]}" stroke-width="1.2"`)).join('');
 s+=R(ux(.255)-15,cy-94,30,188,12,'#1c1b20','stroke="#fff" stroke-opacity=".18"');
 for(let j=0;j<6;j++){const y=cy+(j-2.5)*21,y2=cy+(j-2.5)*11.5,q=[];for(let k=-1;k<=1;k++){const p=[];for(let i=0;i<=80;i++){const u=i/80,x=lerp(ux(.255),1600,u);p.push([x,lerp(y,y2,u)+k*5*Math.sin(Math.PI*Math.min(1,u*1.35))*Math.cos(u*16+j*1.4)])}s+=P(pl(p),`stroke="${k?c:'#f0e9df'}" stroke-opacity="${k?.3:.85}" stroke-width="${k?1:[2.6,2.3,1.9,1.6,1.3,1.1][j]}"`)}}
 const d=lg('bf',[[0,'#34323a',.32],[1,'#1c1b20',.2]],`${ux(0)} 0 ${ux(1)} 0`,1)+`<radialGradient id="ra" gradientUnits="userSpaceOnUse" cx="${A[0]}" cy="${A[1]}" r="330"><stop offset="0" stop-color="#fff"/><stop offset="1" stop-color="#000"/></radialGradient><radialGradient id="rb" gradientUnits="userSpaceOnUse" cx="${B[0]}" cy="${B[1]}" r="270"><stop offset="0" stop-color="#fff" stop-opacity=".75"/><stop offset="1" stop-color="#fff" stop-opacity="0"/></radialGradient><mask id="mA" maskUnits="userSpaceOnUse" x="0" y="0" width="1600" height="1018"><rect width="1600" height="1018" fill="url(#ra)"/><rect width="1600" height="1018" fill="url(#rb)"/></mask>`;
 // microphones
 const mic=([x,y],t,u,sel,al)=>{let z='';for(let k=1;k<=4;k++)z+=P(arc(x,y,34+k*17,al-46,al+46),`stroke="${c}" stroke-width="1.6" stroke-linecap="round" stroke-opacity="${n((sel?.75:.5)-.14*k+.1,2)}"`);z+=(sel?C(x,y,39,c,'fill-opacity=".2"'):'')+C(x,y,30,'#1c1b20',`stroke="${sel?lit(c,.1):'#8d8b96'}" stroke-width="${sel?2.2:1.5}" filter="url(#ns)"`)+mi('mic',x,y,sel?WH:LB,1.15,2);return z+T(x+(sel?46:44),y+(sel?-22:30),t,16,TX,{w:600,x:halo})+T(x+(sel?46:44),y+(sel?-2:50),u,14,sel?lit(c,.2):DM,{w:600,x:halo})};
 o+=mic(B,'Mic 2','Lower bout, 40 cm',0,20)+mic(A,'Mic 1','12th fret, 24 cm',1,196);
 // source
 o+=R(24,88,330,52,26,'#141317')+source(24,88,330,0,c,{h:52,s:16})+T(44,166,'Microphones modelled from the pickup',14,LB,{w:500,x:halo});
 // panel of the chosen microphone
 const x=1250,w=326,y=88;o+=panel(x,y,w,640)+seg(x+20,y+20,w-40,['Mic 1','Mic 2'],0,c,40)+T(x+21,y+92,'Microphone',13.5,DM,{w:600})+pill(x+20,y+104,w-40,'Small Condenser');
 [['Distance','24','cm',.4],['Angle','15\u00b0','',.6],['Level','0.0','dB',.75],['Pan','20R','',.6,1]].forEach(([l,v,u,f,bi],i)=>o+=field(x+20+(i%2)*147,y+176+Math.floor(i/2)*84,139,l,v,u,f,WW,{bi}));
 o+=L(x+20,y+326,x+w-20,y+326,'#fff',1,'stroke-opacity=".09"')+T(x+21,y+358,'Pickup',15,LB,{w:600})+T(x+w-21,y+358,'Mics',15,LB,{a:'end',w:600})+thread(x+21,y+388,w-42,.68,c)+T(x+w/2,y+358,'68 %',15,TX,{a:'middle',w:600});
 o+=L(x+20,y+420,x+w-20,y+420,'#fff',1,'stroke-opacity=".09"')+T(x+21,y+454,'Guitar',13.5,DM,{w:600})+pill(x+20,y+466,w-40,'Dreadnought')+pill(x+20,y+512,139,'Steel')+pill(x+167,y+512,139,'Strum')+sw(x+21,y+576,1,c)+T(x+70,y+591,'Align phase',14.5,LB,{w:600})+T(x+w-21,y+591,'0.4 ms',14.5,FT,{a:'end',w:600});
 // the chain below
 o+=panel(24,748,1552,206);const W=1552/10;M.forEach((m,i)=>{const X=24+W*(i+.5),sel=m.k==='body',Y=832;if(sel)o+=R(X-W/2+8,758,W-16,186,18,c,`fill-opacity=".1" stroke="${c}" stroke-opacity=".5"`);else if(i&&i!==3)o+=L(24+W*i,772,24+W*i,930,'#fff',1,'stroke-opacity=".07"');o+=`<g opacity="${m.on?1:.5}">`+face(X,Y,38)+Arc(X,Y,31,-140,-140+280*m.f,c,3.8)+mi(m.k,X,Y-1,m.on?TX:DM,1.05,1.9)+'</g>'+grab(X,773,sel?LB:'#5d5b65').replace(/<circle/g,'<circle')+T(X,900,m.t,15,m.on?TX:FT,{a:'middle',w:600})+T(X,922,m.on?`${m.v} ${m.u}`:'Off',14,FT,{a:'middle',w:600})});
 return{d:d+b.shadow('ns',5,8,.65),s,o}}

// ===================== 5  everything on the spectrum
export function spectrumAll(){const W=1400,X=f=>W*Math.log(f/20)/Math.log(1000),U=x=>20*1000**(x/W),y0=292,G=15.5,b0=690;let s='',o='';
 const win=(x,a,z,k=9)=>1/(1+Math.exp(-(x-X(a))/k))/(1+Math.exp(-(X(z)-x)/k));
 const dips=[{a:88,z:185,g:4.8,c:AM,t:'Body',v:'\u22124.8 dB'},{a:2350,z:6400,g:6.2,c:BL,t:'Squeak',v:'\u22126.2 dB',sel:1}],air=x=>3.2*smooths((x-X(6800))/(X(13000)-X(6800)))+1.6*gauss(x,X(900),150);
 const lin=x=>y0-air(x)*G;
 s+=[50,100,200,500,1000,2000,5000,10000].map(f=>L(X(f),160,X(f),b0,'#fff',1,'stroke-opacity=".035"')+T(X(f),158,f>=1000?f/1000+'k':f,13,FT,{a:'middle'})).join('');
 const gain=u=>{const x=u*W;let g=air(x);for(const q of dips)g-=q.g*win(x,q.a,q.z);return Math.pow(10,g/42)};
 const ac=[];for(let i=0;i<=140;i++){const x=i/140*W;let k='#8d8b96',a=.36;for(const q of dips){const w=win(x,q.a,q.z,6);k=hx(k,q.c,w);a=lerp(a,q.sel?.62:.5,w)}ac.push([n(i/140,4),k,n(a,3)])}
 const al=ac.map(([p,k,a])=>[p,k==='#8d8b96'?'#d9d7e0':k,clamp(a*1.6,0,1)]);
 const top0=392,q=run(0,W,u=>lerp(b0,top0,gs(u)*gain(u)),360),pre=run(0,W,u=>lerp(b0,top0,gs(u)),360);
 const sat=q.map(z=>[z[0],z[1]-30*gauss(z[0],X(1900),190)*(.6+.4*Math.sin(z[0]*.09))]);
 let z0=`<path d="${smooth(pre)}L${W} ${b0}L0 ${b0}Z" fill="#8d8b96" fill-opacity=".13"/>`+P(smooth(pre),'stroke="#d9d7e0" stroke-opacity=".34" stroke-width="1.2"');
 z0+=`<path d="${smooth(sat)}${back(q)}Z" fill="${AM}" fill-opacity=".22"/>`+P(smooth(sat),`stroke="${AM}" stroke-opacity=".0"`)+`<path d="${smooth(q)}L${W} ${b0}L0 ${b0}Z" fill="url(#ac)"/>`;for(let k=0;k<6;k++)z0+=P(smooth(q.map(z=>[z[0],lerp(z[1],b0,k*.13)])),`stroke="url(#al)" stroke-opacity="${k?n(.42-.06*k,2):1}" stroke-width="${k?1:1.9}"`);
 // noise floor, taken out below the line
 const nr=rng(21);const nf=u=>652-13*Math.sin(u*3.1)-5*Math.sin(u*21)+14*u;for(let i=0;i<=232;i++){const x=6+i*6,t=nf(x/W)+6+nr()*10;z0+=L(x,b0-1,x,t,BL,2,'stroke-opacity=".42" stroke-linecap="round"')}
 z0+=P(smooth(run(0,W,nf,90)),`stroke="${lit(BL,.2)}" stroke-width="1.8" stroke-dasharray="1.500 6" stroke-linecap="round"`);
 s+=`<g mask="url(#mx)">${z0}</g>`;
 // what dips, hanging from the curve
 const full=x=>lin(x)+dips.reduce((a,e)=>a+e.g*win(x,e.a,e.z),0)*G;
 for(const e of dips){const a=Math.max(0,X(e.a)-60),w=X(e.z)+60-a,f=x=>lin(x)+e.g*win(x,e.a,e.z)*G,tp=run(a,w,u=>lin(a+w*u),90),bt=run(a,w,u=>f(a+w*u),90);s+=`<path d="${smooth(tp)}${back(bt)}Z" fill="${e.c}" fill-opacity="${e.sel?.3:.2}"/>`+[.2,.4,.6,.8].map(k=>P(smooth(tp.map((z,i)=>[z[0],lerp(z[1],bt[i][1],k)])),`stroke="${e.c}" stroke-opacity=".4"`)).join('')+P(smooth(bt),`stroke="${e.c}" stroke-width="${e.sel?2.3:1.8}"`)}
 const ln=run(0,W,u=>lin(u*W),200);s+=`<g mask="url(#mx)">${P(smooth(ln),'stroke="#f4f1f8" stroke-width="8" stroke-opacity=".16" filter="url(#gl)"')+P(smooth(ln),'stroke="#f4f1f8" stroke-width="2.5"')}</g>`;
 for(const e of dips){const x=(X(e.a)+X(e.z))/2,y=lin(x);for(const f of[e.a,e.z])s+=L(X(f),172,X(f),b0,'#fff',1.2,'stroke-opacity=".16"')+(e.sel?R(X(f)-5.5,lin(X(f))-14,11,28,5.5,'#1c1b20',`stroke="${e.c}" stroke-width="1.6"`)+L(X(f),lin(X(f))-5,X(f),lin(X(f))+5,WH,1.8,'stroke-linecap="round"'):'');
  o+=R(x-34,y-14,68,28,14,e.sel?dk(e.c,.6):'#1c1b20',`stroke="${e.c}" stroke-width="${e.sel?2.2:1.5}"`)+mi(e.t.toLowerCase(),x,y,e.sel?WH:lit(e.c,.2),.85,1.8)+T(x,y+e.g*G+28,e.v,14.5,lit(e.c,.2),{a:'middle',w:600,x:halo})}
 [[900,'eq'],[12500,'eq']].forEach(([f])=>{const x=X(f),y=lin(x);o+=C(x,y,7.5,'#19181c','stroke="#f4f1f8" stroke-width="2.1"')});
 o+=T(X(900),lin(X(900))-20,'Warmth',14,LB,{a:'middle',w:600,x:halo})+T(X(12500),lin(X(12500))-20,'Air',14,LB,{a:'middle',w:600,x:halo})+T(X(1480),474,'Saturate',14,lit(AM,.2),{a:'middle',w:600,x:halo})+T(28,632,'De-Noise',14,lit(BL,.25),{w:600,x:halo});
 // the chain along the top
 let x=24;M.forEach((m,i)=>{const k=ST[m.g],sel=m.k==='squeak',w=m.t.length*8.6+57;o+=R(x,84,w,42,13,sel?dk(k,.6):'#222126',`fill-opacity=".95" stroke="${sel?k:'#fff'}" stroke-opacity="${sel?.9:.12}" stroke-width="1.2"`)+mi(m.k,x+23,105,m.on?lit(k,.1):'#5f5d67',.8,1.8)+T(x+41,110.500,m.t,14.5,m.on?TX:FT,{w:600});x+=w;if(i<9){o+=L(x+2,105,x+8,105,'#6d6b75',1.8,'stroke-linecap="round"');x+=10}});
 o+=source(1576-284,82,284,1,AM,{h:46,s:14.5});
 // space on the right
 o+=panel(1424,172,152,520)+T(1500,202,'Space',15,TX,{a:'middle',w:600});['widen','chorus','delay','reverb'].forEach((k,i)=>{const m=by[k],Y=254+i*119;o+=`<g opacity="${m.on?1:.5}">`+face(1500,Y,33)+Arc(1500,Y,26.5,-140,-140+280*m.f,VI,3.4)+mi(k,1500,Y,TX,.95,1.9)+'</g>'+T(1500,Y+54,m.t,14.5,m.on?LB:FT,{a:'middle',w:600})});
 // three pieces of glass at the bottom
 const py=722,ph=232;o+=panel(24,py,190,ph)+T(46,py+34,'Input',15,TX,{w:600})+kn(96,py+112,42,.5,WW,'0.0','',{bi:1})+meter(162,py+66,96,.6)+pill(40,py+180,158,'Dreadnought',36);
 o+=panel(1386,py,190,ph)+T(1408,py+34,'Output',15,TX,{w:600})+kn(1458,py+112,42,.5,WW,'0.0','',{bi:1})+meter(1524,py+66,96,.7)+T(1408,py+203,'Limiter',14.5,LB,{w:600})+sw(1518,py+188,1,WW);
 const a=232,w=1136,c=BL;o+=panel(a,py,w,ph)+chip(a+20,py+18,42,'',{icon:'power',ic:1,on:1,c})+chip(a+70,py+18,146,'Squeak',{menu:1})+chip(a+224,py+18,118,'Wound',{menu:1})+chip(a+w-112,py+18,92,'Listen',{})+chip(a+w-212,py+18,92,'Auto',{on:1,c});
 [['From','2.35','kHz',.69],['To','6.40','kHz',.83],['Speed','Fast','',.7]].forEach(([l,v,u,f],i)=>o+=kn(a+76+i*122,py+118,38,f,c,v,l,{d:30}));[['Softness','40','%',.4],['Keep Pick','65','%',.65],['Mix','100','%',1]].forEach(([l,v,u,f],i)=>o+=kn(a+w-320+i*122,py+118,38,f,c,v,l,{d:30}));
 o+=dial(a+w/2,py+92,94,.45,.5,c,'45','%',{live:'\u22126.2 dB'});
 return{d:lg('ac',ac,`0 0 ${W} 0`,1)+lg('al',al,`0 0 ${W} 0`,1)+lg('mxg',[[0,'#000'],[.02,'#fff'],[.97,'#fff'],[1,'#000']],`0 0 ${W+6} 0`,1)+`<mask id="mx" maskUnits="userSpaceOnUse" x="0" y="0" width="1600" height="1018"><rect x="0" y="66" width="${W+6}" height="640" fill="url(#mxg)"/><rect x="0" y="640" width="${W+6}" height="66" fill="url(#mxb)"/></mask>`+lg('mxb',[[0,'#000',0],[.35,'#000',.1],[1,'#000',1]],'0 640 0 700',1),s,o}}

// ===================== 6  three stages
export function stages(){let s='',o=top(WW,PU,1,AM);const w=508,y=216,h=740;
 const boom={k:'boom',t:'Boom',l:'Amount',v:'30',u:'%',f:.3,on:1,g:'clean'};
 const G3=[['Clean',BL,.5,'50','\u221218 dB noise',['noise','squeak',boom],'noise'],['Tone',AM,.6,'60','\u22124.2 dB',['body','eq','comp','sat'],'eq'],['Space',VI,.4,'40','1.8 s',['widen','chorus','delay','reverb'],'reverb']];
 G3.forEach(([t,c,f,v,live,ms,pk],i)=>{const x=21+i*525,r=56;o+=panel(x,y,w,h)+dial(x+104,y+108,r,f,f*.8,c,v,'%',{ring:24,tw:2});
  o+=T(x+204,y+46,t,21,TX,{w:600})+T(x+w-22,y+45,live,14.5,lit(c,.15),{a:'end',w:600})+screen(pk,x+204,y+66,w-226,118,WW,c);
  let Y=y+216;ms.forEach(m0=>{const m=typeof m0==='string'?by[m0]:m0,big=m.k==='reverb',H=big?192:92;o+=R(x+14,Y,w-28,H,16,'#0e0d11',`fill-opacity="${big?.62:.42}" stroke="${big?c:'#fff'}" stroke-opacity="${big?.5:.07}"`)+grab(x+32,Y+30)+`<g opacity="${m.on?1:.5}">`;
   o+=(m.k==='boom'?P(`M${x+50} ${Y+37}c5 0 5-15 10-15s4 12 9 12 4-1 5-1`,`stroke="${lit(c,.1)}" stroke-width="1.8" stroke-linecap="round"`):mi(m.k,x+62,Y+30,lit(c,.1),.95,1.8))+T(x+86,Y+35.500,m.t,16,TX,{w:600})+vu(x+w-82,Y+35.500,m.v,m.u,15,{a:'end'})+thread(x+32,Y+67,w-64,m.f,c)+'</g>'+tsw(x+w-66,Y+20,m.on,c,.9);
   if(big)[['Type','Plate','',.5,{menu:1}],['Decay','1.80','s',.5],['Pre-Delay','24','ms',.3],['Low Cut','180','Hz',.3]].forEach(([l,a,u,q,k],j)=>o+=field(x+30+j*114,Y+118,106,l,a,u,q,WW,k||{}));Y+=H+8});
  if(i<2){o+=R(x+14.500,Y+.5,w-29,91,16,'#000',`fill-opacity=".14" stroke="${c}" stroke-opacity=".38" stroke-width="1.3" stroke-dasharray="3 7" stroke-linecap="round"`)+ic('plus',x+w/2-62,Y+46,LB,1)+T(x+w/2-44,Y+51,'Add an effect',15,LB,{w:600});Y+=100;}
  if(i===0)o+=T(x+w/2,Y+50,'Drag effects up, down or into another stage',14,FT,{a:'middle'});
  if(i<2){const X=x+w+8.5;o+=P(`M${X-4} ${y+100}l7 8-7 8`,`stroke="${DM}" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"`)}});
 return{s:R(0,201,1600,771,0,'url(#ds)'),o}}

// ===================== 7  the chain as a list, one big view beside it
const EH=[[.03,.95,.07],[.10,.6,.05],[.165,.74,.055],[.225,.5,.05],[.405,.9,.07],[.48,.55,.05],[.535,.7,.055],[.60,.42,.045],[.775,.98,.07],[.85,.6,.05],[.91,.78,.07]];
const EV=u=>{let v=0;for(const[a,l,d]of EH){const t=u-a;if(t>=0)v=Math.max(v,l*Math.min(1,t/.004)*Math.exp(-t/d*1.25))}return v};
export function list(){const c=AM;let s='',o='';const x=24,w=366,dx=410,dw=1166;
 // view: the playing over time
 const y0=84,y1=636,m=352,N=760,r=rng(31),H=196,U=u=>u*1.0,env=[],nz=[];for(let i=0;i<N;i++){env.push(EV(i/N)*(.86+.2*r()));nz.push(.10+.055*r())}
 s+=`<clipPath id="vw"><rect x="${dx}" y="${y0}" width="${dw}" height="${y1-y0}" rx="22"/></clipPath>`+R(dx,y0,dw,y1-y0,22,'url(#ds)')+`<g clip-path="url(#vw)">`;
 const px=i=>dx+16+(dw-84)*i/(N-1);for(let i=0;i<=8;i++)s+=L(dx+16+(dw-84)*i/8,y0+64,dx+16+(dw-84)*i/8,y1-36,'#fff',1,'stroke-opacity=".035"')+(i%2?'':T(dx+16+(dw-84)*i/8+(i?0:10),y1-14,i/2+' s',13,FT,{a:'middle'}));
 const shape=(f)=>{const a=[],z=[];for(let i=0;i<N;i++){const v=f(i);a.push([px(i),m-v*H]);z.push([px(i),m+v*H])}return pl(a)+back(z)+'Z'};
 const ga=env.map((e,i)=>smooths((e-.12)/.10)),g2=[];let q=0;for(let i=0;i<N;i++){q+=(ga[i]-q)*(ga[i]>q?.5:.06);g2.push(q)}
 s+=`<path d="${shape(i=>Math.max(env[i]+nz[i]*.5,nz[i]))}" fill="#8d8b96" fill-opacity=".30"/>`;
 s+=`<path d="${shape(i=>Math.max(.004,env[i]*g2[i]))}" fill="${c}" fill-opacity=".3"/>`;[1,.8,.6,.4,.2].forEach((k,j)=>{for(const e of[-1,1]){const p=[];for(let i=0;i<N;i+=1)p.push([px(i),m+e*Math.max(.004,env[i]*g2[i])*H*k]);s+=P(pl(p),`stroke="${j?c:lit(c,.15)}" stroke-opacity="${j?n(.5-.08*j,2):1}" stroke-width="${j?1:1.5}" stroke-linejoin="round"`)}});
 s+=L(dx,m,dx+dw,m,'#fff',1,'stroke-opacity=".12"');for(const e of[-1,1])s+=L(dx+16,m+e*.165*H,dx+dw-68,m+e*.165*H,WH,1.8,'stroke-dasharray="1.5 6" stroke-linecap="round" stroke-opacity=".75"');
 s+='</g>'+R(dx+.5,y0+.5,dw-1,y1-y0-1,22,'none','stroke="#fff" stroke-opacity=".08"');
 o+=T(dx+24,y0+38,'De-Noise',21,TX,{w:600})+chip(dx+dw-416,y0+16,92,'Before',{})+chip(dx+dw-316,y0+16,80,'After',{on:1,c})+chip(dx+dw-228,y0+16,206,'Show what is removed',{})+R(dx+dw-66,m-.165*H-12,52,24,12,'#1c1b20',`stroke="${WH}" stroke-width="1.5"`)+T(dx+dw-40,m-.165*H+5,'\u221248',13.500,TX,{a:'middle',w:600});
 [[.352,'\u221218 dB'],[.722,'\u221218 dB']].forEach(([u,t])=>{const X=dx+16+(dw-84)*u;o+=T(X,m+66,t,14.5,lit(c,.25),{a:'middle',w:600,x:halo})});
 // list
 o+=panel(x,y0,w,872);o+=source(x+16,y0+16,w-32,0,c,{h:50,s:15.5});const ry=i=>y0+116+i*68;
 o+=L(x+46,y0+74,x+46,ry(9)+52,c,1.8,'stroke-opacity=".6"')+[-4,4].map(e=>L(x+46+e,y0+80,x+46+e,ry(9)+46,c,1,'stroke-opacity=".22"')).join('');
 M.forEach((m,i)=>{const sel=i===0,lift=m.k==='delay',Y=ry(i),X=lift?x+21:x;if(lift)o+=R(x+12.5,Y-29.5,w-25,59,17,'#131216',`fill-opacity=".8" stroke="${c}" stroke-opacity=".4" stroke-dasharray="3 7" stroke-linecap="round"`);const Yy=lift?Y-14:Y;
  if(sel||lift)o+=R(X+12,Yy-30,w-24,60,17,lift?'#25232a':c,lift?`stroke="${c}" stroke-opacity=".65" filter="url(#ns)"`:`fill-opacity=".14" stroke="${c}" stroke-opacity=".6"`);
  o+=C(X+46,Yy,21,'#1c1b20',`stroke="${sel?lit(c,.1):m.on?c:'#55535c'}" stroke-opacity="${sel?1:.6}" stroke-width="${sel?2:1.4}"`)+mi(m.k,X+46,Yy,m.on?(sel?WH:LB):'#75737d',.85,1.7)+T(X+82,Yy-2,m.t,15.5,m.on?TX:FT,{w:600})+R(X+82,Yy+11,132,3,1.5,'#fff','fill-opacity=".1"')+(m.on?R(X+82,Yy+11,132*m.f,3,1.5,c):'')+(m.on?vu(X+276,Yy+5,m.v,m.u,14.5,{a:'end'}):T(X+276,Yy+5,'Off',14.5,FT,{a:'end',w:600}))+tsw(X+290,Yy-8,m.on,c,.8)+grab(X+w-24,Yy,lift?LB:'#5d5b65')});
 o+=R(x+16.5,y0+ 812,w-33,44,14,'#000',`fill-opacity=".14" stroke="#fff" stroke-opacity=".16"`)+ic('plus',x+w/2-50,y0+834,LB,.95)+T(x+w/2-33,y0+839,'Add an effect',15,LB,{w:600});
 // controls
 const py=654,ph=302;o+=panel(dx,py,dw,ph)+dial(dx+168,py+152,92,.6,.72,c,'60','%',{live:'\u221218 dB'});
 o+=[['Threshold','-48','dB',.42],['Depth','18','dB',.55],['Release','180','ms',.46]].map(([l,v,u,f],i)=>kn(dx+376+i*116,py+100,40,f,c,v,l,{d:30})).join('');
 o+=sw(dx+340,py+216,1,c)+T(dx+390,py+231,'Hum',15,LB,{w:600})+pill(dx+440,py+208,100,'60 Hz')+sw(dx+566,py+216,1,c)+T(dx+616,py+231,'Hiss',15,LB,{w:600});
 o+=vline(dx+696,py+24,py+ph-24)+T(dx+722,py+42,'Learned noise',15.5,TX,{w:600})+chip(dx+dw-112-168,py+20,92,'Learn',{on:1,c});
 const lx=dx+722,lw=230,ly=py+68,lh=196;o+=R(lx,ly,lw+32,lh,14,'#0a090c','fill-opacity=".55"');const nr=rng(5);for(let i=0;i<40;i++){const u=i/39,v=.28+.16*Math.sin(u*4)+.1*nr()+(i===6?.5:i===12?.34:i===18?.2:0);o+=L(lx+14+i*6.1,ly+lh-14,lx+14+i*6.1,ly+lh-14-v*lh*.8,i===6||i===12||i===18?lit(c,.1):'#75737d',2.8,'stroke-linecap="round"')}
 o+=vline(dx+1008,py+24,py+ph-24)+T(dx+1030,py+42,'Output',15.5,TX,{w:600})+kn(dx+1072,py+116,38,.5,WW,'0.0','',{bi:1})+meter(dx+1128,py+66,196,.7)+T(dx+1030,py+206,'Limiter',14.5,LB,{w:600})+sw(dx+1030,py+220,1,WW);
 return{d:b.shadow('ns',5,8,.65),s,o}}
