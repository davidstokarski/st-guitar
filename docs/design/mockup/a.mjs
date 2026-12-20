import {W,H,n,rng,clamp,lerp,bands,resp,total,axes,pts,line,smooth,area,spectrum,pol,arc,P,Arc,C,R,L,T,lg,rg,blur,shadow,ic,sg,kv} from './lib.mjs';
export const mark=(x,y,c,s=1)=>`<g transform="translate(${x} ${y}) scale(${s})" fill="none" stroke="${c}" stroke-width="2"><circle cx="-3" cy="-3" r="6.5"/><circle cx="3" cy="3" r="6.5"/></g>`;
export const brand=(x,y,c,t='#f2f2f5',d='#9a9aa4')=>mark(x,y,c)+T(x+20,y+5,`ST <tspan fill="${d}" font-weight="500">EQ</tspan>`,15,t,{w:700});
export const hx=(a,b,t)=>{const p=h=>[1,3,5].map(i=>parseInt(h.slice(i,i+2),16)),A=p(a),B=p(b);return'#'+A.map((v,i)=>Math.round(lerp(v,B[i],t)).toString(16).padStart(2,'0')).join('')};
export const freqGrad=(id,ax,pal,ops)=>`<linearGradient id="${id}" gradientUnits="userSpaceOnUse" x1="${ax.x0}" y1="0" x2="${ax.x1}" y2="0">${bands.map((b,i)=>`<stop offset="${n((ax.X(b.f)-ax.x0)/(ax.x1-ax.x0),3)}" stop-color="${pal[i]}" stop-opacity="${ops?ops[i]:1}"/>`).join('')}</linearGradient>`;
export const colAt=(ax,pal,x)=>{const xs=bands.map(b=>ax.X(b.f));if(x<=xs[0])return pal[0];for(let i=0;i<5;i++)if(x<=xs[i+1])return hx(pal[i],pal[i+1],(x-xs[i])/(xs[i+1]-xs[i]));return pal[5]};
export const FR=[50,100,200,500,1000,2000,5000,10000];
export const fl=f=>f>=1000?f/1000+'k':''+f;
const G='#8e8e99',F='#b9b9c3';

// ───────────────────────────────────────────── 1 Halo
export function halo(){
 const pal=['#7c8cff','#3fb8f5','#42e0c0','#b8a0ff','#ff6f91','#ffab7a'],ax=axes({y0:282,px:226}),s=bands[4],c=pal[4],nx=ax.X(s.f),ny=ax.Y(total(s.f));
 let d=rg('h-bg',[[0,c,.2],[1,c,0]])+lg('h-sp',[[0,'#ffffff',.2],[1,'#ffffff',.015]])+rg('h-disc',[[0,'#17171d'],[.75,'#0d0d11'],[1,'#121217']])+shadow('h-sh',18,26,.8)+blur('h-b',9)+lg('h-g',[[0,c],[1,'#ffb199']],'0 0 1 1')+lg('h-tie',[[0,c,.9],[1,c,.15]],`${nx} ${ny} ${nx} 390`,1);
 let b=R(0,0,W,H,0,'#050507')+`<ellipse cx="${n(nx)}" cy="${n(ny+40)}" rx="430" ry="330" fill="url(#h-bg)"/>`;
 // spectrum: one soft body
 const sp=spectrum(3),p=[],q=[];for(let x=0;x<=W;x+=5){p.push([x,752-sp(x/W)*330]);q.push([x,740-sp(x/W)*330-18*Math.sin(x/60)-8])}
 b+=P(area(q,H),'').replace('fill="none"','fill="#ffffff" fill-opacity=".035"')+P(area(p,H)).replace('fill="none"','fill="url(#h-sp)"')+P(line(p),'stroke="#fff" stroke-opacity=".38" stroke-width="1.2"');
 for(const g of[-9,-6,-3,3,6,9])b+=T(1276,ax.Y(g)+4,sg(g).replace('.0',''),11.5,'#85858f',{a:'end'});
 b+=L(0,ax.y0,W,ax.y0,'#fff',1,'stroke-opacity=".12"');
 bands.forEach((bd,i)=>{const t=pts(ax,f=>resp(bd,f)),ext=ax.Y(bd.k==='lc'?-10:bd.g);d+=lg('h-f'+i,[[0,pal[i],bd.sel?.62:.36],[1,pal[i],0]],`0 ${n(ext)} 0 ${ax.y0}`,1);b+=`<path d="${area(t,ax.y0)}" fill="url(#h-f${i})"/>`});
 b+=P(line(pts(ax,total)),'stroke="#fff" stroke-width="2.4" stroke-linejoin="round"');
 bands.forEach((bd,i)=>{if(bd.sel)return;const x=ax.X(bd.f),y=ax.Y(total(bd.f));b+=C(x,y,13,'#08080b',`stroke="${pal[i]}" stroke-opacity=".35" stroke-width="3"`)+Arc(x,y,13,0,bd.g/12*150||-60,pal[i],3)+C(x,y,3.5,pal[i])});
 // halo
 const cx=nx,cy=540;
 b+=L(nx,ny,nx+.01,392,'url(#h-tie)',2)+C(nx,ny,22,c,'fill-opacity=".25" filter="url(#h-b)"')+C(nx,ny,10,'#fff')+C(nx,ny,5.5,c);
 b+=C(cx,cy,156,'url(#h-disc)','filter="url(#h-sh)" stroke="#fff" stroke-opacity=".1"');
 const fa=(Math.log(s.f/16)/Math.log(1500))*300-150;
 for(let i=0;i<=75;i++){const a=-150+i*4,on=a<=fa,[x,y]=pol(cx,cy,i%5?134:130,a),[u,v]=pol(cx,cy,143,a);b+=L(x,y,u,v,on?c:'#4a4a55',i%5?1.4:2,on?'stroke-linecap="round"':'stroke-linecap="round" stroke-opacity=".8"')}
 {const[x,y]=pol(cx,cy,136,fa);b+=C(x,y,7,'#fff')}
 b+=Arc(cx,cy,112,-150,150,'#202028',9)+Arc(cx,cy,112,-150,-150+300*.46,hx(c,'#0d0d11',.42),9);{const[x,y]=pol(cx,cy,112,-12);b+=C(x,y,6.5,'#fff')}
 b+=Arc(cx,cy,84,-150,150,'#1b1b22',20)+Arc(cx,cy,84,0,62,'url(#h-g)',20)+Arc(cx,cy,84,62,22,'#fff',3,'stroke-dasharray=".1 7"');{const[x,y]=pol(cx,cy,84,62);b+=C(x,y,7,'#fff')}
 b+=T(cx,cy+8,'+6.4',42,'#fff',{a:'middle',w:500,ls:-1.5})+T(cx,cy-32,'Gain',12.5,F,{a:'middle'})+T(cx,cy+33,'Range \u22124.0',12.5,hx(c,'#ffffff',.35),{a:'middle'});
 b+=T(cx,cy+107,'Q 1.15',12.5,F,{a:'middle',w:600})+T(cx,cy+140,'3.20 kHz',15,'#fff',{a:'middle',w:600});
 // satellites
 const sat=(x,y,k,on)=>C(x,y,20,'#121217',`stroke="#fff" stroke-opacity=".1"`)+ic(k,x,y,on?c:'#c9c9d2',.95);
 const chip=(x,y,w,k,t)=>R(x-w,y-20,w,40,20,'#121217','stroke="#fff" stroke-opacity=".1"')+ic(k,x-w+23,y,c,.95)+T(x-w+40,y+5,t,14,'#f0f0f4',{w:600});
 b+=chip(cx-164,cy-38,94,'bell','Bell')+chip(cx-168,cy+10,108,'stereo','Stereo')+chip(cx-160,cy+58,118,'dyn','Dynamic');
 [['ear',-63],['split',-21],['power',21],['close',63]].forEach(([k,o],i)=>{const a=90+o*.5;const[x,y]=pol(cx,cy,188,a);b+=sat(x,y,k,k==='power')});
 b+=ic('left',cx-34,726,'#c9c9d2',.8)+T(cx,731,'5 of 6',13,F,{a:'middle'})+ic('right',cx+34,726,'#c9c9d2',.8);
 // chrome: floating, no bars
 b+=brand(38,38,c)+R(490,16,320,44,22,'#121217','stroke="#fff" stroke-opacity=".08"')+ic('left',514,38,F,.85)+T(650,43,'Vocal Presence',15,'#f2f2f5',{a:'middle',w:600})+ic('right',786,38,F,.85);
 b+=ic('undo',402,38,F)+ic('redo',438,38,'#6d6d78')+T(842,43,'A',14.5,'#fff',{w:700})+T(858,43,'B',14.5,'#777783',{w:600})+T(892,43,'Copy',14,F)+T(944,43,'Save',14,F)+ic('grid',1226,38,F)+ic('sliders',1262,38,F);
 b+=T(30,731,'Zero Latency',13.5,'#f0f0f4',{w:600})+kv(146,731,'Analyzer','Pre + Post',13.5,G,'#f0f0f4')+kv(308,731,'Character','Clean',13.5,G,'#f0f0f4')+kv(1276,731,'Out','0.0 dB',13.5,G,'#f0f0f4',{a:'end'});
 for(const f of FR)b+=T(ax.X(f),764,fl(f),11.5,'#85858f',{a:'middle'});
 return{id:'Halo',font:'Sora',wg:'400;500;600;700',d,b};
}

// ───────────────────────────────────────────── 2 Strata
export function strata(){
 const pal=['#4f7cff','#25b7e8','#1fd6a6','#8fe36b','#35e0d0','#9a8bff'],ax=axes({y0:222,px:170}),c='#35e0d0',nx=ax.X(3200),ny=ax.Y(total(3200));
 let d=freqGrad('s-l',ax,pal)+freqGrad('s-w',ax,pal.map(p=>hx(p,'#ffffff',.72)))+lg('s-cap',[[0,'#1b1b20'],[1,'#0e0e11']])+shadow('s-sh',14,20,.85)+blur('s-b',10,120)+lg('s-fade',[[0,'#060608',0],[1,'#060608']])+rg('s-k',[[0,'#26262d'],[1,'#131317']],'cx=".5" cy=".2" r=".9"');
 let b=R(0,0,W,H,0,'#060608');
 const N=27;for(let i=0;i<N;i++){const t=i/(N-1),base=372+i*14.6,sp=spectrum(3,1.2+.4*Math.sin(i*.7)),mod=.82+.18*Math.sin(i*.55),p=[];for(let x=0;x<=W;x+=5){const u=x/W,e=Math.min(1,u*7,(1-u)*9);p.push([x,base-Math.pow(sp(u),1.9)*lerp(120,205,t)*(mod+.16*Math.sin(u*17+i*.42))*e])}
  b+=P(smooth(p.filter((_,k)=>k%2===0))+`L${W} ${base+40}L0 ${base+40}Z`,'').replace('fill="none"','fill="#060608"')+P(smooth(p.filter((_,k)=>k%2===0)),`stroke="url(#s-l)" stroke-width="${n(lerp(.8,1.5,t),2)}" stroke-opacity="${n(lerp(.22,.95,t**1.4),2)}"`)}
 b+=R(0,620,W,156,0,'url(#s-fade)');
 for(let g=-9;g<=9;g+=3)b+=L(0,ax.Y(g),W,ax.Y(g),'#fff',1,`stroke-opacity="${g?.045:.14}"`)+T(1278,ax.Y(g)-5,g?sg(g).replace('.0',''):'0',11.5,'#85858f',{a:'end'});
 bands.forEach((bd,i)=>{const cc=pal[i],t=pts(ax,f=>resp(bd,f));b+=P(line(t),`stroke="${cc}" stroke-width="${bd.sel?1.8:1.1}" stroke-opacity="${bd.sel?.9:.5}"`);if(bd.sel)b+=`<path d="${area(t,ax.y0)}" fill="${cc}" fill-opacity=".14"/>`});
 const tc=line(pts(ax,total));b+=P(tc,'stroke="#060608" stroke-width="8" stroke-opacity=".7"')+P(tc,'stroke="url(#s-w)" stroke-width="3"');
 bands.forEach((bd,i)=>{const x=ax.X(bd.f),y=ax.Y(total(bd.f)),s=bd.sel?1:0;if(s)b+=R(x-26,y-26,52,52,18,pal[i],'fill-opacity=".35" filter="url(#s-b)"');b+=R(x-(s?17:12),y-(s?14:10),s?34:24,s?28:20,s?14:10,s?pal[i]:'#0b0b0e',`stroke="${pal[i]}" stroke-width="1.8"`)+T(x,y+(s?5:4.2),i+1,s?14:12,s?'#04110f':pal[i],{a:'middle',w:700})});
 for(const f of FR)b+=T(ax.X(f),104,fl(f),11.5,'#85858f',{a:'middle'});
 // capsule
 const y=672,x0=150,w=1000;b+=R(x0,y-40,w,80,40,'url(#s-cap)','filter="url(#s-sh)" stroke="#fff" stroke-opacity=".1"');
 const kn=(x,r,v0,v1,rr)=>C(x,y,r,'url(#s-k)','stroke="#fff" stroke-opacity=".1"')+Arc(x,y,r-7,-140,140,'#3a3a43',2.5)+Arc(x,y,r-7,v0,v1,c,3.5)+(()=>{const[a,e]=pol(x,y,r-17,v1),[g,h]=pol(x,y,r-7,v1);return L(a,e,g,h,'#fff',2.6,'stroke-linecap="round"')})()+(rr||'');
 const tx=(x,l,v,u)=>T(x,y-7,l,12.5,'#9c9ca6')+T(x,y+15,v+`<tspan fill="#9c9ca6" font-size="12.5" font-weight="500">${u}</tspan>`,19,'#fff',{w:600});
 b+=C(x0+40,y,24,c)+T(x0+40,y+6,'5',17,'#04110f',{a:'middle',w:700})+ic('bell',x0+88,y,c,1.05)+T(x0+106,y+5,'Bell',15,'#f3f3f6',{w:600})+ic('down',x0+147,y+1,'#9c9ca6',.6);
 b+=L(x0+170,y-20,x0+170,y+20,'#fff',1,'stroke-opacity=".1"');
 b+=kn(x0+214,28,-140,66)+tx(x0+252,'Frequency','3.20',' kHz');
 // gain hero, taller than the capsule
 const gx=x0+440;b+=C(gx,y,62,'url(#s-cap)','filter="url(#s-sh)" stroke="#fff" stroke-opacity=".12"')+Arc(gx,y,54,-140,140,'#2b2b33',9)+Arc(gx,y,54,17,57,c,9,'stroke-opacity=".45"')+Arc(gx,y,54,57,57.1,'#fff',9)+C(gx,y,41,'url(#s-k)','stroke="#fff" stroke-opacity=".1"')+Arc(gx,y,34,0,57,c,3.5);{const[a,e]=pol(gx,y,22,57),[g,h]=pol(gx,y,34,57);b+=L(a,e,g,h,'#fff',3,'stroke-linecap="round"')}
 b+=tx(gx+78,'Gain','+6.4',' dB')+tx(gx+154,'Range','\u22124.0',' dB');
 b+=kn(x0+704,28,-140,-8)+tx(x0+742,'Q','1.15','');
 b+=L(x0+806,y-20,x0+806,y+20,'#fff',1,'stroke-opacity=".1"')+ic('stereo',x0+834,y,c,1)+T(x0+852,y+5,'Stereo',14.5,'#f3f3f6',{w:600})+ic('ear',x0+926,y,'#b9b9c3')+ic('power',x0+962,y,'#f3f3f6');
 // top line holds everything
 b+=R(0,0,W,60,0,'#0a0a0d')+brand(36,30,c)+ic('undo',150,30,F)+ic('redo',184,30,'#6d6d78')+T(218,35,'A',14.5,'#fff',{w:700})+T(234,35,'B',14.5,'#777783')+ic('left',292,30,F,.85)+T(310,35,'Vocal Presence',15,'#fff',{w:600})+ic('right',434,30,F,.85)+T(462,35,'Save',14.5,F);
 let x=640;for(const[a,e,g]of[['Phase','Zero Latency',150],['Analyzer','Pre + Post',0],['Character','Clean',0],['Out','0.0 dB',0]]){b+=T(x,25,a,12,'#94949e')+T(x,43,e,14,'#f3f3f6',{w:600});x+=a==='Phase'?134:a==='Analyzer'?118:a==='Character'?104:80}
 b+=ic('power',1124,30,F)+ic('grid',1162,30,F)+ic('sliders',1200,30,F);b+=R(1232,18,44,6,3,'#202027')+R(1232,18,33,6,3,c)+R(1232,30,44,6,3,'#202027')+R(1232,30,30,6,3,c)+T(1254,50,'\u221215.7',11.5,'#a0a0aa',{a:'middle'});
 return{id:'Strata',font:'Familjen Grotesk',wg:'400;500;600;700',d,b};
}

// ───────────────────────────────────────────── 3 Prism
export function prism(){
 const pal=['#ff5f7e','#ff9a5c','#e8d66a','#4fdc9b','#8a7bff','#e07bff'],ax=axes({y0:246,px:212}),c='#8a7bff',nx=ax.X(3200),ny=ax.Y(total(3200));
 let d=lg('p-beam',[[0,c,.5],[1,c,0]])+lg('p-card',[[0,'#1c1b26'],[1,'#0d0d12']])+shadow('p-sh',22,28,.85)+blur('p-b',14,120)+lg('p-fade',[[0,'#fff'],[1,'#fff',.12]],'0 420 0 735',1)+`<mask id="p-m"><rect width="1300" height="776" fill="url(#p-fade)"/></mask>`+rg('p-k',[[0,'#2a2936'],[1,'#111117']],'cx=".5" cy=".12" r="1"');
 let b=R(0,0,W,H,0,'#060607');
 const sp=spectrum(3,1.1);let g='';for(let x=6;x<W;x+=11){const t=x/W,h=Math.max(6,sp(t)*330),cc=colAt(ax,pal,x);g+=R(x-3.5,722-h,7,h,3.5,cc,'fill-opacity=".62"');b+=R(x-3.5,722-h-12-10*Math.abs(Math.sin(x*.37)),7,3,1.5,cc,'fill-opacity=".75"')}
 b+=`<g mask="url(#p-m)">${g}</g>`;
 for(const g of[-9,-6,-3,3,6,9])for(const f of FR)b+=C(ax.X(f),ax.Y(g),1.2,'#fff','fill-opacity=".22"');
 b+=L(0,ax.y0,W,ax.y0,'#fff',1,'stroke-opacity=".18"');for(const g of[-6,6])b+=T(20,ax.Y(g)+4,sg(g).replace('.0','')+' dB',12,'#8c8c97');
 b+=P(line(pts(ax,total)),'stroke="#f4f3ff" stroke-width="2.2"');
 bands.forEach((bd,i)=>{const x=ax.X(bd.f),y=ax.Y(total(bd.f)),cc=pal[i];d+=lg('p-s'+i,[[0,cc,0],[1,cc]],`0 ${ax.y0} 0 ${n(y)}`,1);if(bd.sel)b+=`<path d="M${n(x-16)} ${n(y)}L${n(x+16)} ${n(y)}L${n(x+116)} 344L${n(x-116)} 344Z" fill="url(#p-beam)"/>`;
  b+=R(x-(bd.sel?4:2.5),Math.min(y,ax.y0),bd.sel?8:5,Math.abs(y-ax.y0),2.5,`url(#p-s${i})`);
  const r=bd.sel?15:10;if(bd.sel)b+=C(x,y,24,cc,'fill-opacity=".6" filter="url(#p-b)"');b+=`<rect x="${n(x-r)}" y="${n(y-r)}" width="${2*r}" height="${2*r}" rx="${r*.42}" transform="rotate(45 ${n(x)} ${n(y)})" fill="${bd.sel?'#fff':cc}"/>`+(bd.sel?`<rect x="${n(x-9)}" y="${n(y-9)}" width="18" height="18" rx="4" transform="rotate(45 ${n(x)} ${n(y)})" fill="${cc}"/>`:'')});
 // portrait card
 const cw=252,x0=nx-cw/2,y0=330;b+=R(x0,y0,cw,384,30,'url(#p-card)','filter="url(#p-sh)"')+R(x0+.5,y0+.5,cw-1,383,30,'none',`stroke="${c}" stroke-opacity=".38"`);
 b+=ic('bell',x0+32,y0+32,c,1.1)+T(x0+50,y0+37,'Bell',15.5,'#fff',{w:700})+ic('down',x0+92,y0+33,'#9c9ca8',.6)+ic('power',x0+cw-62,y0+32,c)+ic('close',x0+cw-30,y0+32,'#b5b5c0');
 const seg=(cx,cy,r,len,w,N,lit,dim)=>{let s='';for(let i=0;i<N;i++){const a=-140+280*i/(N-1),[x,y]=pol(cx,cy,r,a),[u,v]=pol(cx,cy,r+len,a),o=lit(a);s+=L(x,y,u,v,o||'#34343f',w,'stroke-linecap="round"')}return s};
 const gy=y0+136;b+=seg(nx,gy,72,9,4,37,a=>a>=20&&a<=58?'#e07bff':0)+C(nx,gy,60,'url(#p-k)','stroke="#fff" stroke-opacity=".12"')+Arc(nx,gy,52,0,58,c,5);{const[x,y]=pol(nx,gy,52,58);b+=C(x,y,6,'#fff')}
 b+=T(nx,gy+9,'+6.4',31,'#fff',{a:'middle',w:700,ls:-1})+T(nx-5,y0+230,'Gain',13,'#b5b5c0',{a:'end',w:600})+T(nx+5,y0+230,'Range \u22124',13,'#e59aff',{w:600});
 for(const[dx,v,l,t]of[[-58,66,'Frequency','3.20k'],[58,-8,'Q','1.15']]){const X=nx+dx,Y=y0+282;b+=seg(X,Y,33,5,2.6,27,a=>a<=v?c:0)+C(X,Y,27,'url(#p-k)','stroke="#fff" stroke-opacity=".12"')+T(X,Y+5,t,13.5,'#fff',{a:'middle',w:700})+T(X,Y+52,l,12.5,'#b5b5c0',{a:'middle',w:600})}
 b+=R(x0+18,y0+346,cw-36,26,13,'#ffffff','fill-opacity=".05"')+ic('stereo',x0+38,y0+359,c,.8)+T(x0+52,y0+364,'Stereo',13,'#fff',{w:600})+ic('ear',x0+150,y0+359,'#b5b5c0',.85)+ic('split',x0+184,y0+359,'#b5b5c0',.85)+ic('dyn',x0+216,y0+359,'#e07bff',.85);
 // chrome
 b+=brand(38,36,c)+T(W/2,41,'Vocal Presence',16,'#fff',{a:'middle',w:700})+ic('left',W/2-84,36,F,.85)+ic('right',W/2+84,36,F,.85)+ic('undo',150,36,F)+ic('redo',184,36,'#6d6d78')+R(1014,20,66,32,16,'#17171e')+R(1016,22,33,28,14,c)+T(1032,41,'A',14,'#fff',{a:'middle',w:700})+T(1064,41,'B',14,'#94949f',{a:'middle',w:600})+T(1100,41,'Copy',14,F)+T(1150,41,'Save',14,F)+ic('grid',1222,36,F)+ic('sliders',1260,36,F);
 for(const f of FR)b+=T(ax.X(f),754,fl(f),12,'#8c8c97',{a:'middle',w:600});
 b+=R(0,735,0,0,0,'none');
 const ch=(x,w,a,t)=>R(x,76,w,30,15,'#111116','stroke="#fff" stroke-opacity=".07"')+T(x+14,96,(a?`<tspan fill="#94949f">${a}&#160; </tspan>`:'')+t,13,'#f2f2f7',{w:600});
 b+=ch(26,112,'','Zero Latency')+ch(146,154,'Analyzer','Pre + Post')+ch(308,132,'Character','Clean')+ch(1166,108,'Out','0.0 dB');
 return{id:'Prism',font:'Manrope',wg:'500;600;700',d,b};
}

// ───────────────────────────────────────────── 4 Lens
export function lens(){
 const pal=['#4a5cff','#2f9bff','#22d3ee','#5eead4','#5aa2ff','#b794ff'],ax=axes({y0:268,px:222}),c='#5aa2ff',nx=ax.X(3200),ny=ax.Y(total(3200));
 let d=blur('l-au',62,80)+blur('l-g',20,20)+lg('l-e',[[0,'#fff',.75],[.35,'#fff',.1],[.7,'#fff',.06],[1,'#fff',.42]],'0 0 .6 1')+lg('l-t',[[0,'#ffffff',.13],[.5,'#ffffff',.04],[1,'#ffffff',.08]])+shadow('l-sh',20,24,.75)+lg('l-sp',[[0,'#bcd7ff',.42],[1,'#bcd7ff',0]],'0 420 0 776',1)+lg('l-v',[[0,'#9cc8ff'],[1,c]],'0 0 1 1')+blur('l-b',7,100)+rg('l-in',[[0,'#000',.55],[.8,'#000',.35],[1,'#000',.1]]);
 let s=R(0,0,W,H,0,'#040508');
 bands.forEach((bd,i)=>{const x=ax.X(bd.f),y=ax.Y(bd.g*.6);s+=`<ellipse cx="${n(x)}" cy="${n(i===0?430:y+(i===4?60:150))}" rx="${i===4?180:130}" ry="${i===4?180:130}" fill="${pal[i]}" fill-opacity="${i===4?.42:.22}" filter="url(#l-au)"/>`});
 for(const f of FR)s+=L(ax.X(f),90,ax.X(f),720,'#fff',1,'stroke-opacity=".035"');
 const sp=spectrum(3,.7),p=[];for(let x=0;x<=W;x+=10)p.push([x,770-sp(x/W)*330]);
 s+=`<path d="${smooth(p)}L${W} ${H}L0 ${H}Z" fill="url(#l-sp)"/>`+P(smooth(p),'stroke="#d8e8ff" stroke-opacity=".6" stroke-width="1.3"');
 bands.forEach((bd,i)=>{const t=pts(ax,f=>resp(bd,f));s+=`<path d="${area(t,ax.y0)}" fill="${pal[i]}" fill-opacity="${bd.sel?.3:.13}"/>`});
 s+=P(line(pts(ax,total)),'stroke="#eaf3ff" stroke-width="3"');
 let b=`<g id="l-scene">${s}</g>`,gi=0;
 const glass=(shape,sh=1)=>{const k='l-c'+gi++;d+=`<clipPath id="${k}">${shape('#000','')}</clipPath>`;return (sh?shape('#05070c','fill-opacity=".55" filter="url(#l-sh)"'):'')+`<g clip-path="url(#${k})"><use href="#l-scene" filter="url(#l-g)"/></g>`+shape('#0a0d16','fill-opacity=".42"')+shape('url(#l-t)','stroke="url(#l-e)" stroke-width="1.3"')};
 const gr=(x,y,w,h,r)=>glass((f,e)=>R(x,y,w,h,r,f,e)),gc=(x,y,r)=>glass((f,e)=>C(x,y,r,f,e),r>50);
 b+=L(0,ax.y0,W,ax.y0,'#fff',1,'stroke-opacity=".16"');for(const g of[-9,-6,-3,3,6,9])b+=T(24,ax.Y(g)+4,sg(g).replace('.0',''),12,'#93a0b5');
 bands.forEach((bd,i)=>{const x=ax.X(bd.f),y=ax.Y(total(bd.f)),r=bd.sel?19:12;if(bd.sel)b+=C(x,y,30,c,'fill-opacity=".6" filter="url(#l-b)"');b+=gc(n(x),n(y),r)+C(x,y,bd.sel?7:4.5,bd.sel?'#fff':pal[i])});
 // cluster
 const cx=nx-60,cy=586;
 const knob=(x,y,r,w,v0,v1,col)=>Arc(x,y,r,-140,140,'#ffffff',w,'stroke-opacity=".12"')+Arc(x,y,r,v0,v1,col,w)+(()=>{const[a,e]=pol(x,y,r,v1);return C(a,e,w*.62,'#fff','filter="url(#l-b)" fill-opacity=".7"')+C(a,e,w*.42,'#fff')})();
 b+=gr(cx-342,cy-46,232,92,46)+gr(cx+110,cy-46,232,92,46)+gc(cx,cy,102);
 b+=knob(cx,cy,86,14,0,57,'url(#l-v)')+Arc(cx,cy,68,20,57,'#b794ff',5)+C(cx,cy,58,'url(#l-in)')+T(cx,cy+12,'+6.4',36,'#fff',{a:'middle',w:600,ls:-1})+T(cx,cy-24,'Gain',13,'#cfdcf0',{a:'middle'})+T(cx,cy+34,'Range \u22124.0',12.5,'#d3bdff',{a:'middle',w:600});
 b+=knob(cx-296,cy,27,7,-140,66,c)+T(cx-250,cy-6,'Frequency',13,'#b9c7dc')+T(cx-250,cy+18,'3.20 kHz',20,'#fff',{w:600});
 b+=knob(cx+156,cy,27,7,-140,-8,c)+T(cx+202,cy-6,'Q',13,'#b9c7dc')+T(cx+202,cy+18,'1.15',20,'#fff',{w:600})+ic('left',cx+276,cy,'#cfdcf0',.8)+T(cx+293,cy+5,'5',14,'#fff',{a:'middle',w:600})+ic('right',cx+310,cy,'#cfdcf0',.8);
 b+=gr(cx-282,cy-98,104,40,20)+ic('bell',cx-258,cy-78,'#cfe3ff',.95)+T(cx-241,cy-73,'Bell',14.5,'#fff',{w:600})+ic('down',cx-199,cy-77,'#b9c7dc',.55)+gr(cx+102,cy-98,112,40,20)+ic('stereo',cx+126,cy-78,'#cfe3ff',.95)+T(cx+144,cy-73,'Stereo',14.5,'#fff',{w:600});
 [['ear',240],['power',286],['close',332]].forEach(([k,o])=>{b+=gc(cx+o+1,cy-78,20)+ic(k,cx+o+1,cy-78,'#e6f0ff',.9)});
 b+=gr(18,16,126,44,22)+brand(44,38,'#8fc0ff','#fff','#b9c7dc')+gr(470,16,360,44,22)+ic('left',496,38,'#cfdcf0',.85)+T(650,43,'Vocal Presence',15.5,'#fff',{a:'middle',w:600})+ic('right',804,38,'#cfdcf0',.85)+gr(154,16,190,44,22)+ic('undo',180,38,'#cfdcf0')+ic('redo',212,38,'#7f8ba0')+T(242,43,'A',14.5,'#fff',{w:700})+T(258,43,'B',14.5,'#8b97ab',{w:600})+T(290,43,'Copy',14,'#cfdcf0')+gr(1086,16,196,44,22)+T(1108,43,'Save',14,'#cfdcf0')+ic('grid',1174,38,'#cfdcf0')+ic('sliders',1212,38,'#cfdcf0')+ic('power',1250,38,'#8fc0ff');
 b+=gr(18,716,404,42,21)+T(38,742,'Zero Latency',13.5,'#fff',{w:600})+kv(140,742,'Analyzer','Pre + Post',13.5,'#a9b7cc','#fff')+kv(286,742,'Character','Clean',13.5,'#a9b7cc','#fff')+gr(1156,716,126,42,21)+kv(1219,742,'Out','0.0 dB',13.5,'#a9b7cc','#fff',{a:'middle'});
 for(const f of FR)b+=T(ax.X(f),706,f<500?fl(f):'',12,'#93a0b5',{a:'middle'});
 return{id:'Lens',font:'Figtree',wg:'400;500;600;700',d,b};
}

// ───────────────────────────────────────────── 5 Silk
export function silk(){
 const pal=['#b06bff','#ff5fa8','#ff8f6b','#ffc9a3','#ff7a59','#f7a6d8'],ax=axes({y0:280,px:236}),c='#ff7a59',nx=ax.X(3200),ny=ax.Y(total(3200));
 let d=lg('k-dome',[[0,'#1d1716'],[.6,'#0c0a0b']],'0 575 0 776',1)+blur('k-b',12,120)+lg('k-rim',[[0,c,0],[.5,c],[1,c,0]],'0 0 1 0')+rg('k-k',[[0,'#2f2624'],[1,'#141011']],'cx=".5" cy=".1" r="1"')+lg('k-g',[[0,'#ffc9a3'],[1,c]],'0 0 1 1')+rg('k-bg',[[0,c,.13],[1,c,0]]);
 let b=R(0,0,W,H,0,'#070506')+`<ellipse cx="${n(nx)}" cy="260" rx="420" ry="300" fill="url(#k-bg)"/>`;
 const sp=spectrum(3,.8);for(let k=0;k<13;k++){const p=[];for(let x=0;x<=W;x+=10){const v=sp(x/W);p.push([x,768-v*(330-k*17)-k*2+5*Math.sin(x/90+k*.5)])}b+=P(smooth(p),`stroke="#ffe6dc" stroke-width="1" stroke-opacity="${n(.5*(1-k/13)**1.4+.035,3)}"`)}
 b+=L(0,ax.y0,W,ax.y0,'#fff',1,'stroke-opacity=".1"');
 bands.forEach((bd,i)=>{const N=bd.sel?26:17;for(let k=1;k<=N;k++){const u=k/N,t=[];for(let x=0;x<=W;x+=8){const f=ax.F(x),tw=1+.16*Math.sin((x-ax.X(bd.f))/85+u*2.6)*(1-u);t.push([x,ax.Y(clamp(resp(bd,f),-70,16)*u*tw)])}
  const xs=ax.X(bd.f),sd=bd.k==='bell'?210:380,tt=t.filter(q=>Math.abs(q[1]-ax.y0)>.7);if(tt.length>3)b+=P(smooth(tt),`stroke="${hx(pal[i],pal[(i+1)%6],1-u)}" stroke-width="1" stroke-opacity="${n((bd.sel?.85:.46)*(.25+.75*u),2)}"`)}});
 b+=P(line(pts(ax,total)),'stroke="#fff4ee" stroke-width="2.4"');
 bands.forEach((bd,i)=>{const x=ax.X(bd.f),y=ax.Y(total(bd.f));if(bd.sel)b+=C(x,y,24,c,'fill-opacity=".7" filter="url(#k-b)"')+C(x,y,13,'#fff')+C(x,y,9,c);else b+=C(x,y,8,'#070506',`stroke="${pal[i]}" stroke-width="3"`)});
 for(const g of[-9,-6,-3,3,6,9])b+=T(1278,ax.Y(g)+4,sg(g).replace('.0',''),12,'#9b8d8a',{a:'end'});
 d+=lg('k-fd',[[0,'#070506',0],[.55,'#070506',.9],[1,'#070506']],'0 660 0 730',1);b+=R(0,660,520,116,0,'url(#k-fd)');
 // horizon dial: the rim is the frequency scale and turns under a fixed marker
 const cx=870,R0=560,cy=560+R0;
 b+=C(cx,cy,R0+16,'#000','fill-opacity=".55" filter="url(#k-b)"')+C(cx,cy,R0,'url(#k-dome)','stroke="#fff" stroke-opacity=".1"')+P(arc(cx,cy,R0,-26,26),'stroke="url(#k-rim)" stroke-width="2.5"');
 const A=f=>Math.log(f/3200)/Math.log(2)*7.6;
 for(const[m,M]of[[1,100],[1,1000],[1,10000]])for(let k=1;k<10;k++){const f=M*k,a=A(f);if(Math.abs(a)>42||f>20000)continue;const maj=[1,2,5].includes(k),[x,y]=pol(cx,cy,R0-9,a),[u,v]=pol(cx,cy,R0-(maj?21:16),a);b+=L(x,y,u,v,maj?'#e8dcd8':'#7a6d6a',maj?2:1.3,'stroke-linecap="round"');if(maj){const[tx,ty]=pol(cx,cy,R0-37,a);b+=`<g transform="translate(${n(tx)} ${n(ty+3)}) rotate(${n(a)})">${T(0,0,fl(f),12.5,'#cfc1bd',{a:'middle'})}</g>`}}
 b+=`<path d="M${cx-9} 548h18l-9 15z" fill="${c}" stroke="${c}" stroke-width="3" stroke-linejoin="round"/>`+L(cx,566,cx,586,c,3,'stroke-linecap="round"');
 b+=R(cx-52,508,104,32,16,'#171211',`stroke="${c}" stroke-opacity=".5"`)+T(cx,529,'3.20 kHz',15,'#fff',{a:'middle',w:600});
 const gy=693;b+=Arc(cx,gy,66,-140,140,'#2c2423',10)+Arc(cx,gy,66,20,57,'#f7a6d8',10)+C(cx,gy,53,'url(#k-k)','stroke="#fff" stroke-opacity=".1"')+Arc(cx,gy,46,0,57,'url(#k-g)',4);{const[x,y]=pol(cx,gy,46,57);b+=C(x,y,5,'#fff')}
 b+=T(cx,gy+4,'+6.4',27,'#fff',{a:'middle',w:500})+T(cx,gy+23,'Gain',12.5,'#cfc1bd',{a:'middle'})+T(cx,gy+72,'Range \u22124.0',12.5,'#f7b8de',{a:'middle',w:500});
 const sm=(x,y,v,t,l,o)=>Arc(x,y,34,-140,140,'#2c2423',5)+Arc(x,y,34,-140,v,hx(c,'#070506',.35),5)+C(x,y,26,'url(#k-k)','stroke="#fff" stroke-opacity=".1"')+T(x,y+5,t,14,'#fff',{a:'middle',w:500})+T(x,y+53,l,12.5,'#cfc1bd',{a:'middle'});
 b+=sm(cx-132,698,-8,'1.15','Q')+sm(cx+132,698,-100,'12%','Depth');
 b+=ic('bell',cx-236,690,c,1.1)+T(cx-236,716,'Bell',13,'#fff',{a:'middle',w:500})+ic('stereo',cx+222,690,c,1.1)+T(cx+222,716,'Stereo',13,'#fff',{a:'middle',w:500})+ic('ear',cx+278,704,'#cfc1bd',.95)+ic('power',cx+314,712,'#cfc1bd',.95)+ic('dyn',cx-290,706,'#f7a6d8',.95);
 b+=brand(38,38,c)+T(172,43,'Vocal Presence',16,'#fff',{w:500})+ic('down',300,39,'#b5a6a2',.65)+ic('undo',352,38,'#c9bab6')+ic('redo',388,38,'#75686a')+T(424,43,'A / <tspan fill="#8f8283">B</tspan>',15,'#fff',{w:600})+T(1100,43,'Save',14.5,'#c9bab6')+ic('grid',1168,38,'#c9bab6')+ic('sliders',1206,38,'#c9bab6')+ic('power',1250,38,c);
 const ft=(x,y,a,t)=>T(x,y,a,12.5,'#9b8d8a')+T(x,y+18,t,14.5,'#fff',{w:500});b+=ft(30,726,'Phase','Zero Latency')+ft(146,726,'Analyzer','Pre + Post')+ft(250,726,'Character','Clean')+ft(340,726,'Out','0.0 dB');
 for(const f of FR)b+=T(ax.X(f),90,fl(f),12,'#9b8d8a',{a:'middle'});
 return{id:'Silk',font:'Outfit',wg:'400;500;600',d,b};
}
