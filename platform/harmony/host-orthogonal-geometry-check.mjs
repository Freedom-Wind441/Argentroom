// SPDX-License-Identifier: GPL-3.0-or-later
// The current and exact pre-turn N-API bridges link the same real CPU engine.
// Actual file fixtures are supplied externally; no camera sample is embedded.
import fs from 'node:fs';import path from 'node:path';import os from 'node:os';
import assert from 'node:assert/strict';import {createRequire} from 'node:module';import {createHash} from 'node:crypto';
const [candidate,baseline,assets,packagePath,jpegPixels,outputDirectory]=process.argv.slice(2);
const require=createRequire(import.meta.url);
const native=require(path.resolve(candidate)),old=require(path.resolve(baseline));
const sha=b=>createHash('sha256').update(b).digest('hex');
const buffer=b=>b.buffer.slice(b.byteOffset,b.byteOffset+b.byteLength);
const root=fs.mkdtempSync(path.join(os.tmpdir(),'ar-turn-'));
const originalPackage=fs.readFileSync(packagePath),origPackageHash=sha(originalPackage);
assert.equal(originalPackage.subarray(0,8).toString('hex'),'41524750524f4a01');
const headerLength=originalPackage.readUInt32BE(8),manifest=originalPackage.subarray(12,12+headerLength),
 raw=originalPackage.subarray(12+headerLength,-32);
assert.equal(sha(originalPackage.subarray(0,-32)),originalPackage.subarray(-32).toString('hex'));
const projection=native.inspectProject(buffer(manifest));
assert.equal(projection.sourceSha256,sha(raw));assert.equal(projection.sourceBytes,raw.length);
assert.equal(projection.rotation,90);assert.equal(projection.recipe.manualRotation,90);
assert.equal(projection.geometryPending,false);assert(projection.raw);
const source=path.join(root,'original.dng');fs.writeFileSync(source,raw,{flag:'wx'});
const jpeg=fs.readFileSync(jpegPixels),jw=504,jh=378;assert.equal(jpeg.length,jw*jh*4);
const rotate=(rgba,w,h,d)=>{
 const dw=d===90||d===270?h:w,dh=d===90||d===270?w:h;
 const out=Buffer.allocUnsafe(dw*dh*4);
 for(let y=0;y<dh;y++)for(let x=0;x<dw;x++){
  let sx=x,sy=y;
  if(d===90){sx=y;sy=h-1-x;}
  else if(d===180){sx=w-1-x;sy=h-1-y;}
  else if(d===270){sx=w-1-y;sy=x;}
  rgba.copy(out,(y*dw+x)*4,(sy*w+sx)*4,(sy*w+sx+1)*4);
 }
 return {pixels:out,width:dw,height:dh};
};
const bytes=r=>Buffer.from(r.rgba),ref=r=>Buffer.from(r.reference);
const same=(a,b)=>{assert.equal(a.width,b.width);assert.equal(a.height,b.height);assert.deepEqual(bytes(a),bytes(b));assert.deepEqual(ref(a),ref(b))};
native.configure(assets);old.configure(assets);
const base={...projection.recipe,manualRotation:0,grain:false,fast:true,creativeTemperature:0,creativeTint:0};
const crop={...base,cropActive:true,cropCenterX:.38,cropCenterY:.57,cropSizeX:.47,cropSizeY:.37};
try{
 // Real decoded JPEG and actual native film process. No user turn must
 // match the pinned pre-turn bridge, including reference.
 for(const encoding of [0,1,2,3]){
   const a=await native.renderRgba(buffer(jpeg),jw,jh,base,encoding,true,false);
   const b=await old.renderRgba(buffer(jpeg),jw,jh,base,encoding,true,false);
   same(a,b);
 }
 let compared=0,comparedBytes=0;
 for(const encoding of [0,1,2,3])for(const turn of [90,180,270]){
   const explicit=rotate(jpeg,jw,jh,turn);
   const recipe={...crop,manualRotation:turn,creativeTemperature:encoding?17:0,creativeTint:encoding?-9:0};
   const actual=await native.renderRgba(buffer(jpeg),jw,jh,recipe,encoding,true,false);
   const expected=await native.renderRgba(buffer(explicit.pixels),explicit.width,explicit.height,
       {...recipe,manualRotation:0},encoding,true,false);
   same(actual,expected);compared++;comparedBytes+=bytes(actual).length+ref(actual).length;
 }
 const ar=recipe=>native.renderRaw(source,root,true,350000,1400*1024*1024,recipe,true,false);
 const a=await ar(base),b=await old.renderRaw(source,root,true,350000,1400*1024*1024,base,true,false);
 same(a,b);assert.equal(a.processedBits,16);
 for(const turn of [90,180,270]){
   const r=await ar({...base,manualRotation:turn});
   const expected=rotate(ref(a),a.refWidth,a.refHeight,turn);
   assert.equal(r.refWidth,expected.width);assert.equal(r.refHeight,expected.height);
   assert.deepEqual(ref(r),expected.pixels);
   assert.equal(r.width,r.refWidth);assert.equal(r.height,r.refHeight);
   same(r,await ar({...base,manualRotation:turn}));
   assert.equal(r.processedBits,16);
 }
 // Actual imported 90° recipe, not manually synthesized orientation.
 const imported=await ar(projection.recipe);
 assert.equal(imported.processedBits,16);
 const rawReference90=rotate(ref(a),a.refWidth,a.refHeight,90);
 assert.equal(imported.refWidth,rawReference90.width);assert.equal(imported.refHeight,rawReference90.height);
 assert.deepEqual(ref(imported),rawReference90.pixels);
 // Create a portable derivative of exactly this genuine Android input.
 const target={...projection.recipe,manualRotation:180,cropActive:true,
     cropCenterX:.38,cropCenterY:.57,cropSizeX:.47,cropSizeY:.37};
 const changed=Buffer.from(native.deriveProjectManifest(buffer(manifest),target,a.sourceWidth,a.sourceHeight));
 const next=native.inspectProject(buffer(changed));
 assert.equal(next.rotation,180);assert.equal(next.recipe.manualRotation,180);assert.equal(next.recipe.cropActive,true);
 assert.equal(next.sourceSha256,projection.sourceSha256);
 const check=JSON.parse(changed),prior=JSON.parse(manifest);
 const input=check.recipe.input;assert.equal(input.crop,true);assert.deepEqual(input.cropCenter,[.38,.57]);assert.deepEqual(input.cropSize,[.47,.37]);
 const expected=structuredClone(prior);expected.rotation=180;expected.recipe.input.crop=true;
 expected.recipe.input.cropCenter=[.38,.57];expected.recipe.input.cropSize=[.47,.37];
 assert.deepEqual(check,expected);
 assert.throws(()=>native.validateRecipe({...base,manualRotation:45}));
 const invalid=Buffer.from(JSON.stringify({...prior,rotation:45}));
 assert.throws(()=>native.inspectProject(buffer(invalid)));
 const straighten=structuredClone(prior);straighten.recipe.input.straighten=2.5;
 const omitted=native.inspectProject(buffer(Buffer.from(JSON.stringify(straighten))));
 assert.equal(omitted.geometryPending,true);
 assert.throws(()=>native.deriveProjectManifest(buffer(Buffer.from(JSON.stringify(straighten))),target,a.sourceWidth,a.sourceHeight));
 const missing={...projection.recipe};delete missing.manualRotation;missing.filmEV=1;
 assert.throws(()=>native.deriveProjectManifest(buffer(manifest),missing,a.sourceWidth,a.sourceHeight));
 const len=Buffer.alloc(4);len.writeUInt32BE(changed.length);
 const body=Buffer.concat([originalPackage.subarray(0,8),len,changed,raw]);
 const out=Buffer.concat([body,Buffer.from(sha(body),'hex')]);
 const output=path.join(outputDirectory,'orthogonal-180-crop.argentroom');fs.writeFileSync(output,out,{flag:'wx'});
 assert.equal(sha(fs.readFileSync(source)),projection.sourceSha256);
 assert.equal(sha(fs.readFileSync(packagePath)),origPackageHash);
 console.log(JSON.stringify({defaultBridgeZeroExact:5,explicitRotatedJPEGGroups:compared,
    explicitRotatedJPEGAndReferenceBytes:comparedBytes,realRawUncropped:{source:a.sourceWidth+'x'+a.sourceHeight,
    proxy:a.refWidth+'x'+a.refHeight,bits:a.processedBits,allThreeReferencesExact:true},
    genuineAndroidImported:{rotation:90,film:projection.recipe.film,width:imported.width,height:imported.height,reference:sha(ref(imported))},
    derived:{rotation:next.rotation,sha:sha(out),sourceSha:next.sourceSha256,byteSize:out.length},
    unchangedOriginal:true,invalidAnglesAndPendingGeometryRejected:true}));
}finally{native.releasePreview();old.releasePreview();fs.rmSync(root,{recursive:true,force:true})}
