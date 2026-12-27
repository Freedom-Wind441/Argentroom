'use strict';
/* Visualisation of bundled, attributed profile data. No invented sample values. */
(() => {
 const $=(q,root=document)=>root.querySelector(q), S='http://www.w3.org/2000/svg';
 const cache=new Map();
 async function json(path) {
   if (!cache.has(path)) cache.set(path,fetch(path,{credentials:'same-origin'}).then(async r=>{if(!r.ok)throw new Error('HTTP '+r.status);return r.json();}).catch(e=>{cache.delete(path);throw e;}));
   return cache.get(path);
 }
 const valid=x=>typeof x==='number'&&Number.isFinite(x);
 const el=(tag,props={},parent)=>{const node=document.createElement(tag); for(const [key,val] of Object.entries(props)) {if(key==='text')node.textContent=val;else node.setAttribute(key,val);}if(parent)parent.append(node);return node;};
 const svgEl=(tag,attrs,parent)=>{const node=document.createElementNS(S,tag); for(const [key,val] of Object.entries(attrs)) {if(key==='text')node.textContent=val;else node.setAttribute(key,val);}parent.append(node);return node;};
 const RGB=['#a94d3b','#39814f','#416f9e'];
 function plot(parent,x,series,{xlabel='',ylabel='',digits=3}={}) {
   parent.replaceChildren();
   if (!Array.isArray(x)||!x.length||!series.some(s=>s.values.some(valid))) {el('span',{class:'error-note',text:'该配置未提供可绘制采样。可查看原始 JSON。'},parent);return;}
   const all=series.flatMap(s=>s.values.filter(valid)); const a=Math.min(...x),b=Math.max(...x);
   let lo=Math.min(...all),hi=Math.max(...all);if(hi-lo<1e-8){lo-=.1;hi+=.1;}else{const gap=(hi-lo)*.08;lo-=gap;hi+=gap;}
   const W=382,H=204,L=54,R=11,T=17,B=42,xp=v=>L+(W-L-R)*(v-a)/(b-a||1),yp=v=>H-B-(H-B-T)*(v-lo)/(hi-lo);
   const widget=el('div',{class:'curve-widget'},parent);const svg=svgEl('svg',{viewBox:'0 0 '+W+' '+H,role:'img','aria-label':ylabel+' 随 '+xlabel+' 变化的配置曲线'},widget);
   for(let i=0;i<=4;i++){const v=lo+(hi-lo)*i/4;svgEl('line',{x1:L,x2:W-R,y1:yp(v),y2:yp(v),class:'curve-grid'},svg);svgEl('text',{x:L-6,y:yp(v)+3,'text-anchor':'end',class:'curve-axis',text:v.toFixed(2)},svg);}
   for(let i=0;i<=4;i++){const v=a+(b-a)*i/4;svgEl('line',{x1:xp(v),x2:xp(v),y1:T,y2:H-B,class:'curve-grid'},svg);svgEl('text',{x:xp(v),y:H-B+15,'text-anchor':'middle',class:'curve-axis',text:Number(v.toFixed(1))},svg);}
   svgEl('text',{x:L,y:10,class:'curve-axis',text:ylabel},svg);svgEl('text',{x:W-R,y:H-5,'text-anchor':'end',class:'curve-axis',text:xlabel},svg);
   for(const s of series){let d='',begun=false;s.values.forEach((v,i)=>{if(!valid(v)||!valid(x[i])){begun=false;return;}d+=(begun?'L':'M')+xp(x[i]).toFixed(2)+','+yp(v).toFixed(2);begun=true;});svgEl('path',{d,stroke:s.color,class:'curve-line'},svg);}
   const cursor=svgEl('line',{x1:L,x2:L,y1:T,y2:H-B,class:'curve-cursor'},svg);
   const dots=series.map(s=>svgEl('circle',{r:3.6,fill:s.color,class:'curve-dot'},svg));
   const legend=el('div',{class:'curve-legend'},widget);for(const s of series){const item=el('span',{text:s.name},legend);item.style.setProperty('--series',s.color);}
   const range=el('input',{type:'range',min:0,max:x.length-1,value:Math.floor(x.length/2),'aria-label':'读取 '+xlabel+' 数据采样'},widget), out=el('output',{},widget);
   function choose(i){i=Math.round(Math.min(x.length-1,Math.max(0,i)));range.value=i;cursor.setAttribute('x1',xp(x[i]));cursor.setAttribute('x2',xp(x[i]));dots.forEach((d,k)=>{const v=series[k].values[i];if(!valid(v)){d.setAttribute('visibility','hidden');return;}d.setAttribute('visibility','visible');d.setAttribute('cx',xp(x[i]));d.setAttribute('cy',yp(v));});out.textContent=xlabel+' '+Number(x[i].toFixed(4))+'  |  '+series.map(s=>s.name+' '+(valid(s.values[i])?s.values[i].toFixed(digits):'缺测')).join('   ');}
   range.addEventListener('input',()=>choose(+range.value));svg.addEventListener('pointerdown',e=>{const rect=svg.getBoundingClientRect();const z=(e.clientX-rect.left)*W/rect.width;let i=0;for(let k=1;k<x.length;k++)if(Math.abs(xp(x[k])-z)<Math.abs(xp(x[i])-z))i=k;choose(i);});choose(+range.value);
 }
 const triples=(rows,names=['R','G','B'])=>names.map((name,k)=>({name,color:RGB[k],values:(rows||[]).map(row=>Array.isArray(row)?row[k]:null)}));
 function chart(kind,element,profile) {const d=profile.data||{}, silver=profile.info?.channel_model==='bw';
  if(kind==='sensitivity')plot(element,d.wavelengths,triples(d.log_sensitivity,silver?['1','2','3']:['R','G','B']),{xlabel:'波长 / nm',ylabel:'log₁₀ sensitivity'});
  else if(kind==='density')plot(element,d.log_exposure,triples(d.density_curves,silver?['1','2','3']:['C / R','M / G','Y / B']),{xlabel:'log₁₀ exposure',ylabel:'光学密度'});
  else if(kind==='dyes')plot(element,d.wavelengths,triples(d.channel_density,silver?['1','2','3']:['C','M','Y']),{xlabel:'波长 / nm',ylabel:'光谱密度'});
  else plot(element,d.wavelengths,[{name:'片基',color:'#88673c',values:d.base_density||[]},{name:'中性参考',color:'#3d7850',values:d.midscale_neutral_density||[]}],{xlabel:'波长 / nm',ylabel:'光谱密度'});
 }
 window.ArScience={$,el,json,chart};
})();
