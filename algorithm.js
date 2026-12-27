'use strict';
(() => {
 const {$,chart,json}=ArScience;
 const code=$('#encoded');
 function light(){const e=+code.value/255;const value=e<=.04045?e/12.92:((e+.055)/1.055)**2.4;$('#encoded-swatch').style.background='rgb('+Array(3).fill(code.value).join(',')+')';const reconstructed=value<=.0031308?12.92*value:1.055*value**(1/2.4)-.055;$('#linear-swatch').style.background='linear-gradient(90deg,#354e38 0 '+(value*100)+'%,#e4ebde '+(value*100)+'% 100%)';$('#encoded-value').textContent=code.value;$('#linear-value').textContent=(value*100).toFixed(1)+'%';}
 code.addEventListener('input',light);light();
 const density=$('#optical-density');function optical(){const d=+density.value,t=10**(-d);$('#optical-output').textContent=d.toFixed(2);$('#transmission').textContent=(t*100).toFixed(2)+'%';$('#output-beam').style.opacity=t;$('#filter-tile').style.backgroundColor='rgb('+[Math.round(19+150*t),Math.round(25+125*t),Math.round(21+90*t)].join(',')+')';}density.addEventListener('input',optical);optical();
 const glow=$('#halo-strength');function halo(){$('#halo-out').textContent=glow.value+'%';$('#lamp-example').style.setProperty('--h',+glow.value/100);$('#lamp-example').style.setProperty('--radius',12+ +glow.value*.35+'px');}glow.addEventListener('input',halo);halo();
 const select=$('#science-stock');let ver=0;async function load(){const id=select.value,nonce=++ver;$('#science-stock-link').href='films.html#'+id;$('#spectrum-provenance').textContent='正在加载此卷的原始配置…';try{const p=await json('science/profiles/'+id+'.json');if(nonce!==ver)return;chart('sensitivity',$('#science-spectrum'),p);chart('density',$('#science-density'),p);$('#spectrum-provenance').textContent=p.info.name+' · '+p.data.wavelengths.length+' 个波长采样 · 配置值，非新的测量';}catch{if(nonce===ver){$('#spectrum-provenance').textContent='未能读取配置。请通过胶片档案查看原始文件。';$('#science-spectrum').textContent=$('#science-density').textContent='模型数据暂不可用';}}}select.addEventListener('change',load);load();
})();
