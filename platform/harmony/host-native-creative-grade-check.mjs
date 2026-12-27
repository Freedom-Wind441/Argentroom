// SPDX-License-Identifier: GPL-3.0-or-later
// Actual N-API physical output plus display grade on real RAW. The independent
// Kotlin oracle compares identical FP32 frame outputs in its own test.
import fs from 'node:fs';import os from 'node:os';import path from 'node:path';import assert from 'node:assert/strict';
import {createRequire} from 'node:module';import{createHash}from'node:crypto';
const [addon,assets,source]=process.argv.slice(2),native=createRequire(import.meta.url)(path.resolve(addon));
const root=fs.mkdtempSync(path.join(os.tmpdir(),'ar-native-grade-'));
const sha=x=>createHash('sha256').update(x).digest('hex');
try{
 const sourceHash=sha(fs.readFileSync(source));assert.equal(sourceHash,'50bc64ee8cfbbfb6c0531e29ab428ff985506a16fe2d1d2e74656f21b54505f6');
 native.configure(assets);
 const base={film:'kodak_portra_400',paperID:'kodak_2383',filmEV:.5,paperEV:0,highlights:-15,shadows:25,whites:0,blacks:0,
  halo:.75,headroom:3,fast:true,grain:false,autoExposure:true,rawWhiteBalance:3,rawTemperature:4200,rawTint:1.15};
 const neutral={...base,gradeSaturation:0,gradeVibrance:0,gradeGamut:0};
 async function render(recipe){const p=await native.renderRaw(source,root,true,350000,1400*1024*1024,recipe,false,false);
  assert.equal(p.processedBits,16);return {w:p.width,h:p.height,rgba:Buffer.from(p.rgba)};}
 const old=await render(base);assert.deepEqual(old,await render(neutral));
 const variants=[{...neutral,gradeSaturation:-100},{...neutral,gradeVibrance:60},{...neutral,gradeGamut:100},
  {...neutral,gradeSaturation:28,gradeVibrance:-19,gradeGamut:53}];
 const results=[];
 for(const recipe of variants){const got=await render(recipe);assert.notDeepEqual(got,old);assert.deepEqual(got,await render(recipe));
  results.push({sha:sha(got.rgba),w:got.w,h:got.h});}
 assert.equal(new Set(results.map(x=>x.sha)).size,variants.length);
 assert.deepEqual(old,await render(base));assert.equal(sha(fs.readFileSync(source)),sourceHash);
 assert.throws(()=>native.validateRecipe({...base,gradeSaturation:10}));
 assert.throws(()=>native.validateRecipe({...neutral,gradeVibrance:101}));
 console.log(JSON.stringify({actualNativeGrade:results,legacyNeutralExact:true,sourceUnchanged:true,invalidRejected:true}));
}finally{fs.rmSync(root,{recursive:true,force:true});}
