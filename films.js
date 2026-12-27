'use strict';
(() => {
 const {$,el,json,chart}=ArScience;
 const repo='https://github.com/zy839971925-zyy/Argentroom/blob/';
 const root='engine/spektra-core/src/main/assets/spektra/';
 const brandName={kodak:'Kodak',fujifilm:'Fujifilm',ilford:'Ilford',cinestill:'CineStill',lab:'Film Lab'};
 const kindName={'color-negative':'彩色负片','color-positive':'彩色正片','bw-negative':'黑白负片','bw-positive':'黑白正片'};
 const basisName={stock:'历史材料',lab:'实验建模',process:'冲洗变体',variant:'衍生变体',family:'材料家族'};
 const type=s=>s.channelModel+'-'+s.type, brand=s=>s.id.split('_')[0], words=s=>s.stage==='printing'?'印放介质':kindName[type(s)];
 const speed=s=>s.nominalSpeed==null?'未登记感光度':((s.speedUnit||'')+' '+s.nominalSpeed).trim();
 let stocks=[],notes={},refs={},snapshot,lookup=new Map(),selectedKind='film',selected=null,serial=0,lastFocus=null,previousHash='';
 const archive=$('#archive-grid'), search=$('#material-search'), brandFilter=$('#material-brand'), typeFilter=$('#material-type'), dialog=$('#material-dialog'), proc=$('#select-process');
 const tabs=[...document.querySelectorAll('[data-kind]')];
 function active(kind){selectedKind=kind;tabs.forEach(b=>b.setAttribute('aria-pressed',String(kind===b.dataset.kind)));render();}
 for(const b of tabs)b.addEventListener('click',()=>active(b.dataset.kind));
 [brandFilter,typeFilter].forEach(v=>v.addEventListener('change',render));let t;search.addEventListener('input',()=>{clearTimeout(t);t=setTimeout(render,100);});
 function artwork(s,container){const id=s.id.startsWith('kodak_portra_800_push')?'kodak_portra_800':s.id,im=el('img',{src:'stock/'+id+'.webp',alt:s.name+' 卡面',loading:'lazy',decoding:'async',width:'384',height:'216'},container);im.addEventListener('error',()=>{im.remove();el('span',{class:'cover-fallback',text:s.name},container);},{once:true});}
 function render(){
  if(!snapshot)return;
  const q=search.value.trim().toLocaleLowerCase(),b=brandFilter.value,k=typeFilter.value;
  const results=stocks.filter(s=>(selectedKind==='all'||selectedKind==='film'&&s.stage==='filming'||selectedKind==='printing'&&s.stage==='printing'||selectedKind==='lab'&&s.experimental)&&(!b||brand(s)===b)&&(!k||type(s)===k)&&(!q||[s.name,s.id,speed(s),brandName[brand(s)],words(s),notes.entries[s.id]?.zh].join(' ').toLowerCase().includes(q)));
  archive.replaceChildren();$('#material-count').textContent=results.length+' 个配置 · 共 '+stocks.length+' 个材料';
  const batch=document.createDocumentFragment();results.forEach((s,i)=>{
    const card=el('button',{type:'button',class:'archive-card','aria-label':'查看 '+s.name+' 配置'},batch);card.dataset.id=s.id; if(i<16)card.style.animationDelay=i*10+'ms';
    artwork(s,el('div',{class:'archive-cover'},card));const box=el('div',{class:'archive-card-inner'},card);el('small',{class:'card-index',text:(s.experimental?'LAB · ':brandName[brand(s)]+' · ')+(refs[s.id]?.grade||'—')},box);el('strong',{text:s.name},box);el('small',{text:words(s)+' · '+speed(s)},box);card.onclick=()=>open(s.id,true);
  });if(!results.length)el('p',{class:'error-note',text:'没有符合条件的材料。可以清空搜索或筛选后再试。'},batch);archive.append(batch);
 }
 function row(label,value,parent){const r=el('div',{},parent);el('dt',{text:label},r);el('dd',{text:value==null||value===''?'未登记':String(value)},r);}
 function badge(text,parent){el('span',{text},parent);}
 function links(id,process){const local=process?'processes':'profiles';$('#raw-profile').href='science/'+local+'/'+id+'.json';$('#source-profile').href=repo+snapshot.commit+'/'+root+local+'/'+id+'.json';}
 function drawStock(s){$('#material-heading').textContent=s.name;$('#material-kicker').textContent=s.id+' / '+words(s);
 const d=$('#detail-art');d.replaceChildren();artwork(s,d);const badges=$('#material-badges');badges.replaceChildren();[brandName[brand(s)],words(s),speed(s),basisName[notes.entries[s.id]?.basis]||'模型'].forEach(x=>badge(x,badges));
 const note=notes.entries[s.id]||{};$('#material-description').textContent=note.zh||'历史说明暂缺，请参阅原配置。';const ns=(notes.sources||{})[note.source],a=$('#material-history-source');if(ns&&/^https:\/\//.test(ns.url)){a.href=ns.url;a.textContent=ns.title+' ↗';a.hidden=false;}else a.hidden=true;
 proc.replaceChildren();el('option',{value:s.id,text:'基准模型'},proc);
 const variants=snapshot.processes.filter(id=>id.startsWith(s.id+'_'));variants.forEach(id=>el('option',{value:id,text:id.slice(s.id.length+1).replace(/s$/,' 秒')+' · 显影变体'},proc));$('#process-choice').hidden=!variants.length;
 }
 async function detail(id){const n=++serial,s=selected;if(!s)return;const process=id!==s.id;links(id,process);$('#exact-detail').open=false;$('#exact-json').textContent='读取原始配置…';
 const conf=$('#material-config'),prov=$('#material-provenance');conf.replaceChildren();prov.replaceChildren();['sensitivity','density','dyes','base'].forEach(x=>$('#chart-'+x).textContent='读取曲线…');
 try{
  const p=await json('science/'+(process?'processes':'profiles')+'/'+id+'.json');if(n!==serial||!dialog.open)return;
  const i=p.info,d=p.data,m=p.metadata||{},source=refs[id]||{};
  [
  ['配置 ID',i.stock],['材料类别',i.stage==='printing'?'印放介质':words(s)],['用途 / 载体',i.use+' / '+i.support],['通道模型',i.channel_model==='bw'?'bw · 银盐模型':'color · 彩色模型'],['防光晕',i.antihalation],['默认印材',i.target_print?lookup.get(i.target_print)?.name||i.target_print:'无（可直扫）'],['参考光源',i.reference_illuminant],['观察光源',i.viewing_illuminant],['密度测量体系',i.densitometer],['灵敏度密度阈值 ΔD',i.log_sensitivity_density_over_min],['光谱采样',d.wavelengths?.length+' 点 / '+d.wavelengths?.[0]+'–'+d.wavelengths?.at(-1)+' nm'],['特性曲线采样',d.log_exposure?.length+' 点'],['光谱曝光适配参数',d.hanatos2025_adaptation_surface_params?.length?'存在 · Hanatos2025':'未提供'],['层密度数组',d.density_curves_layers?.length?d.density_curves_layers.length+' 组':'未提供']
  ].forEach(([k,v])=>row(k,v,conf));
  ['sensitivity','density','dyes','base'].forEach(x=>chart(x,$('#chart-'+x),p));
  const terms=source.terms||m.license||'未标注';
  [
   ['数据出处等级',source.grade==='U'?'U · 未在本项目重新分级':source.grade],['数据家族',source.lineage],['建模参考',source.reference],['数据许可',terms],['来源提交',source.revision],['SHA-256',source.sha256],['原始版本',m.version],['版权',m.copyright],['原始数据说明',m.datasource],['派生说明',m.derivation||m.modifications]
  ].filter(([,v])=>v!=null).forEach(([k,v])=>{const note=el('p',{class:'provenance-note'},prov);el('strong',{text:k+'：'},note);note.append(document.createTextNode(String(v)));});
  const warning=el('small',{text:'来源信息及许可保留自配置和校验索引。下载原始 JSON 会保留所有精度；下方仅为格式化显示。'},prov);
  $('#exact-detail').ontoggle=()=>{if($('#exact-detail').open&&n===serial)$('#exact-json').textContent=JSON.stringify(p,null,2);};
 }catch(e){if(n!==serial)return;const msg='配置暂时无法读取。仍可打开固定 Git 源码或下载文件。';conf.textContent=msg;prov.textContent=msg;$('#exact-json').textContent=msg;['sensitivity','density','dyes','base'].forEach(x=>$('#chart-'+x).textContent='未能读取');}
 }
 proc.addEventListener('change',()=>detail(proc.value));
 function open(id,replace){
  const s=lookup.get(id);if(!s)return;lastFocus=document.activeElement;selected=s;if(!dialog.open){previousHash=location.hash.startsWith('#'+id)?'#archive':location.hash;dialog.showModal();}if(replace&&location.hash!=='#'+id)history.replaceState(null,'','#'+id);drawStock(s);detail(id);dialog.scrollTop=0;$('#close-material').focus({preventScroll:true});
 }
 $('#close-material').onclick=()=>dialog.close();
 dialog.addEventListener('click',e=>{if(e.target===dialog){const r=dialog.getBoundingClientRect();if(e.clientX<r.left||e.clientX>r.right||e.clientY<r.top||e.clientY>r.bottom)dialog.close();}});
 dialog.addEventListener('close',()=>{if(dialog.open)return;serial++;if(selected&&location.hash==='#'+selected.id)history.replaceState(null,'',location.pathname+location.search+(previousHash||'#archive'));selected=null;if(lastFocus&&document.contains(lastFocus))lastFocus.focus({preventScroll:true});});
 function fromHash(){const id=location.hash.slice(1);if(lookup.has(id))open(id,false);}
 addEventListener('hashchange',fromHash);
 async function init(){
  try{const [c,n,r,s]=await Promise.all(['science/catalog/stock_catalog.json','science/catalog/stock_field_notes.json','science/catalog/curve_sources.json','science/snapshot.json'].map(json));stocks=c.stocks;notes=n;refs=r.profiles;snapshot=s;lookup=new Map(stocks.map(x=>[x.id,x]));$('#film-total').textContent=stocks.filter(x=>x.stage==='filming').length;$('#paper-total').textContent=stocks.filter(x=>x.stage==='printing').length;Object.entries(brandName).forEach(([k,v])=>el('option',{value:k,text:v},brandFilter));
   const requested=new URLSearchParams(location.search).get('type');active(tabs.find(b=>b.dataset.kind===requested)?requested:'film');fromHash();
  }catch{$('#material-count').textContent='暂时无法加载档案';const p=el('p',{class:'error-note',text:'网络加载失败。可以直接打开 '},archive);el('a',{href:'science/catalog/stock_catalog.json',text:'原始注册表 JSON ↗'},p);}
 }init();
})();
