import * as b from './base.mjs';
const {n,clamp,lerp,smooth,pol,arc,P,Arc,C,R,L,T,lg,ic,rng,resp,hx,TX,DM,FT,LB,WH,WW,PU,AM,BL,VI,ST,M,by,pl,back,halo,tri,lit,dk,mk,face,val,field,sw,seg,pill,meter,run,gauss,smooths,box,bodyD,bodyPts,mi,grab,pluck,gs,spec,pic,screen,tsw,cap,vu,chip,source,kn,dial,under,tuner,strip,ik,panel,vline}=b;
const X0=f=>1600*Math.log(f/20)/Math.log(1000);
// the strip of Cards; op.src draws another source part
export function stripA(op={}){const c=WW,q=PU;let o='';
 o+=strip([192,640,905,1150,1419])+T(26,94,'Input',14,DM,{w:600})+meter(26,108,76,.6)+ik(113,134,c);
 if(op.src)o+=op.src();else [['jack','Plugged In'],['mic','Mic\u2019d Up']].forEach(([i,t],j)=>{const x=312+j*206,on=j===0;o+=mi(i,x,121,on?TX:'#7d7b85',1.75,2.2)+T(x,160,t,16,on?TX:FT,{a:'middle',w:600})+(on?under(x,180,78,c):'')});
 o+=T(665,94,'Guitar',14,DM,{w:600})+pill(665,109,216,'Dreadnought')+pill(665,152,104,'Steel')+pill(777,152,104,'Strum');
 o+=T(930,94,'Tuner',14,DM,{w:600})+tuner(930,122,196,'E2',4,q);
 o+=T(1175,94,'Limiter',14,DM,{w:600})+sw(1356,79,1,c)+ik(1242,134,c,1,'\u22120.5 dB')+R(1362,112,8,72,4,'#000','fill-opacity=".5"')+R(1362,112,8,9,4,q)+[['0',122],['3',137],['6',152],['12',182]].map(([t,y])=>T(1383,y,t,13,FT,{a:'middle'})).join('');
 o+=T(1437,94,'Output',14,DM,{w:600})+ik(1486,134,c)+meter(1556,108,76,.7);
 return o}
// ===================== 1  cards, the sibling of ST Vox
const EB=[{k:'lc',f:78,q:.8,g:0},{k:'bell',f:165,q:1.1,g:-4.5},{k:'bell',f:430,q:1.2,g:-1.8},{k:'bell',f:2700,q:1.0,g:3.4},{k:'hs',f:9800,q:.7,g:3.6}];
export function cards(op={}){const c=WW,q=PU;let s='',o='';
 // display: spectrum and EQ
 const y0=440,G=15,X=X0,F=x=>20*1000**(x/1600),Y=d=>y0-d*G,tot=f=>EB.reduce((a,e)=>a+resp(e,f),0);
 s+=R(0,201,1600,475,0,'url(#ds)')+[50,100,200,500,1000,2000,5000,10000].map(f=>L(X(f),232,X(f),676,'#fff',1,'stroke-opacity=".035"')+T(X(f),224,f>=1000?f/1000+'k':f,13,FT,{a:'middle'})).join('')+[-12,-6,6,12].map(d=>L(0,Y(d),1600,Y(d),'#fff',1,'stroke-opacity=".035"')+(d>-12?T(1580,Y(d)+4.5,(d>0?'+':'\u2212')+Math.abs(d),13,FT,{a:'end'}):'')).join('')+L(0,y0,1600,y0,'#fff',1,'stroke-opacity=".1"');
 const gain=u=>Math.pow(10,tot(20*1000**u)/60);
 s+=`<g clip-path="url(#disp)">`+spec('s1',0,1600,250,676,{pre:1,f:gain,k:7,bot:690})+'</g>';
 const line=e=>run(0,1600,u=>clamp(Y(e(20*1000**u)),206,672),400),all=line(tot);
 const sb=EB[3],one=line(f=>resp(sb,f));s+=`<g mask="url(#mb)">`;s+=`<path d="${smooth(one)}L1600 ${y0}L0 ${y0}Z" fill="${q}" fill-opacity=".2"/>`+[.25,.5,.75].map(k=>P(smooth(one.map(z=>[z[0],lerp(y0,z[1],k)])),`stroke="${q}" stroke-opacity=".4"`)).join('')+P(smooth(one),`stroke="${q}" stroke-opacity=".85" stroke-width="1.4"`)+'</g>';
 s+=P(smooth(all),`stroke="${c}" stroke-width="9" stroke-opacity=".2" filter="url(#gl)"`)+P(smooth(all),`stroke="${lit(c,.2)}" stroke-width="2.7"`);
 EB.forEach((e,i)=>{const x=X(e.f),y=Y(tot(e.f)),on=i===3;s+=(on?C(x,y,17,q,'fill-opacity=".3"'):'')+C(x,y,on?9:7,on?q:'#19181c',`stroke="${on?WH:lit(c,.1)}" stroke-width="2"`)});
 o+=stripA(op);
 // cards
 const y1=690,h=254,w=126,W=352,g=8;let x=21;M.forEach((m,i)=>{const sel=m.k==='eq',ww=sel?W:w,lift=m.k==='chorus'&&!op.flat;
  const card=(x,y)=>{let z=box(x,y,ww,h,18,sel||lift?c:0);z+=T(x+12,y+30,m.t,sel?15.5:13.8,TX,{w:600})+(sel?sw(x+ww-50,y+15,m.on,c):tsw(x+ww-37,y+17,m.on,c,.68));
   if(sel){z+=chip(x+52,y+12,104,'Band 4',{menu:1,h:30});[['Frequency','2.70','kHz',.7],['Gain','+3.4','dB',.62,1],['Q','1.00','',.42],['Scale','100','%',.5]].forEach(([l,v,u,f,bi],j)=>z+=field(x+14+(j%2)*166,y+96+Math.floor(j/2)*92,158,l,v,u,f,c,{bi}));
    return z}
   const dim=m.on?1:.5;return z+`<g opacity="${dim}">${screen(m.k,x+10,y+48,ww-20,112,c,q,12)}${field(x+10,y+188,ww-20,m.l,m.v,m.u,m.f,c)}</g>`};
  if(lift){o+=R(x+.5,y1+.5,ww-1,h-1,18,'#000',`fill-opacity=".25" stroke="${c}" stroke-opacity=".35" stroke-dasharray="3 6" stroke-linecap="round"`);const lx=x+12,ly=y1-52;M.liftCard=()=>R(lx,ly,ww,h,18,'#1d1c21','filter="url(#sh)"')+card(lx,ly)+grab(lx+ww/2,ly+10,LB)}
  else o+=card(x,y1);x+=ww+g});
 return{d:lg('mbg',[[0,'#000'],[.3,'#fff'],[.75,'#fff'],[1,'#000']],`${X(700)} 0 ${X(11000)} 0`,1)+`<mask id="mb" maskUnits="userSpaceOnUse" x="0" y="0" width="1600" height="1018"><rect x="${n(X(700))}" y="200" width="${n(X(11000)-X(700))}" height="480" fill="url(#mbg)"/></mask>`,s,o:o+(op.flat?'':M.liftCard())}}

// ===================== 2  six strings: the chain sits on the strings
export function strings(){const c=AM,y=316;let s='',o='';const NX=i=>262+i*126,r=44;
 // six strings, changed by every module they pass
 const ws=x=>smooths((x-NX(6))/70),wc=x=>smooths((x-NX(7))/70)*0,wd=x=>smooths((x-NX(8))/60),wr=x=>smooths((x-NX(9))/70),wn=x=>1-smooths((x-NX(0)+30)/40),wb=x=>smooths((x-NX(2))/60),wsa=x=>smooths((x-NX(5))/60);
 const rr=rng(12),nz=Array.from({length:1000},()=>rr()-.5);
 const seg0=(x)=>{const k=(x-NX(0))/126;return k<0?clamp((x-196)/(NX(0)-196),0,1):k>9?clamp((x-NX(9))/170,0,1):k-Math.floor(k)};
 for(let j=0;j<6;j++){const e=j-2.5,wd0=[3.2,2.8,2.3,1.9,1.5,1.2][j];const base=x=>y+e*(25+13*ws(x)+10*wr(x));
  const amp=x=>Math.sin(Math.PI*seg0(x))*(9+3.5*wb(x)-j*.8);
  for(let k=-3;k<=3;k++){const pts=[];for(let x=196;x<=1552;x+=4){const ph=x*.05+j*1.3;pts.push([x,base(x)+k/3*amp(x)*Math.cos((x-196)*.012+k*.5+j)+wn(x)*nz[(x/4+j*97)|0]*9])}
   s+=P(pl(pts),`stroke="${k?c:lit(c,.45)}" stroke-opacity="${k?n(.42-.09*Math.abs(k),2):.95}" stroke-width="${k?1:wd0}" stroke-linejoin="round"`)}
  // echoes and the haze of the reverb
  for(let k=1;k<=3;k++){const p=[];for(let x=NX(8);x<=1552;x+=5)p.push([x,base(x)+e*5*k*wd(x)]);s+=P(pl(p),`stroke="${c}" stroke-opacity="${n(.34-.09*k,2)}" stroke-width="1.2"`)}
  for(let k=1;k<=5;k++){const p=[];for(let x=NX(9);x<=1552;x+=5)p.push([x,base(x)+(e*9+(e<0?-1:1)*4)*k*.55*wr(x)+Math.sin(x*.05+k+j)*2*wr(x)]);s+=P(pl(p),`stroke="${c}" stroke-opacity="${n(.26-.04*k,2)}"`)}}
 s=`<g mask="url(#mS)"><g filter="url(#gl)" opacity=".35">${s}</g>${s}</g>`;
 const d=lg('mg',[[0,'#fff'],[.93,'#fff'],[1,'#000']],'196 0 1556 0',1)+`<mask id="mS" maskUnits="userSpaceOnUse" x="0" y="0" width="1600" height="1018"><rect x="190" y="66" width="1370" height="640" fill="url(#mg)"/></mask>`+b.shadow('ns',5,8,.65);
 // source on the left
 o+=panel(24,178,172,276);[['jack','Plugged In'],['mic','Mic\u2019d Up']].forEach(([i,t],j)=>{const Y=190+j*128,on=j===1;o+=(on?R(34,Y,152,122,18,dk(c,.74),`stroke="${c}" stroke-opacity=".6"`):'')+mi(i,110,Y+46,on?lit(c,.3):DM,1.8,2.2)+T(110,Y+96,t,15.5,on?TX:DM,{a:'middle',w:600})});
 o+=T(110,148,'Source',14,DM,{a:'middle',w:600});
 // nodes
 M.forEach((m,i)=>{const x=NX(i),sel=m.k==='comp',lift=m.k==='squeak',Y=lift?y-128:y,a=m.on?1:.55;
  if(lift)o+=C(x,y,r-4,'#141317',`fill-opacity=".85" stroke="${c}" stroke-opacity=".5" stroke-width="1.4" stroke-dasharray="3 6" stroke-linecap="round"`)+L(x,Y+r+12,x,y-r-6,c,1.6,'stroke-opacity=".5" stroke-dasharray="1 7" stroke-linecap="round"');
  o+=(sel?C(x,Y,r+9,c,'fill-opacity=".16"')+C(x,Y,r+9,'none',`stroke="${c}" stroke-opacity=".55" stroke-width="1.3"`):'')+C(x,Y,r,'#17161a','filter="url(#ns)"')+`<g opacity="${a}">`+face(x,Y,r)+Arc(x,Y,r-6.500,-140,-140+280*m.f,c,3.6)+mi(m.k,x,Y-3,m.on?TX:DM,1.15,2)+'</g>';
  const ty=502;o+=T(x,ty,m.t,15,m.on?TX:FT,{a:'middle',w:600})+T(x,ty+22,m.on?`${m.v} ${m.u}`:'Off',14,FT,{a:'middle',w:500})});
 o+=T(1546,502,'Out',15,LB,{a:'middle',w:600})+meter(1537,238,156,.66);
 // island
 const px=230,pw=1140,py=648,ph=292,cx=800;o+=P(`M${NX(4)} ${532}C${NX(4)} 590 ${NX(4)} 590 ${NX(4)} 640`,`stroke="${c}" stroke-width="1.6" stroke-opacity=".7" stroke-dasharray="1 7" stroke-linecap="round"`)+panel(px,py,pw,ph);
 o+=chip(px+22,py+20,44,'',{icon:'power',ic:1,on:1,c})+chip(px+76,py+20,158,'Compress',{menu:1})+chip(px+244,py+20,130,'Smooth',{menu:1})+chip(px+pw-206,py+20,96,'Auto',{on:1,c})+chip(px+pw-100,py+20,78,'Solo',{});
 [['Ratio','3:1',.32],['Attack','18',.4],['Release','140',.5]].forEach(([l,t,v],i)=>o+=kn(px+82+i*122,py+166,40,v,c,t,l,{d:32}));
 [['Pick','+2',.6,1],['Make-Up','Auto',.5,1],['Mix','80',.8]].forEach(([l,t,v,bi],i)=>o+=kn(px+pw-326+i*122,py+166,40,v,c,t,l,{d:32,bi}));
 o+=dial(cx,py+122,102,.4,.3,c,'40','%',{live:'\u22124.2 dB'});
 return{d,s,o}}

// ===================== 3  the wheel: effects around one dial, clockwise
export function wheel(){const cx=800,cy=540,c=VI;let s='',o='';const a0=27,st=30.6,R0=214,R1=318;
 for(let k=0;k<16;k++)s+=C(cx,cy,150+k*34,'none',`stroke="#fff" stroke-opacity="${n(.06-.0028*k,3)}"`);
 const sect=(r0,r1,a,z)=>`M${pol(cx,cy,r0,a).map(v=>n(v,2)).join(' ')}L${pol(cx,cy,r1,a).map(v=>n(v,2)).join(' ')}A${r1} ${r1} 0 0 1 ${pol(cx,cy,r1,z).map(v=>n(v,2)).join(' ')}L${pol(cx,cy,r0,z).map(v=>n(v,2)).join(' ')}A${r0} ${r0} 0 0 0 ${pol(cx,cy,r0,a).map(v=>n(v,2)).join(' ')}Z`;
 o+=C(cx,cy+8,R1+20,'#000','fill-opacity=".5" filter="url(#gb)"')+C(cx,cy,R1+16,'#111014','stroke="#fff" stroke-opacity=".07"');
 M.forEach((m,i)=>{const a=a0+i*st+.9,z=a0+(i+1)*st-.9,k=ST[m.g],sel=m.k==='reverb',e=sel?16:0,mid=(a+z)/2,al=m.on?1:.45;
  o+=`<path d="${sect(R0,R1+e,a,z)}" fill="${sel?dk(k,.66):'#1f1e23'}" stroke="${sel?k:'#fff'}" stroke-opacity="${sel?.8:.1}" stroke-width="1.2" stroke-linejoin="round"/>`;
  // the amount: threads that fill the part from the inside
  const NN=13;for(let j=0;j<NN;j++){const u=(j+.5)/NN,r=R0+7+(R1+e-R0-14)*u,on=u<=m.f;o+=P(arc(cx,cy,r,a+1.6,z-1.6),`stroke="${on?k:'#fff'}" stroke-opacity="${on?n((.9-.35*u)*al,2):.05}" stroke-width="${on?2:1.2}" stroke-linecap="round"`)}
  const[ix,iy]=pol(cx,cy,R0+56+e/2,mid);o+=C(ix,iy,25,'#17161a','fill-opacity=".86"')+mi(m.k,ix,iy,m.on?TX:DM,1.2,2);
  const[lx,ly]=pol(cx,cy,R1+34+e*.6,mid),an=Math.abs(Math.sin(mid*Math.PI/180))<.3?'middle':mid<180?'start':'end';o+=T(lx,ly+2,m.t,16,m.on?TX:FT,{a:an,w:600})+T(lx,ly+22,m.on?`${m.v} ${m.u}`:'Off',14,m.on?lit(k,.15):FT,{a:an,w:600})});
 // in and out
 const p1=pol(cx,cy,(R0+R1)/2,15.5),p2=pol(cx,cy,(R0+R1)/2,-15.5);
 o+=T(...p1.map((v,i)=>v+(i?5:0)),'In',15,LB,{a:'middle',w:600,x:halo})+T(...p2.map((v,i)=>v+(i?5:0)),'Out',15,LB,{a:'middle',w:600,x:halo})+[[9.5,20],[-24.5,-20]].map(([,a])=>{const[x,y]=pol(cx,cy,266,a+(a>0?3.4:-4));return`<path transform="translate(${n(x)} ${n(y)}) rotate(${n(a)})" d="M-3.5-6l6 6-6 6" fill="none" stroke="${DM}" stroke-width="1.9" stroke-linecap="round" stroke-linejoin="round"/>`}).join('');
 o+=source(cx-160,118,320,0,AM,{h:52,s:16});
 o+=dial(cx,cy,126,.28,.44,c,'28','%',{ring:54,live:'1.8 s'})+T(cx,cy-52,'Reverb',17,LB,{a:'middle',w:600});
 // left: in and out
 const lx=26,w=300;o+=panel(lx,176,w,700);let y=212;o+=T(lx+22,y,'Guitar',16.5,TX,{w:600})+pill(lx+20,y+18,w-40,'Dreadnought')+pill(lx+20,y+64,124,'Steel')+pill(lx+156,y+64,124,'Strum');y=354;o+=L(lx+20,y-22,lx+w-20,y-22,'#fff',1,'stroke-opacity=".08"')+T(lx+22,y+10,'Tuner',16.5,TX,{w:600})+tuner(lx+22,y+44,w-44,'E2',4,AM);
 y=500;o+=L(lx+20,y-22,lx+w-20,y-22,'#fff',1,'stroke-opacity=".08"')+T(lx+22,y+10,'Input',16.5,TX,{w:600})+T(lx+170,y+10,'Output',16.5,TX,{w:600})+kn(lx+64,y+74,36,.5,WW,'0.0','',{bi:1})+meter(lx+116,y+36,76,.6)+kn(lx+212,y+74,36,.5,WW,'0.0','',{bi:1})+meter(lx+262,y+36,76,.7);
 y=676;o+=L(lx+20,y-22,lx+w-20,y-22,'#fff',1,'stroke-opacity=".08"')+T(lx+22,y+10,'All effects',16.5,TX,{w:600})+[['Clean',BL,.5],['Tone',AM,.6],['Space',VI,.4]].map(([t,k,v],i)=>kn(lx+56+i*94,y+78,34,v,k,Math.round(v*100)+'',t,{d:28})).join('');
 // right: the chosen effect
 const rx=1274,R2=by.reverb;o+=panel(rx,176,w,700)+T(rx+22,212,'Reverb',16.5,TX,{w:600})+sw(rx+w-58,197,1,c)+seg(rx+20,232,w-40,['Hall','Plate','Room'],1,c,38)+screen('reverb',rx+20,286,w-40,168,WW,c)+T(rx+w-34,312,`1.80 <tspan fill="${FT}" font-weight="500">s</tspan>`,15,TX,{a:'end',w:600});
 [['Decay','1.80','s',.5],['Pre-Delay','24','ms',.3],['Size','55','%',.55],['Width','100','%',1],['Low Cut','180','Hz',.3],['High Cut','8.00','kHz',.75]].forEach(([l,v,u,f],i)=>o+=field(rx+20+(i%2)*134,488+Math.floor(i/2)*82,126,l,v,u,f,WW));
 o+=field(rx+20,734,260,'Duck while playing','35','%',.35,WW)+T(rx+w/2,838,'Drag a part to move it in the chain',14,FT,{a:'middle'});
 return{s,o}}
