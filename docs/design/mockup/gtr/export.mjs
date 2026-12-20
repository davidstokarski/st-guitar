import fs from 'fs';import * as g from './g.mjs';
const link=`<link href="https://fonts.googleapis.com/css2?family=Inter:wght@400;500;600;700&display=swap" rel="stylesheet">`;
const W=1600,H=1018;
const wrap=(title,body)=>`<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<title>${title}</title>
<script src="./support.js"></script>
</head>
<body>
<x-dc>
<helmet>
${link}
<style>
body{margin:0}
</style>
</helmet>
${body}
</x-dc>
<script type="text/x-dc" data-dc-script data-props='{"$preview":{"width":${W},"height":${H}}}'>
class Component extends DCLogic {
renderVals() {
return {};
}
}
</script>
</body>
</html>
`;
// f returns {d: extra defs, s: everything, foot?}
export function write(id,t,preset,f){const r=f(),svg=`<svg width="${W}" height="${H}" viewBox="0 0 ${W} ${H}" xmlns="http://www.w3.org/2000/svg" role="img" aria-label="ST Guitar mockup, ${t}" style="display: block"><defs>${g.gdefs()}${r.d||''}</defs>${g.R(0,0,W,H,0,'url(#bg)')}${r.s}${g.head(preset)}${r.top||''}${r.foot??g.foot()}</svg>`.replace(/<filter /g,'<filter color-interpolation-filters="sRGB" '),bad=svg.match(/NaN|undefined|Infinity/);
 const root=`<div style="position: relative; width: ${W}px; height: ${H}px; overflow: hidden; background: #0f0e11; font-family: Inter, system-ui, sans-serif">${svg}</div>`;
 fs.writeFileSync(new URL(`./project/${id}.dc.html`,import.meta.url),wrap('ST Guitar '+t,root));fs.writeFileSync(new URL(`./out/${id}.html`,import.meta.url),`<!doctype html><meta charset="utf-8">${link}<style>body{margin:0;background:#000}</style>${root}`);
 console.log(id,(svg.length/1024|0)+'KB',bad?'BAD '+svg.slice(Math.max(0,bad.index-160),bad.index+20):'')}
