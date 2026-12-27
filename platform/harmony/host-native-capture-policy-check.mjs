// SPDX-License-Identifier: GPL-3.0-or-later
import assert from 'node:assert/strict';
import fs from 'node:fs';import os from 'node:os';import path from 'node:path';import{pathToFileURL}from'node:url';
const dir=fs.mkdtempSync(path.join(os.tmpdir(),'ar-camera-policy-'));
try {
 const src=new URL('./entry/src/main/ets/model/NativeCapturePolicy.ets',import.meta.url);
 const file=path.join(dir,'policy.ts');fs.copyFileSync(src,file);
 const {selectPhotoProfile,selectPreviewProfile,nativeCapturePlan,fitSurface,exposureRange,exposureRequest,exposureLabel}=await import(pathToFileURL(file).href);
 const p=(format,width,height)=>({format,width,height});
 const photo=[p(2000,4000,3000),p(2000,8000,6000),p(4,4000,3000),p(4,8192,6144),p(4,10000,10000),p(5,8000,6000),p(4,0,6000)];
 const preview=[p(1003,1920,1080),p(1003,1600,1200),p(1003,4000,3000),p(2002,1600,1200)];
 assert.equal(selectPhotoProfile(photo,2000,false),0);assert.equal(selectPhotoProfile(photo,2000,true),1);
 assert.equal(selectPhotoProfile(photo,4,false),2);assert.equal(selectPhotoProfile(photo,4,true),3);
 assert.equal(selectPhotoProfile(photo,5,true),-1);assert.equal(selectPhotoProfile(photo.filter(x=>x.format===2000),4,true),-1);
 assert.equal(selectPhotoProfile([photo[3]],4,false),0);assert.equal(selectPhotoProfile([photo[4]],4,true),-1);
 assert.equal(selectPhotoProfile([p(4,1.1,2)],4,false),-1);
 assert.equal(selectPreviewProfile(preview,photo[3]),1);assert.equal(selectPreviewProfile([preview[2]],photo[2]),-1);
 assert.equal(selectPreviewProfile([preview[3]],photo[2]),-1);
 assert.deepEqual(nativeCapturePlan(photo,preview,4,true),{photoIndex:3,previewIndex:1});
 assert.deepEqual(nativeCapturePlan([],preview,4,true),{photoIndex:-1,previewIndex:-1});
 assert.deepEqual(fitSurface(400,800,1600,1200,90),{width:400,height:533});
 assert.deepEqual(fitSurface(1000,600,1600,1200,0),{width:800,height:600});
 assert.deepEqual(fitSurface(1000,600,1600,1200,270),{width:450,height:600});
 assert.deepEqual(fitSurface(0,600,1600,1200,0),{width:1,height:1});
 const range=exposureRange([-2,2],0.5);assert.deepEqual(range,{minimum:-2,maximum:2,actual:0.5});
 assert.equal(exposureRange([],0),undefined);assert.equal(exposureRange([2,-2],0),undefined);assert.equal(exposureRange([-2,2],3),undefined);assert.equal(exposureRange([-2,2],NaN),undefined);
 assert.equal(exposureRequest(range,5),2);assert.equal(exposureRequest(range,-5),-2);assert.equal(exposureRequest(range,NaN),undefined);assert.equal(exposureLabel(-0.001),'+0.0 EV');
 console.log('PASS 26 policy assertions: actual enumerated format and pixel ceiling, no automatic RAW fallthrough/XDRAW, preview allocation cap, rotation-aware aspect fit. Synthetic capability fixtures only.');
} finally {fs.rmSync(dir,{recursive:true,force:true});}
