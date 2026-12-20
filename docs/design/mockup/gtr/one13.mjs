// ST Guitar, Rhythm amp ("Tight"): five views picked from a notch in the top: Pedals, Amp, Cab, EQ, Effects;
// the global controls either side are the suite's filled sliders.
import {write} from './export.mjs';import * as a from './amp5.mjs';import * as g from './g.mjs';
import {side,glowDefs} from './ui10.mjs';import {eqView} from './eq.mjs';import {pedal,rack,mixC} from './hw.mjs';import {rr} from './amp3.mjs';
const {n,T,TX,DM,FT,LB,WW}=g;
const c='#f2605d',GREEN='#4fca7f',ORANGE='#f3a14b',BLUE='#62a6f5',PURPLE='#a873f2',lv=.7,hot=l=>mixC(c,'#ffffff',l);
const KN=[['Gain',.72],['Low',.55],['Mid',.38],['High',.64],['Presence',.58],['Resonance',.5],['Master',.45]];

// ---- the bar: the suite's small dials either side, the four views in the middle
const icons={
 pedals:(x,y)=>`<path d="${rr(x-15,y-22,30,44,5)}"/><circle cx="${x-7.5}" cy="${y-12}" r="3.6"/><circle cx="${x+7.5}" cy="${y-12}" r="3.6"/><circle cx="${x}" cy="${y-1}" r="1.5"/><circle cx="${x}" cy="${y+11}" r="5.4"/><circle cx="${x}" cy="${y+11}" r="2.4"/><path d="M${x-8} ${y-22}v-4M${x+8} ${y-22}v-4"/>`,
 amp:(x,y)=>`<path d="${rr(x-25,y-11,50,25,4)}"/><path d="${rr(x-21,y-7,42,17,2.5)}" stroke-opacity=".5"/><path d="M${x-9} ${y-11}C${x-9} ${y-17} ${x+9} ${y-17} ${x+9} ${y-11}"/>${[-14,-7,0,7,14].map(d=>`<circle cx="${x+d}" cy="${y+5}" r="1.6"/>`).join('')}`,
 cab:(x,y)=>`<path d="${rr(x-21,y-21,42,42,5)}"/>${[[-10,-10],[10,-10],[-10,10],[10,10]].map(([dx,dy])=>`<circle cx="${x+dx}" cy="${y+dy}" r="7.4"/><circle cx="${x+dx}" cy="${y+dy}" r="2"/>`).join('')}`,
 fx:(x,y)=>[0,1,2].map(i=>{const yy=y-19+i*13.5;return`<path d="${rr(x-25,yy,50,11,2)}"/><circle cx="${x-21}" cy="${yy+5.5}" r="1"/><circle cx="${x+21}" cy="${yy+5.5}" r="1"/><path d="${rr(x-15,yy+3,12,5,1.5)}" stroke-opacity=".6"/><circle cx="${x+4}" cy="${yy+5.5}" r="2"/><circle cx="${x+12}" cy="${yy+5.5}" r="2"/>`}).join('')};
// a filled slider as in ST Vox: the label above, the value inside, filled up to it with a line along its foot
let fid=0;
const fld=(x,y,w,label,v,u,f,o={})=>{const by=y+12,h=36,id='gf'+(fid++),m=x+w/2,X=x+w*f,col=o.off?'#8f8d98':c,[a0,b0]=o.bi?[Math.min(m,X),Math.max(m,X)]:[x,X];
 let s=T(x+1,y,label,13.5,DM,{w:600})+(o.sw!==undefined?g.tsw(x+w-23,y-11.5,o.sw,c,.6):'');
 s+=`<clipPath id="${id}"><rect x="${x}" y="${by}" width="${w}" height="${h}" rx="11"/></clipPath>`+g.R(x,by,w,h,11,'#0a090c','fill-opacity=".55"');
 s+=`<g clip-path="url(#${id})">${g.R(a0,by,Math.max(0,b0-a0),h,0,col,'fill-opacity=".13"')}${[.25,.5,.75].map(k=>g.L(a0,by+h*k,b0,by+h*k,col,1,'stroke-opacity=".13"')).join('')}${b0-a0>1?g.R(a0,by+h-2.6,b0-a0,2.6,0,col):o.bi?g.L(m-5,by+h-1.4,m+5,by+h-1.4,col,2.8):''}</g>`;
 if(o.bi&&b0-a0>1)s+=g.L(m,by+h-8,m,by+h-3,'#fff',1.4,'stroke-opacity=".35"');
 return s+g.R(x+.5,by+.5,w-1,h-1,11,'none','stroke="#fff" stroke-opacity=".1"')+T(x+13,by+23.5,`${v} <tspan fill="${FT}" font-weight="500">${u}</tspan>`,15,o.off?DM:TX,{w:600})};
icons.eq=(x,y)=>`<path d="${rr(x-25,y-17,50,34,5)}"/><path d="M${x-19} ${y+5}C${x-13} ${y+5} ${x-11} ${y-8} ${x-5} ${y-8}S${x+1} ${y+8} ${x+7} ${y+8}S${x+14} ${y-1} ${x+19} ${y-1}"/><circle cx="${x-5}" cy="${y-8}" r="2.3"/><circle cx="${x+7}" cy="${y+8}" r="2.3"/>`;
const VIEWS=['pedals','amp','cab','eq','fx'];
function bar(view){let s='';
 s+=g.meter(32,102,58,.62)+fld(62,112,170,'Input','0.0','dB',.5,{bi:1})+fld(256,112,170,'Gate','\u221262','dB',.38,{sw:1});
 s+=fld(1174,112,170,'Doubler','8.0','ms',.35,{sw:0,off:1})+fld(1368,112,170,'Output','0.0','dB',.5,{bi:1})+g.meter(1550,102,58,.58);
 // the notch: the header reaching down in the middle, holding the views
 const y0=66.46,yb=166,xl=548,xr=1052,sh=38,edge=`M${xl-sh} ${y0}C${xl-sh+36} ${y0} ${xl+sh-36} ${yb} ${xl+sh} ${yb}H${xr-sh}C${xr-sh+36} ${yb} ${xr+sh-36} ${y0} ${xr+sh} ${y0}`,shape=`${edge}V${y0-8}H${xl-sh}Z`;
 let t=`<linearGradient id="nf" gradientUnits="userSpaceOnUse" x1="0" x2="0" y1="${y0}" y2="${yb}"><stop offset="0" stop-color="#161518"/><stop offset="1" stop-color="#131216"/></linearGradient><clipPath id="nsc"><rect x="0" y="${y0}" width="1600" height="200"/></clipPath><clipPath id="nic"><path d="${shape}"/></clipPath>`;
 t+=`<g clip-path="url(#nsc)"><path d="${shape}" fill="#000" fill-opacity=".55" filter="url(#gw8)" transform="translate(0 5)"/></g><path d="${shape}" fill="url(#nf)"/><path d="${edge}" fill="none" stroke="#fff" stroke-opacity=".08"/>`;
 VIEWS.forEach((k,i)=>{const x=800+(i-2)*88,y=116,on=k===view,tf=`transform="translate(${x} ${y}) scale(.8) translate(${-x} ${-y})"`;
  if(on){t+=`<g clip-path="url(#nic)"><ellipse cx="${x}" cy="${y+6}" rx="44" ry="34" fill="${c}" fill-opacity=".16" filter="url(#gw14)"/></g><g ${tf} fill="none" stroke="${c}" stroke-width="5" stroke-opacity=".5" filter="url(#gw3)">${icons[k](x,y)}</g>`;
   const fd='nu'+i;t+=`<linearGradient id="${fd}" gradientUnits="userSpaceOnUse" x1="${x-30}" x2="${x+30}" y1="0" y2="0"><stop offset="0" stop-color="${c}" stop-opacity="0"/><stop offset=".5" stop-color="${hot(.2)}"/><stop offset="1" stop-color="${c}" stop-opacity="0"/></linearGradient><line x1="${x-30}" x2="${x+30}" y1="${yb-8}" y2="${yb-8}" stroke="url(#${fd})" stroke-width="4" stroke-opacity=".6" filter="url(#gw3)"/><line x1="${x-30}" x2="${x+30}" y1="${yb-8}" y2="${yb-8}" stroke="url(#${fd})" stroke-width="1.6" stroke-linecap="round"/>`}
  t+=`<g ${tf} fill="none" stroke="${on?hot(.25):'#8f8d98'}" stroke-width="2.1" stroke-linecap="round" stroke-linejoin="round">${icons[k](x,y)}</g>`});
 return{s,top:t}}

// ---- Cab: the stack with a panel for each microphone either side
const H=722,Y=228;
const cabView=(o={})=>{const cR=o.cR||c,rOn=o.rOn??1;
 let s=side(28,Y,292,H,c,lv,{on:1,cab:'4x12 Modern',mic:'d57',dials:[['Position',.22,'Cap edge',''],['Distance',.1,'2','cm'],['Level',.5,'0.0','dB',1],['Pan',.22,'60 L','',1]],room:'−6.0',roomF:.62,phase:0})
  +side(1280,Y,292,H,cR,lv,{on:rOn,cab:o.cabR||'4x12 Modern',mic:'r121',dials:[['Position',.48,'Cone',''],['Distance',.42,'15','cm'],['Level',.42,'−3.0','dB',1],['Pan',.78,'60 R','',1]],room:'−6.0',roomF:0,phase:1});
 const st=k=>a.stack({c:k,level:lv,cx:800,floor:956,hw:480,tags:1,knobs:KN,micOff:rOn?[]:[1],mics:[[0,.34,-.05,-55,'d57',.72,'L','',-1],[3,.5,.05,0,'r121',.72,'R','',1]]});
 if(cR===c)return s+st(c);
 // two cabs: the left half one, the right half the other, a wavy line between them
 const S=yy=>800+5*Math.sin((yy-416)/17*Math.PI);let sq='';for(let yy=416;yy<=958;yy+=2)sq+=(yy===416?'M':'L')+n(S(yy),1)+' '+yy;
 const right=`${sq}L${n(S(958),1)} 1018H1600V380H1042V416Z`;
 s+=`<clipPath id="spR"><path d="${right}"/></clipPath><clipPath id="spL"><path clip-rule="evenodd" d="M0 0H1600V1018H0Z${right}"/></clipPath><g clip-path="url(#spL)">${st(c)}</g><g clip-path="url(#spR)">${st(cR)}</g>`;
 return s+`<path d="${sq}" fill="none" stroke="#100f13" stroke-width="7" stroke-linecap="round"/><path d="${sq}" fill="none" stroke="#d6d3dc" stroke-opacity=".75" stroke-width="1.2" stroke-linecap="round"/>`};

// ---- Amp: the head, large, on the top of its cab; the four amps on the left, the two voices on the right
function ampView(){const S=1.86,Y0=231,TY=236;
 const st=a.stack({c,level:lv,cx:800,floor:956,hw:480,knobs:KN,mics:[]});
 let s=`<style>.ns path,.ns circle,.ns line,.ns rect,.ns ellipse,.ns text{vector-effect:non-scaling-stroke}</style><linearGradient id="avg" x1="0" x2="0" y1="0" y2="1"><stop offset=".5" stop-color="#fff"/><stop offset=".72" stop-color="#000"/></linearGradient><mask id="avm" maskUnits="userSpaceOnUse" x="0" y="200" width="1600" height="772" maskContentUnits="userSpaceOnUse"><rect x="0" y="200" width="1600" height="772" fill="url(#avg)"/></mask>`;
 s+=`<g mask="url(#avm)"><g class="ns" transform="translate(800 ${TY}) scale(${S}) translate(-800 ${-Y0})">${st}</g></g>`;
 // the amps, in a row to scroll through: click one to load it
 const AM=[['Sparkle','Clean','#efe9df'],['Chime','Clean','#efe9df'],['Seventies','Crunch','#f3a14b'],['Eighties','Crunch','#f3a14b'],['Tight','Rhythm',c],['Thick','Rhythm',c],['Smooth','Lead','#a873f2'],['Soar','Lead','#a873f2']];
 const rowY=806,sel=4,mini=(x,y,col,k)=>{const w=96,h=40,d=`<path d="${rr(x-w/2,y,w,h,6)}"/><path d="${rr(x-w/2+5,y+5,w-10,h-10,3)}" stroke-opacity=".5"/><path d="M${x-14} ${y}C${x-14} ${y-7} ${x+14} ${y-7} ${x+14} ${y}"/>`+
   [0,1,2].map(j=>{let q=`M${x-w/2+11} ${y+11+j*5}`;for(let t=1;t<=8;t++)q+=`Q${n(x-w/2+11+(t-.5)*9.25,1)} ${n(y+11+j*5+(t%2?-1.6:1.6),1)} ${n(x-w/2+11+t*9.25,1)} ${y+11+j*5}`;return`<path d="${q}" stroke-opacity=".45"/>`}).join('')+
   [-30,-18,-6,6,18,30].map(dx=>`<circle cx="${x+dx}" cy="${y+h-9.5}" r="2.2"/>`).join('');
  return`<path d="${rr(x-w/2,y,w,h,6)}" fill="#100f13"/><g fill="none" stroke-linecap="round" opacity="${k}"><g stroke="#bdbac6">${d}</g><g stroke="${col}" opacity=".6">${d}</g></g>`};
 const fid='arf';s+=`<linearGradient id="${fid}g" gradientUnits="userSpaceOnUse" x1="250" x2="1350" y1="0" y2="0"><stop offset="0" stop-color="#fff" stop-opacity="0"/><stop offset=".16" stop-color="#fff"/><stop offset=".84" stop-color="#fff"/><stop offset="1" stop-color="#fff" stop-opacity="0"/></linearGradient><mask id="${fid}" maskUnits="userSpaceOnUse" x="250" y="${rowY-40}" width="1100" height="170"><rect x="250" y="${rowY-40}" width="1100" height="170" fill="url(#${fid}g)"/></mask><g mask="url(#${fid})">`;
 AM.forEach(([t,st,col],i)=>{const x=800+(i-sel)*162,on=i===sel;
  if(on)s+=`<ellipse cx="${x}" cy="${rowY+42}" rx="84" ry="52" fill="${col}" fill-opacity=".16" filter="url(#gw14)"/><path d="${rr(x-48,rowY-6,96,40,6)}" fill="none" stroke="${col}" stroke-width="5" stroke-opacity=".4" filter="url(#gw6)"/>`;
  s+=mini(x,rowY-6,on?hot(.15):col,on?1:.62)+T(x,rowY+62,t,14.5,on?TX:LB,{a:'middle',w:600})+T(x,rowY+81,st,12,on?DM:FT,{a:'middle',w:500})});
 s+=`</g>`+['M226 829l-8 -9 8 -9','M1374 811l8 9 -8 9'].map(d=>`<path d="${d}" fill="none" stroke="${LB}" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"/>`).join('');
 return s}

// ---- Pedals: one drive pedal on the board, a place for the next, cables from the guitar and on to the amp
function pedalView(){let s='';const cx=660,y0=300;
 // the board: a surface the pedals stand on, its front edge showing
 const bx=160,bw=1280,by=596,bh=200,bz=24;s+=`<ellipse cx="800" cy="${by+bh+bz+10}" rx="640" ry="22" fill="#000" fill-opacity=".35" filter="url(#gw30)"/>`;
 const bside=`M${bx} ${by+bh-18}V${by+bh-18+bz}A18 18 0 0 0 ${bx+18} ${by+bh+bz}H${bx+bw-18}A18 18 0 0 0 ${bx+bw} ${by+bh-18+bz}V${by+bh-18}`;
 s+=`<path d="${bside}Z" fill="#0b0a0d"/><path d="${rr(bx,by,bw,bh,18)}" fill="#0f0e12"/>`;
 let bl=`<path d="${bside}" stroke-opacity=".6"/><path d="M${bx+12} ${by+bh+bz/2}H${bx+bw-12}" stroke-opacity=".18"/>`;[[0,.8],[3.5,.26]].forEach(([d,o])=>bl+=`<path d="${rr(bx+d,by+d,bw-2*d,bh-2*d,18-d)}" stroke-opacity="${o}"/>`);
 for(let i=1;i<=4;i++){const y=by+i*bh/5;bl+=`<path d="M${bx+26} ${y}H${bx+bw-26}" stroke-opacity="${n(.15-.02*i,3)}"/>`}
 s+=`<g fill="none" stroke-linecap="round"><g stroke="#bdbac6">${bl}</g></g>`;
 s+=pedal(cx,y0,GREEN,lv,{on:1,name:'Drive',sub:'Tight boost',knobs:[['Drive',.38],['Tone',.62],['Level',.74]]});
 // where the next pedal goes
 const px=cx+190,pw=230,ph=400,py=y0+52;s+=`<path d="${rr(px,py,pw,ph,20)}" fill="none" stroke="#bdbac6" stroke-opacity=".22" stroke-width="1.2" stroke-dasharray="6 7"/>`;
 s+=`<circle cx="${px+pw/2}" cy="${py+ph/2-14}" r="20" fill="none" stroke="#bdbac6" stroke-opacity=".4"/><path d="M${px+pw/2-7} ${py+ph/2-14}h14M${px+pw/2} ${py+ph/2-21}v14" stroke="${LB}" stroke-width="1.6" stroke-linecap="round"/>`+T(px+pw/2,py+ph/2+30,'Add pedal',14,LB,{a:'middle',w:600});
 s+=T(800,902,'Drag a pedal to change the order. Click its footswitch to turn it on or off.',13,FT,{a:'middle',w:500});
 return s}

// ---- Effects: a rack of three units after the amp, each moved by its ears
function fxView(){let s='';const x0=300,w=1000;
 // the rails
 let rl='';const ry0=220,ry1=866;[x0+7,x0+w-39].forEach(x=>{s+=`<path d="${rr(x,ry0,32,ry1-ry0,5)}" fill="#0c0b0e"/>`;rl+=`<path d="${rr(x,ry0,32,ry1-ry0,5)}" stroke-opacity=".6"/><path d="${rr(x+3,ry0+3,26,ry1-ry0-6,3)}" stroke-opacity=".2"/>`;for(let y=238;y<ry1-8;y+=22)rl+=`<path d="${rr(x+11,y-3,10,6,3)}" stroke-opacity=".38"/>`});
 s+=`<g fill="none"><g stroke="#bdbac6">${rl}</g></g>`;
 const hU=158;
 s+=rack(x0,236,w,hU,ORANGE,lv,{kind:'comp',name:'Compressor',k0:x0+46+330,dk:96,knobs:[['Threshold',.42],['Ratio',.55],['Attack',.3],['Release',.48],['Makeup',.4],['Mix',1]]});
 s+=rack(x0,236+hU+18,w,hU,BLUE,lv,{kind:'delay',name:'Delay',k0:x0+46+330,dk:104,knobs:[['Time',.46],['Feedback',.38],['Tone',.6],['Mix',.24]],minis:[['Sync',1],['Ping-pong',0]]});
 s+=rack(x0,236+2*(hU+18),w,hU,PURPLE,lv,{kind:'reverb',name:'Reverb',k0:x0+46+330,dk:104,knobs:[['Pre-delay',.2],['Size',.6],['Decay',.52],['Damping',.44],['Mix',.2]]});
 const ay=236+3*(hU+18);s+=`<path d="${rr(x0,ay,w,64,8)}" fill="none" stroke="#bdbac6" stroke-opacity=".22" stroke-width="1.2" stroke-dasharray="6 7"/>`+`<circle cx="${x0+w/2-62}" cy="${ay+32}" r="12" fill="none" stroke="#bdbac6" stroke-opacity=".4"/><path d="M${x0+w/2-67} ${ay+32}h10M${x0+w/2-62} ${ay+27}v10" stroke="${LB}" stroke-width="1.5" stroke-linecap="round"/>`+T(x0+w/2-40,ay+37,'Add effect',14,LB,{w:600});
 s+=T(800,930,'Drag a unit by its ears to change the order.',13,FT,{a:'middle',w:500});
 return s}

const page=(id,t,view,f)=>{const b=bar(view);write(id,t,'Heavy Rhythm',()=>({d:'',s:glowDefs+b.s+f(),top:b.top}))};
page('Pedals','Pedals view','pedals',pedalView);
page('Amp','Amp view','amp',ampView);
page('Rhythm','Cab view','cab',()=>cabView());
page('CabSplit','Cab view, another cab on the right','cab',()=>cabView({cR:ORANGE,cabR:'4x12 Vintage'}));
page('CabOff','Cab view, the right microphone off','cab',()=>cabView({rOn:0}));
page('EQ','EQ view','eq',()=>eqView(c,lv,{y:198,h:752}));
page('Effects','Effects view','fx',fxView);
