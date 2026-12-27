// SPDX-License-Identifier: GPL-3.0-or-later
import assert from 'node:assert/strict';import fs from 'node:fs';
import os from 'node:os';import path from 'node:path';import{createRequire}from'node:module';
const require=createRequire(import.meta.url);
const [oldAddon,currentAddon,assets,dng,jpeg]=process.argv.slice(2);
const a=require(path.resolve(oldAddon)),b=require(path.resolve(currentAddon));
a.configure(assets);b.configure(assets);
const root=fs.mkdtempSync(path.join(os.tmpdir(),'ar-development-'));
const base={film:'lab_double_x',paperID:'lab_print_2302',filmEV:.4,highlights:0,shadows:0,whites:0,blacks:0,paperEV:0,halo:1,headroom:4,fast:true,grain:false,autoExposure:true,outputRoute:1};
const short={...base,filmDevelopmentSeconds:240,printDevelopmentSeconds:120};
const long={...base,filmDevelopmentSeconds:720,printDevelopmentSeconds:540};
const standard={...base,filmDevelopmentSeconds:390,printDevelopmentSeconds:300};
const eq=(a,b)=>assert.deepEqual(Buffer.from(a.rgba),Buffer.from(b.rgba));
const different=(a,b)=>assert.notDeepEqual(Buffer.from(a.rgba),Buffer.from(b.rgba));
try{
 assert.deepEqual(b.developmentChoices(0),[240,300,390,540,720]);
 assert.deepEqual(b.developmentChoices(1),[120,210,300,420,540]);
 for(const route of [0,1,2,3]){
   assert.equal(b.supportsDevelopment('lab_double_x','',route,0),true);
   assert.equal(b.supportsDevelopment('lab_double_x','',route,1),route<=1);
   assert.equal(b.supportsDevelopment('lab_double_x','ilford_multigrade_iv_rc',route,1),false);
   assert.equal(b.supportsDevelopment('kodak_double_x_5222','lab_print_2302',route,0),false);
   assert.equal(b.supportsDevelopment('kodak_double_x_5222','lab_print_2302',route,1),route<=1);
 }
 assert.equal(b.supportsDevelopment('fujifilm_velvia_100','',0,1),false);
 assert.throws(()=>b.developmentChoices(2));
 const data=fs.readFileSync(jpeg);
 let compared=0;
 for(const render of [
   (m,r)=>m.renderRgba(Uint8Array.from(data).buffer,504,378,r,1,true),
   (m,r)=>m.renderRaw(dng,root,true,350000,1400*1024*1024,r,true)]){
    const previous=await render(a,base),current=await render(b,base),center=await render(b,standard);
    eq(previous,current);eq(center,current);
    const fast=await render(b,short),slow=await render(b,long);
    different(fast,slow);different(fast,current);different(slow,current);
    assert.deepEqual(Buffer.from(fast.reference),Buffer.from(slow.reference));
    for(const route of [2,3]){
      const p=await render(b,{...short,outputRoute:route});
      const q=await render(b,{...short,outputRoute:route,printDevelopmentSeconds:540});
      eq(p,q);
    }
    const ordinary={...short,film:'kodak_portra_400',paperID:'kodak_2383'};
    const dormant=await render(b,ordinary),untimed=await render(a,{...base,film:ordinary.film,paperID:ordinary.paperID});
    eq(dormant,untimed);
    compared+=current.rgba.byteLength+fast.rgba.byteLength+slow.rgba.byteLength;
 }
 for(const r of [{...base,filmDevelopmentSeconds:240},{...short,filmDevelopmentSeconds:241},
  {...short,printDevelopmentSeconds:1},{...short,printDevelopmentSeconds:120.5}]){
    assert.throws(()=>b.validateRecipe(r));
    assert.throws(()=>b.renderRgba(Uint8Array.from(data).buffer,504,378,r,1));
 }
 console.log(JSON.stringify({comparedRGBABytes:compared,actualRawAndJPEG:true,oldDefaultExact:true,
   centerExact:true,shortLongDiffer:true,sourceReferencesExact:true,dormantPrintRoutesExact:true,
   dormantMaterialExact:true,actualCatalogFamilies:true,invalidRejected:true}));
}finally{fs.rmSync(root,{recursive:true,force:true});}
