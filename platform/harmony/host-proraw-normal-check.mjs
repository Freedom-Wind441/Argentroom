// SPDX-License-Identifier: GPL-3.0-or-later
// Ordinary genuine CC0 camera-file compatibility only. Standard N-API host.
import {createRequire} from 'node:module';
import {readFileSync,mkdtempSync,rmSync} from 'node:fs';
import {tmpdir} from 'node:os';
import path from 'node:path';
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
const [oldNode,newNode,assets,samples]=process.argv.slice(2);
const require=createRequire(import.meta.url),old=require(path.resolve(oldNode)),now=require(path.resolve(newNode));
const root=mkdtempSync(path.join(tmpdir(),'proraw-normal-'));
const hash=bytes=>createHash('sha256').update(Buffer.from(bytes)).digest('hex');
const recipe={film:'kodak_portra_400',paperID:'kodak_2383',filmEV:0,paperEV:0,highlights:0,shadows:0,
 whites:0,blacks:0,halo:1,headroom:4,fast:true,grain:false,autoExposure:true,rawWhiteBalance:0,rawTemperature:6504,rawTint:1};
const compare=async(source,wb)=>{
  const r={...recipe,rawWhiteBalance:wb,rawTemperature:4200,rawTint:1.15};
  const a=await old.renderRaw(source,root,true,350000,1400000000,r,true);
  const b=await now.renderRaw(source,root,true,350000,1400000000,r,true);
  assert.deepEqual(a.rgba,b.rgba);assert.deepEqual(a.reference,b.reference);
  assert.equal(a.effectiveBits,b.effectiveBits);assert.equal(a.processedBits,b.processedBits);
};
try{
  old.configure(assets);now.configure(assets);
  for(const name of ['iphone_xs.dng','pixel6pro.dng','sony_a7iii.arw']){
    const source=path.join(samples,name),before=hash(readFileSync(source));
    for(const wb of [0,3,4])await compare(source,wb);
    assert.equal(hash(readFileSync(source)),before);
    console.log('PASS ordinary',name,'AsShot / Custom / experimental calibrated RAW old-new byte-identical');
  }
  const source=path.join(samples,'iphone12pro.dng'),before=hash(readFileSync(source));
  assert.equal(before,'e91e77a4533ed7cce551d83330676ea5c47dd5e55fb38adda7819366afdbdfc2');
  const preview=await now.renderRaw(source,root,true,500000,1400000000,recipe,true);
  assert.equal(preview.storedBits,12);assert.equal(preview.linearizationValues,1455);
  assert.equal(preview.linearizedMaximum,65535);assert.equal(preview.effectiveBits,11);assert.equal(preview.processedBits,16);
  const repeat=await now.renderRaw(source,root,true,500000,1400000000,recipe,true);
  assert.deepEqual(preview.rgba,repeat.rgba);assert.deepEqual(preview.reference,repeat.reference);
  const calibrated=await now.renderRaw(source,root,true,500000,1400000000,{...recipe,rawWhiteBalance:4},true);
  assert.deepEqual(preview.rgba,calibrated.rgba);assert.deepEqual(preview.reference,calibrated.reference);
  const full=await now.renderRaw(source,root,false,3000000,1400000000,recipe,false);
  assert.equal(full.sourceWidth,3024);assert.equal(full.sourceHeight,4032);
  assert.ok(full.width*full.height<=3000000&&full.width*full.height>preview.width*preview.height);
  assert.equal(hash(readFileSync(source)),before);
  console.log('PASS genuine normal iPhone12 Pro DNG 12-bit stored / 1455 distinct values / 11 effective / 16-bit processing / '+
    'no Bayer calibration applied / full actual '+full.width+'x'+full.height+' / original hash unchanged');
}finally{
 old.releasePreview();now.releasePreview();rmSync(root,{recursive:true,force:true});
}
