// SPDX-License-Identifier: GPL-3.0-or-later
// Actual production N-API and physical spectral renderer, not ArkUI/device claim.
import fs from 'node:fs';import os from 'node:os';import path from 'node:path';import assert from 'node:assert/strict';
import {createRequire} from 'node:module';import{createHash}from'node:crypto';
const [addon,assets,source]=process.argv.slice(2);
const native=createRequire(import.meta.url)(path.resolve(addon));
const root=fs.mkdtempSync(path.join(os.tmpdir(),'ar-edr-native-'));
const sha=x=>createHash('sha256').update(x).digest('hex');
try{
 const routing=JSON.parse(fs.readFileSync(new URL('../../app/src/main/assets/silverphase/stock_catalog.json',import.meta.url),'utf8')).stocks;
 const films=routing.filter(x=>x.stage==='filming'),papers=routing.filter(x=>x.stage==='printing'),byId=new Map(papers.map(x=>[x.id,x]));
 const table=new Map(papers.map(p=>[p.id,JSON.parse(fs.readFileSync(path.join(assets,'profiles',p.id+'.json'),'utf8')).data.edr_tone_map]));
 let queries=0,active=0;
 for(const f of films){
   for(const p of [null,...papers]){
     const actual=native.supportsPrintHighlightExpansion(f.id,p?.id??'');
     const paper=p??byId.get(f.targetPrint),t=table.get(paper?.id);
     const expected=f.type==='negative'&&f.channelModel==='color'&&paper?.channelModel==='color'&&t?.version===1&&t.target_log2_y.length>=2;
     assert.equal(actual,expected,f.id+'/'+(p?.id??'default'));
     queries++;if(actual)active++;
   }
 }
 assert.equal(native.supportsPrintHighlightExpansion('not-a-stock',''),false);
 assert.equal(native.supportsPrintHighlightExpansion('kodak_portra_400','not-a-paper'),false);
 const sourceHash=sha(fs.readFileSync(source));assert.equal(sourceHash,'50bc64ee8cfbbfb6c0531e29ab428ff985506a16fe2d1d2e74656f21b54505f6');
 native.configure(assets);
 const base={film:'kodak_portra_400',paperID:'kodak_2383',filmEV:.5,paperEV:0,highlights:-15,shadows:25,whites:0,blacks:0,
  halo:.75,headroom:3,fast:true,grain:false,autoExposure:true,rawWhiteBalance:3,rawTemperature:4200,rawTint:1.15};
 async function render(recipe){const p=await native.renderRaw(source,root,true,350000,1400*1024*1024,recipe,false,false);
  assert.equal(p.processedBits,16);assert.equal(p.reference.byteLength,0);return Buffer.from(p.rgba);}
 const legacy=await render(base),off=await render({...base,printHighlightExpansion:false}),on=await render({...base,printHighlightExpansion:true});
 assert.deepEqual(legacy,off);assert.notDeepEqual(off,on);assert.deepEqual(on,await render({...base,printHighlightExpansion:true}));
 for(const [film,paperID] of [['fujifilm_velvia_100','kodak_2383'],['kodak_tri_x_400','ilford_multigrade_iv_rc']]){
  const recipe={...base,film,paperID};
  assert.deepEqual(await render({...recipe,printHighlightExpansion:false}),await render({...recipe,printHighlightExpansion:true}));
 }
 assert.equal(sha(fs.readFileSync(source)),sourceHash);
 console.log(JSON.stringify({queries,active,sourceHash,actualNativeRGBA:off.length,legacyOffSHA:sha(off),enabledSHA:sha(on),
  legacyExact:true,reversalSilverBypassExact:true,realOpticalEDREffect:true}));
}finally{fs.rmSync(root,{recursive:true,force:true});}
