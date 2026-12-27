/* Resolve only this repository's *current* public official release.
   HTML itself always points to /releases/latest. No build number or stale direct URL
   is retained in storage, offline fallbacks, bfcache restorations, or across sessions. */
(() => {
  'use strict';
  const project='zy839971925-zyy/Argentroom', base='https://github.com/'+project;
  const latest=base+'/releases/latest', api='https://api.github.com/repos/'+project+'/releases/latest';
  const links=[...document.querySelectorAll('[data-release-download]')];
  if (!links.length) return;
  const ttl=60_000;
  let updated=-Infinity, nextCheck=-Infinity, checking=false, generation=0, timer=0;
  function reset() {
    clearTimeout(timer); timer=0;
    for (const el of links) {
      el.href=latest;
      const badge=el.querySelector('[data-release-tag]');
      if (badge) { badge.textContent=''; badge.hidden=true; }
      el.removeAttribute('title');
    }
    updated=-Infinity;
  }
  function official(r) {
    if (!r || r.draft !== false || r.prerelease !== false || typeof r.tag_name!=='string' ||
        !/^v[0-9]+\.[0-9]+\.[0-9]+$/.test(r.tag_name) || !Array.isArray(r.assets)) return null;
    const tag=r.tag_name, name='Argentroom-'+tag+'.apk', url=base+'/releases/download/'+tag+'/'+name;
    if (r.html_url!==base+'/releases/tag/'+tag) return null;
    const matches=r.assets.filter(a=>a && a.name===name && a.browser_download_url===url && a.state==='uploaded' && a.size>0);
    return matches.length===1 ? {url,tag} : null;
  }
  async function check(force=false) {
    const now=performance.now();
    if (checking || (!force && now<nextCheck) || document.visibilityState==='hidden') return;
    nextCheck=now+15_000; checking=true; const id=++generation;
    let abort, timeout;
    try {
      abort=new AbortController(); timeout=setTimeout(()=>abort.abort(),16_000);
      // Minute-scoped metadata also avoids a stale response from an intermediary cache. The
      // unversioned Release link stays clickable while slower mobile networks resolve it.
      const res=await fetch(api+'?window='+Math.floor(Date.now()/ttl),{signal:abort.signal,redirect:'error',cache:'no-store',credentials:'omit',referrerPolicy:'no-referrer'});
      if (!res.ok) return;
      const current=official(await res.json());
      if (!current || generation!==id) return;
      for(const el of links) {
        el.href=current.url; el.title='GitHub 官方 APK · '+current.tag;
        const badge=el.querySelector('[data-release-tag]');
        if (badge){badge.textContent=current.tag;badge.hidden=false;}
      }
      updated=performance.now(); nextCheck=updated+ttl;
      timer=setTimeout(()=>{reset();},ttl);
    } catch { /* Signed assets are never guessed. The latest Release page remains usable. */ }
    finally { clearTimeout(timeout); if(generation===id)checking=false; }
  }
  function fresh() {
    if (performance.now()-updated>=ttl) reset();
    check();
  }
  for(const el of links) for(const event of ['focus','pointerenter','pointerdown','click','contextmenu','auxclick'])
    el.addEventListener(event,fresh,{passive:true});
  addEventListener('pagehide',()=>{generation++;checking=false;reset();});
  addEventListener('pageshow',e=>{if(e.persisted){reset();check(true);}});
  document.addEventListener('visibilitychange',()=>{
    if(document.visibilityState==='visible'){fresh();}
  });
  check();
})();
