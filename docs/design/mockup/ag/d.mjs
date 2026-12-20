// Cards with a plug / mic toggle and the Virtual Mics view
import * as b from './base.mjs';import {thread} from './b.mjs';import {stripA} from './a.mjs';
const {n,clamp,lerp,smooth,pol,arc,P,Arc,C,R,L,T,lg,resp,hx,TX,DM,FT,LB,WH,WW,PU,pl,halo,tri,lit,dk,field,sw,seg,run,box,bodyD,mi,tsw,panel}=b;
const w0=WW,q0=PU;
// ---- microphones: own line drawings, centred, about 84 high; c = line colour
const dome=(w,h,y,r)=>`M${-w} ${y+h}V${y+r}Q${-w} ${y} ${-w+r} ${y}H${w-r}Q${w} ${y} ${w} ${y+r}V${y+h}Z`;
const rows=(w,y0,y1,k,c)=>{let s='';for(let i=1;i<k;i++){const y=lerp(y0,y1,i/k);s+=L(-w,y,w,y,c,1,'stroke-opacity=".5"')}return s};
const cols=(w,y0,y1,k,c)=>{let s='';for(let i=1;i<k;i++){const x=lerp(-w,w,i/k);s+=L(x,y0,x,y1,c,1,'stroke-opacity=".5"')}return s};
const SH={
 s84:(c,S)=>P('M-6-40H6Q8-40 8-38V34Q8 36 6 36H-6Q-8 36-8 34V-38Q-8-40-6-40Z',S)+rows(8,-38,-26,4,c)+L(-8,-24,8,-24,c,1.6)+L(-8,-18,8,-18,c,1,'stroke-opacity=".5"')+P('M-4.500 36V42H4.500V36',S),
 s451:(c,S)=>P('M-9-41H9V-24H-9Z',S+' stroke-linejoin="round"')+cols(9,-41,-24,6,c)+P('M-9-24L-6.500-18V36H6.500V-18L9-24',S)+L(-6.5,-8,6.5,-8,c,1,'stroke-opacity=".5"')+P('M-4 36V42H4V36',S),
 s81:(c,S)=>P('M-7.500-41H7.500V-33H-7.500Z',S)+rows(7.5,-41,-33,3,c)+P('M-7.500-33V-27M7.500-33V-27',S)+P('M-9-27H9V34Q9 36 7 36H-7Q-9 36-9 34Z',S)+[-4,0,4].map(x=>L(x,-22,x,-12,c,1.3,'stroke-opacity=".6" stroke-linecap="round"')).join('')+P('M-5 36V42H5V36',S),
 l87:(c,S)=>P('M-14-41H14Q17-41 17.500-38L19-8H-19L-17.500-38Q-17-41-14-41Z',S)+rows(17,-41,-9,8,c)+cols(16,-41,-9,7,c)+P('M-17-8L-15 34Q-15 37-12 37H12Q15 37 15 34L17-8',S)+L(-16.6,-2,16.6,-2,c,1,'stroke-opacity=".5"')+P('M-5 37V42H5V37',S)+C(0,10,2.2,c),
 l414:(c,S)=>P('M-17-41H17L21-36V-4H-21V-36Z',S+' stroke-linejoin="round"')+rows(20,-41,-4,9,c)+P('M-21-4V32L-17 37H17L21 32V-4',S+' stroke-linejoin="round"')+[-9,0,9].map(x=>C(x,8,1.9,c)).join('')+P('M-5 37V42H5V37',S),
 t67:(c,S)=>P(dome(16,33,-41,13),S)+cols(15,-39,-8,8,c)+L(-16,-25,16,-25,c,1,'stroke-opacity=".5"')+R(-17.5,-8,35,5,2,'none',S)+P('M-16-3L-10 35Q-9.500 38-7 38H7Q9.500 38 10 35L16-3',S)+P('M-4 38V42H4V38',S),
 r121:(c,S)=>P('M-9-41H9Q11-41 11-39V36Q11 38 9 38H-9Q-11 38-11 36V-39Q-11-41-9-41Z',S)+R(-6.5,-34,13,38,6.5,'none',`stroke="${c}" stroke-width="1.2" stroke-opacity=".8"`)+[-2.6,0,2.6].map(x=>L(x,-28,x,-2,c,1,'stroke-opacity=".55"')).join('')+L(-11,12,11,12,c,1.5)+P('M-4 38V42H4V38',S),
 d57:(c,S)=>P('M-10-41H10Q13-41 13-38V-24H-13V-38Q-13-41-10-41Z',S)+cols(12,-41,-31,8,c)+L(-13,-31,13,-31,c,1.4)+P('M-13-24L-11-14L-8 34Q-8 37-5.500 37H5.500Q8 37 8 34L11-14L13-24',S)+L(-11,-14,11,-14,c,1,'stroke-opacity=".5"')+P('M-4 37V42H4V37',S)};
const shape=(k,x,y,c,s=1)=>`<g transform="translate(${n(x)} ${n(y)}) scale(${s})">${SH[k](c,`stroke="${c}" stroke-width="${n(1.7/s,2)}" stroke-linecap="round"`)}</g>`;
// name, sound, drawing, response
const B=(k,f,g,q=.8)=>({k,f,g,q});
export const MC=[
 {k:'s84',t:'Small 84',d:'Natural',e:[B('lc',32,0),B('bell',9500,2,.7)]},
 {k:'s451',t:'Small 451',d:'Crisp',e:[B('lc',48,0),B('hs',9000,4.6,.7)]},
 {k:'s81',t:'Small 81',d:'Even',e:[B('lc',26,0),B('hs',13000,-1.6)]},
 {k:'l87',t:'Large 87',d:'Full',e:[B('lc',30,0),B('bell',130,1.5,.6),B('bell',3200,-1.2,1),B('bell',9500,3,.9)]},
 {k:'l414',t:'Large 414',d:'Open',e:[B('lc',24,0),B('bell',4600,1.8,1.1),B('bell',12500,4,1)]},
 {k:'t67',t:'Tube 67',d:'Warm',e:[B('lc',30,0),B('bell',160,2.2,.6),B('bell',7000,1.4,.8),B('hs',13500,-3.5)]},
 {k:'r121',t:'Ribbon 121',d:'Smooth',e:[B('lc',28,0),B('bell',110,3,.6),B('bell',4200,1.4,1.2),B('hs',9500,-5.5,.7)]},
 {k:'d57',t:'Dynamic 57',d:'Punchy',e:[B('lc',95,0),B('bell',5600,5.5,1.1),B('hs',12500,-8,.7)]}];
const mc=k=>MC.find(m=>m.k===k);
const curve=(m,x,y,w,h,c,o={})=>{const mid=y+h*(o.mid??.5),g=o.g||h/20,f=u=>Math.max(y+3,mid-m.e.reduce((a,e)=>a+resp(e,22*900**u),o.add?o.add(u):0)*g),z=run(x,w,f,140).filter(p=>p[1]<y+h-3);return L(x,mid,x+w,mid,'#fff',1,'stroke-opacity=".1"')+`<path d="${pl(z)}L${n(x+w)} ${mid}H${n(z[0][0])}Z" fill="${c}" fill-opacity=".16"/>`+P(pl(z),`stroke="${lit(c,.12)}" stroke-width="${o.w||1.9}" stroke-linejoin="round"`)};
// ---- a quarter-inch plug, small: grip, collar, shaft, tip (28 long)
export const plug=(x,y,c)=>`<g transform="translate(${n(x)} ${n(y)})"><rect x="-13.500" y="-4.800" width="12" height="9.600" rx="2.600" fill="${c}" fill-opacity=".22" stroke="${c}" stroke-width="1.500"/><rect x="-1" y="-3.600" width="2.200" height="7.200" rx=".6" fill="${c}"/><rect x="1.200" y="-1.900" width="5.800" height="3.800" fill="${c}"/><path d="M8.100-1.900H9.200C9.700-1.200 10.200-1.200 10.700-1.900C11.700-3.200 13.700-1.900 15.200 0C13.700 1.900 11.700 3.200 10.700 1.900C10.200 1.200 9.700 1.200 9.200 1.900H8.100Z" fill="${c}"/></g>`;
// ---- source: the toggle at the left (cable above, microphone below), the Virtual Mics card beside it
const SRC=(on,open)=>()=>{const c=w0,q=q0,a=on===0,tx=215,ty=112,th=46;
 let o=R(tx,ty,20,th,10,'#0a090c','fill-opacity=".7"')+R(tx+.5,ty+.5,19,th-1,9.5,c,`fill-opacity=".12" stroke="${c}" stroke-opacity=".6" stroke-width="1.2"`)+C(tx+10,a?ty+10:ty+th-10,6.6,WH,'filter="url(#kn1)"')+plug(258,122.5,a?TX:'#75737d')+mi('mic',258,148.5,a?'#75737d':TX,.82,1.6);
 const x=290,w=334,y=83,h=104,e=m=>{const[k,t,u,i]=m,X=x+11+i*149;return R(X,y+38,142,55,11,'#0a090c','fill-opacity=".55"')+R(X+.5,y+38.5,141,54,11,'none','stroke="#fff" stroke-opacity=".07"')+shape(k,X+19,y+65.5,lit(c,.1),.5)+T(X+38,y+62,t,13.8,TX,{w:600})+T(X+38,y+80,u,12.8,DM,{w:500})};
 const z=R(x,y,w,h,18,'#0c0b0e','fill-opacity=".45"')+R(x,y,w,h,18,open?dk(q,.74):'url(#gt)',open?'fill-opacity=".9"':'')+R(x+.5,y+.5,w-1,h-1,18,'none',`stroke="${open?q:'url(#ge)'}" stroke-width="1.2" ${open?'stroke-opacity=".8"':''}`)+T(x+14,y+25,'Virtual Mics',15,TX,{w:600})+tsw(x+w-44,y+12,1,open?q:c,.8)+e(['s84','Small 84','Strings',0])+e(['r121','Ribbon 121','Body',1])
  +P(open?`M${x+w-21} ${y+68}l5-5 5 5`:`M${x+w-18.5} ${y+60}l5.5 5.5-5.5 5.5`,`stroke="${open?WH:LB}" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"`);
 return o+(a?z:`<g opacity=".34">${z}</g>`)};
const kn1=b.shadow('kn1',1,2,.6);
const link=(to,label,x,y,w,h,r=18)=>`<a href="${to}.dc.html" aria-label="${label}" style="position: absolute; left: ${n(x)}px; top: ${n(y)}px; width: ${n(w)}px; height: ${n(h)}px; border-radius: ${r}px; display: block"></a>`;
const tog=(to,t)=>link(to,t,207,104,74,62),btn=(to,t)=>link(to,t,290,83,334,104,18);
// ---- the Virtual Mics view; sel 0 = strings microphone, 1 = body microphone
export const virtual=sel=>()=>{const c=w0,q=q0,len=672,cx=404,cy=480,ux=u=>cx+(u-.5)*len,sad=ux(.255),joint=ux(.992),SC=(joint-sad)/2**(-14/12),fr=k=>sad+SC*2**(-k/12),end=1600;let s='',o='';
 const Sx=fr(12),Sy=cy-86,Bx=ux(.17),By=cy+128;
 s+=R(0,201,1600,558,0,'url(#ds)')+`<g clip-path="url(#vd)">`;
 const ks=[1,.93,.86,.79,.72,.65,.58,.51,.44,.37,.30,.23],g=(col,a0,wd)=>ks.map((k,i)=>P(bodyD(cx,cy,len,k,44),`stroke="${col}" stroke-width="${i?wd:wd+1}" stroke-opacity="${n(a0*(i?1-.045*i:1.6),3)}"`)).join('');
 s+=`<path d="${bodyD(cx,cy,len,1,44)}" fill="url(#bf)"/>`+g('#d9d7e0',.16,1.1);
 const cS=sel===0?lit(q,.1):c,cB=sel===1?lit(q,.1):c;
 s+=`<g mask="url(#mS)">${g(cS,sel===0?.95:.55,1.5)}</g><g mask="url(#mB)">${g(cB,sel===1?.95:.55,1.5)}</g>`;
 // sound hole, then neck with its board reaching over the body, then frets and bridge
 const hx0=ux(.665);s+=C(hx0,cy,50,'#0b0a0d',`stroke="#d9d7e0" stroke-opacity=".4" stroke-width="1.4"`)+[56,61,69].map((r,i)=>C(hx0,cy,r,'none',`stroke="${i===1?c:'#d9d7e0'}" stroke-opacity="${[.22,.42,.15][i]}" stroke-width="1.2"`)).join('');
 const nb=fr(20)-8,half=x=>lerp(30,24,(x-nb)/(end-nb));
 s+=`<path d="M${n(nb+6)} ${n(cy-half(nb))}L${end} ${cy-24}V${cy+24}L${n(nb+6)} ${n(cy+half(nb))}Q${n(nb)} ${n(cy+half(nb))} ${n(nb)} ${n(cy+half(nb)-6)}V${n(cy-half(nb)+6)}Q${n(nb)} ${n(cy-half(nb))} ${n(nb+6)} ${n(cy-half(nb))}Z" fill="#17161a" fill-opacity=".95" stroke="#fff" stroke-opacity=".15"/>`;
 for(let k=20;k>=1;k--){const x=fr(k);if(x<1600)s+=L(x,cy-half(x)+1,x,cy+half(x)-1,'#fff',1.3,`stroke-opacity="${k===12?.3:.15}"`)}
 const mid=k=>(fr(k)+fr(k-1))/2;[15,9,7,5,3].forEach(k=>{s+=C(mid(k),cy,3.6,'#fff','fill-opacity=".2"')});s+=[-13,13].map(d=>C(mid(12),cy+d,3.6,'#fff','fill-opacity=".28"')).join('');
 s+=R(sad-13,cy-70,26,140,10,'#1c1b20','stroke="#fff" stroke-opacity=".18"');
 for(let j=0;j<6;j++){const y=cy+(j-2.5)*12.4,y2=cy+(j-2.5)*7.6;for(let k=-1;k<=1;k++){const p=[];for(let i=0;i<=90;i++){const u=i/90;p.push([lerp(sad,end,u),lerp(y,y2,u)+k*3.4*Math.sin(Math.PI*Math.min(1,u*1.3))*Math.cos(u*17+j*1.4)])}s+=P(pl(p),`stroke="${k?(sel?c:q):'#f0e9df'}" stroke-opacity="${k?.3:.85}" stroke-width="${k?1:[2.3,2,1.7,1.4,1.2,1][j]}"`)}}
 s+='</g>'+L(0,758.5,1600,758.5,'#fff',1,'stroke-opacity=".06"');
 const rad=(id,x,y,r,a)=>`<radialGradient id="r${id}" gradientUnits="userSpaceOnUse" cx="${n(x)}" cy="${n(y)}" r="${r}"><stop offset="0" stop-color="#fff" stop-opacity="${a}"/><stop offset="1" stop-color="#fff" stop-opacity="0"/></radialGradient><mask id="m${id}" maskUnits="userSpaceOnUse" x="0" y="0" width="1600" height="1018"><rect width="1600" height="1018" fill="url(#r${id})"/></mask>`;
 const d=kn1+b.shadow('ns',5,8,.65)+lg('bf',[[0,'#34323a',.32],[1,'#1c1b20',.2]],`${ux(0)} 0 ${ux(1)} 0`,1)+rad('S',Sx-30,Sy+60,sel?230:300,1)+rad('B',Bx,By,sel?300:230,1)+`<clipPath id="vd"><rect x="0" y="201" width="1600" height="558"/></clipPath>`;
 // the two microphones, to be dragged anywhere
 const mic=(x,y,al,on,t,m,u,tx,ty,an)=>{const k=on?q:c;let z='';for(let i=1;i<=4;i++)z+=P(arc(x,y,32+i*14,al-44,al+44),`stroke="${k}" stroke-width="1.6" stroke-linecap="round" stroke-opacity="${n((on?.85:.6)-.15*i+.1,2)}"`);z+=(on?C(x,y,40,k,'fill-opacity=".22"'):'')+C(x,y,31,'#1c1b20',`stroke="${on?lit(k,.1):c}" stroke-width="${on?2.3:1.5}" ${on?'':'stroke-opacity=".75"'} filter="url(#ns)"`)+shape(m,x,y,on?WH:c,.5);
  z+=R(x+tx-11,y+ty-19,u.length*7+22,48,13,'#141317','fill-opacity=".72"');return z+T(x+tx,y+ty,t,16,TX,{w:600,x:halo,a:an})+T(x+tx,y+ty+20,u,14,on?lit(k,.3):DM,{w:600,x:halo,a:an})};
 const bodyM=mic(Bx,By,38,sel===1,'Body','r121','Lower bout, 40 cm',56,14),strM=mic(Sx,Sy,186,sel===0,'Strings','s84','12th fret, 24 cm',56,-12);o+=sel?strM+bodyM:bodyM+strM;
 o+=stripA({src:SRC(0,1)});
 // back to the effects
 o+=R(24,220,112,38,19,'#26242b','fill-opacity=".94" stroke="#fff" stroke-opacity=".15"')+P('M46 233l-6 6 6 6',`stroke="${LB}" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"`)+T(58,244.3,'Effects',15,TX,{w:600});
 // settings of the chosen microphone
 const x=1250,w=326,y=217,m=sel?mc('r121'):mc('s84'),F=sel?[['Distance','40','cm',.58],['Angle','\u221210\u00b0','',.42,1],['Level','\u22123.0','dB',.62],['Pan','25L','',.375,1]]:[['Distance','24','cm',.36],['Angle','15\u00b0','',.6,1],['Level','0.0','dB',.75],['Pan','20R','',.6,1]];
 o+=panel(x,y,w,526)+seg(x+20,y+18,w-40,['Strings','Body'],sel,q,40);
 o+=T(x+21,y+90,m.t,18,TX,{w:600})+T(x+21+m.t.length*9.9+10,y+90,m.d,14,FT,{w:500})+sw(x+w-58,y+75,1,q)
  +R(x+20,y+106,w-40,96,14,'#0a090c','fill-opacity=".55"')+R(x+20.5,y+106.5,w-41,95,14,'none','stroke="#fff" stroke-opacity=".06"')+shape(m.k,x+50,y+154,lit(c,.1),.86)+`<g>${curve(m,x+84,y+112,w-118,84,q,{g:5,w:2.1,add:u=>(sel?1.2:2)*Math.exp(-(((u-.26)/.13)**2))})}</g>`;
 F.forEach(([l,v,u,f,bi],i)=>o+=field(x+20+(i%2)*147,y+230+Math.floor(i/2)*72,139,l,v,u,f,WW,{bi}));
 o+=L(x+20,y+370,x+w-20,y+370,'#fff',1,'stroke-opacity=".09"')+T(x+21,y+400,'Pickup',15,LB,{w:600})+T(x+w-21,y+400,'Mics',15,LB,{a:'end',w:600})+T(x+w/2,y+400,'68 %',15,TX,{a:'middle',w:600})+thread(x+21,y+428,w-42,.68,q);
 o+=L(x+20,y+456,x+w-20,y+456,'#fff',1,'stroke-opacity=".09"')+sw(x+21,y+480,1,c)+T(x+70,y+495,'Align phase',14.5,LB,{w:600})+T(x+w-21,y+495,'0.4 ms',14.5,FT,{a:'end',w:600});
 // microphones to choose from
 const W=185.75,h=172,y1=774;MC.forEach((m,i)=>{const X=21+i*(W+10),who=m.k==='s84'?0:m.k==='r121'?1:-1,on=who===sel,k=on?q:c;
  o+=box(X,y1,W,h,18,who>=0?k:0)+(on?R(X+1,y1+1,W-2,h-2,17,q,`fill-opacity=".10" stroke="${q}" stroke-opacity=".55"`):'')+T(X+15,y1+29,m.t,15,TX,{w:600})+T(X+15,y1+49,m.d,13.5,FT,{w:500});
  if(who>=0){const tw=who?50:62;o+=R(X+W-tw-11,y1+13,tw,23,11.5,k,'fill-opacity=".2"')+T(X+W-tw/2-11,y1+29,who?'Body':'Strings',13,on?lit(q,.45):c,{a:'middle',w:600})}
  o+=R(X+11,y1+62,W-22,h-73,12,'#0a090c','fill-opacity=".55"')+R(X+11.5,y1+62.5,W-23,h-74,12,'none','stroke="#fff" stroke-opacity=".06"')+shape(m.k,X+40,y1+112,lit(c,.1),.94)+curve(m,X+72,y1+70,W-92,h-89,q,{g:3.9})});
 return{d,s,o,links:btn('CardsPlugged','Close Virtual Mics')+link('CardsPlugged','Back to the effects',24,220,112,38,19)+tog('CardsMicd','Switch to Mic\u2019d Up')+(sel?link('CardsMics','Strings microphone',1270,235,143,40,20):link('CardsMicsBody','Body microphone',1413,235,143,40,20))}};

export {SRC,kn1,link,tog,btn,curve,shape,B};
