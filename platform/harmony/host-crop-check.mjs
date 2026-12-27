// SPDX-License-Identifier: GPL-3.0-or-later
// Standard Node-API native host acceptance, not an ArkUI/device run.
import {createRequire} from 'node:module';
import {readFileSync,mkdtempSync,rmSync} from 'node:fs';
import {tmpdir} from 'node:os';
import path from 'node:path';
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
const [oldNode,newNode,assets,source]=process.argv.slice(2);
const require=createRequire(import.meta.url);
const previous=require(path.resolve(oldNode)),candidate=require(path.resolve(newNode));
const sha=x=>createHash('sha256').update(Buffer.from(x)).digest('hex');
const original=sha(readFileSync(source));
const root=mkdtempSync(path.join(tmpdir(),'native-crop-'));
try{
  previous.configure(assets);candidate.configure(assets);
  const recipe={film:'kodak_portra_400',paperID:'kodak_2383',filmEV:.5,paperEV:0,
    highlights:-15,shadows:25,whites:0,blacks:0,halo:.75,headroom:3,fast:true,grain:false,autoExposure:true,
    rawWhiteBalance:3,rawTemperature:4200,rawTint:1.15,frameFormat:'',frameFog:0,frameLeaks:0};
  const old=await previous.renderRaw(source,root,true,500000,1400000000,recipe,true);
  const unchanged=await candidate.renderRaw(source,root,true,500000,1400000000,recipe,true);
  assert.deepEqual(old.rgba,unchanged.rgba);
  assert.deepEqual(old.reference,unchanged.reference);
  const crop={...recipe,cropActive:true,cropCenterX:.5,cropCenterY:.5,cropSizeX:.294,cropSizeY:.22};
  const a=await candidate.renderRaw(source,root,true,500000,1400000000,crop,true);
  const b=await candidate.renderRaw(source,root,true,500000,1400000000,crop,true);
  assert.deepEqual(a.rgba,b.rgba);assert.deepEqual(a.reference,b.reference);
  assert.equal(a.width,a.refWidth);assert.equal(a.height,a.refHeight);assert.equal(a.referenceEncoding,0);
  assert.ok(a.width*a.height<=500000&&a.width*a.height>450000);
  const moved=await candidate.renderRaw(source,root,true,500000,1400000000,{...crop,cropCenterX:.66},true);
  assert.notEqual(sha(a.reference),sha(moved.reference));
  assert.equal(moved.width,a.width);assert.equal(moved.height,a.height);
  const reset=await candidate.renderRaw(source,root,true,500000,1400000000,recipe,true);
  assert.deepEqual(unchanged.rgba,reset.rgba);assert.deepEqual(unchanged.reference,reset.reference);
  const w=127,h=95,bytes=new Uint8Array(w*h*4);
  for(let i=0;i<w*h;i++) {bytes[i*4]=i%251;bytes[i*4+1]=(i*11)%255;bytes[i*4+2]=(i*7)%255;bytes[i*4+3]=255}
  const jpeg=await candidate.renderRgba(bytes.buffer,w,h,crop,2,true);
  const rect=candidate.cropRect(w,h,crop.cropCenterX,crop.cropCenterY,crop.cropSizeX,crop.cropSizeY);
  const expected=new Uint8Array(rect.width*rect.height*4);
  for(let y=0;y<rect.height;y++){
    const start=((rect.y+y)*w+rect.x)*4;
    expected.set(bytes.subarray(start,start+rect.width*4),y*rect.width*4);
  }
  assert.equal(jpeg.referenceEncoding,2);assert.equal(jpeg.refWidth,rect.width);assert.equal(jpeg.refHeight,rect.height);
  assert.deepEqual(new Uint8Array(jpeg.reference),expected);
  assert.equal(sha(readFileSync(source)),original);
  console.log('PASS no-crop old/new raw render and reference byte-identical; actual deep crop '+a.width+'x'+a.height+
    '; center shift; exact reset; P3 cropped reference bytes unchanged '+jpeg.refWidth+'x'+jpeg.refHeight+'; source SHA unchanged');
} finally {
  previous.releasePreview();candidate.releasePreview();rmSync(root,{recursive:true,force:true});
}
