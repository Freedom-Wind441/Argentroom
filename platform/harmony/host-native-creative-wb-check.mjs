// SPDX-License-Identifier: GPL-3.0-or-later
// Actual production N-API: genuine RAW and decoded, color-tagged JPEG.
import fs from 'node:fs';import os from 'node:os';import path from 'node:path';
import assert from 'node:assert/strict';import {createRequire} from 'node:module';import {createHash} from 'node:crypto';
const [addon,assets,source,jpeg]=process.argv.slice(2),native=createRequire(import.meta.url)(path.resolve(addon));
const root=fs.mkdtempSync(path.join(os.tmpdir(),'ar-native-wb-')),sha=x=>createHash('sha256').update(x).digest('hex');
try{
 const sourceHash=sha(fs.readFileSync(source));assert.equal(sourceHash,'50bc64ee8cfbbfb6c0531e29ab428ff985506a16fe2d1d2e74656f21b54505f6');
 native.configure(assets);
 const base={film:'kodak_portra_400',paperID:'kodak_2383',filmEV:.5,paperEV:0,highlights:-15,shadows:25,whites:0,blacks:0,
  halo:.75,headroom:3,fast:true,grain:false,autoExposure:true,rawWhiteBalance:3,rawTemperature:4200,rawTint:1.15};
 const neutral={...base,creativeTemperature:0,creativeTint:0},warm={...base,creativeTemperature:35,creativeTint:-20},
 cold={...base,creativeTemperature:-35,creativeTint:20};
 async function render(recipe,cap=350000,preview=true){
  const p=await native.renderRaw(source,root,preview,cap,1400*1024*1024,recipe,true,false);
  assert.equal(p.processedBits,16);return {w:p.width,h:p.height,retained:p.linearBufferPixels,rgba:Buffer.from(p.rgba),ref:Buffer.from(p.reference)};
 }
 const old=await render(base);assert.equal(old.retained,old.w*old.h);assert(old.retained<2000000);assert.deepEqual(old,await render(neutral));
 const a=await render(warm),b=await render(cold);
 assert.notDeepEqual(a.rgba,old.rgba);assert.notDeepEqual(a.rgba,b.rgba);
 assert.deepEqual(a.ref,old.ref);assert.deepEqual(b.ref,old.ref);assert.deepEqual(old,await render(base));
 assert.deepEqual(a,await render(warm));
 // Real 3x-class crop, actual deep source greater than the safe borrowed
 // limit. It must consume, release the cache alias, and re-decode from
 // original rather than apply creative WB twice.
 const crop={cropActive:true,cropCenterX:.5,cropCenterY:.5,cropSizeX:.32,cropSizeY:.32};
 const deep0=await render({...neutral,...crop}),deep=await render({...warm,...crop});
 assert(deep.retained>2000000);assert.deepEqual(deep.ref,deep0.ref);
 assert.notDeepEqual(deep.rgba,deep0.rgba);assert.deepEqual(deep,await render({...warm,...crop}));
 assert.deepEqual(deep0,await render({...base,...crop}));
 console.log(JSON.stringify({realDeepCrop:{retained:deep.retained,w:deep.w,h:deep.h,warm:sha(deep.rgba),
 reference:sha(deep.ref),redecodedSame:true,neutralRestored:true}}));
 // The scene JPEG is independently decoded, with actual embedded sRGB ICC.
 const data=fs.readFileSync(jpeg);assert.equal(data.length,504*378*4);
 const original=Buffer.from(data);
 async function jpegRender(recipe,encoding){return await native.renderRgba(data.buffer.slice(data.byteOffset,data.byteOffset+data.byteLength),504,378,recipe,encoding,true,false);}
 const j=await jpegRender(neutral,1),jWarm=await jpegRender(warm,1),jCold=await jpegRender(cold,1);
 assert.notDeepEqual(Buffer.from(j.rgba),Buffer.from(jWarm.rgba));assert.notDeepEqual(Buffer.from(jCold.rgba),Buffer.from(jWarm.rgba));
 assert.deepEqual(Buffer.from(j.reference),original);assert.deepEqual(Buffer.from(jWarm.reference),original);
 assert.deepEqual(Buffer.from(jCold.reference),original);assert.deepEqual(data,original);
 assert.deepEqual(Buffer.from((await jpegRender(warm,0)).rgba),Buffer.from((await jpegRender(neutral,0)).rgba));
 assert.equal(sha(fs.readFileSync(source)),sourceHash);
 assert.throws(()=>native.validateRecipe({...base,creativeTemperature:10}));
 assert.throws(()=>native.validateRecipe({...warm,creativeTint:101}));
 console.log(JSON.stringify({actualNAPIWB:{raw:{width:a.w,height:a.h,warm:sha(a.rgba),cold:sha(b.rgba),reference:sha(a.ref)},
 jpeg:{warm:sha(Buffer.from(jWarm.rgba)),cold:sha(Buffer.from(jCold.rgba)),reference:sha(original)}},
  existingNeutralExact:true,legacySDRDormant:true,rawReferencePreserved:true,jpegReferencePreserved:true,sourceUnchanged:true,invalidRejected:true}));
}finally{fs.rmSync(root,{recursive:true,force:true});}
