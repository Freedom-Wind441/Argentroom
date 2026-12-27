// SPDX-License-Identifier: GPL-3.0-or-later
// Actual native output ownership A/B. Use with --expose-gc, and compile
// the addon with AR_NAPI_OUTPUT_DIAGNOSTICS. Forced copy is a separate build.
import {createRequire} from 'node:module';
import {readFileSync,mkdtempSync,rmSync} from 'node:fs';
import path from 'node:path';
import os from 'node:os';
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
const [addon,assets,source,mode]=process.argv.slice(2),external=mode==='external';
const native=createRequire(import.meta.url)(path.resolve(addon));
const root=mkdtempSync(path.join(os.tmpdir(),'ar-output-owner-'));
const sha=x=>createHash('sha256').update(Buffer.from(x)).digest('hex');
const look={film:'kodak_portra_400',paperID:'kodak_2383',filmEV:0,paperEV:0,highlights:0,shadows:0,
  whites:0,blacks:0,halo:1,headroom:4,fast:true,grain:false,autoExposure:true};
const settle=()=>new Promise(r=>setTimeout(r,15));
async function collect(){
  for(let i=0;i<12;i++){global.gc();await settle();if(native.outputStorageStats().liveBytes===0)break;}
  assert.equal(native.outputStorageStats().liveBytes,0);
}
try{
 native.configure(assets);
 const hash=sha(readFileSync(source));
 let r=await native.renderRaw(source,root,true,800000,1400000000,look,true,true);
 assert.equal(r.outputExternal,external);assert.equal(r.referenceExternal,external);
 const before=sha(r.rgba),refBefore=sha(r.reference);
 const total=r.rgba.byteLength+r.reference.byteLength;
 assert.equal(native.outputStorageStats().liveBytes,external?total:0);
 let next=await native.renderRaw(source,root,true,800000,1400000000,{...look,paperEV:1.25},true,true);
 assert.notEqual(sha(next.rgba),before);
 native.releasePreview();global.gc();await settle();
 assert.equal(sha(r.rgba),before);assert.equal(sha(r.reference),refBefore);
 const combined=total+next.rgba.byteLength+next.reference.byteLength;
 assert.equal(native.outputStorageStats().liveBytes,external?combined:0);
 r=null;next=null;await collect();
 assert.equal(native.outputStorageStats().finalizedBytes,external?combined:0);
 // Actual 12MP full-source physical rendering, not an invented data array.
 let full=await native.renderRaw(source,root,false,12000000,1400000000,look,false,false);
 const evidence={mode,width:full.width,height:full.height,bytes:full.rgba.byteLength,
  sha256:sha(full.rgba),handoffUs:full.handoffMicroseconds,
  liveBytes:native.outputStorageStats().liveBytes,peakRSSKiB:process.resourceUsage().maxRSS};
 assert.equal(full.outputExternal,external);assert.equal(full.referenceExternal,false);
 assert.equal(full.reference.byteLength,0);
 assert.equal(evidence.liveBytes,external?evidence.bytes:0);
 full=null;await collect();
 assert.equal(native.outputStorageStats().finalizedBytes,external?combined+evidence.bytes:0);
 const pending=native.renderRaw(source,root,false,12000000,1400000000,look,false,false);
 native.cancel();await assert.rejects(pending);await collect();
 assert.equal(sha(readFileSync(source)),hash);
 console.log(JSON.stringify({...evidence,retainedAcrossRenderAndRelease:true,garbageCollectedExactly:true,cancelledNoExtraOwner:true,originalHashUnchanged:true}));
}finally{native.releasePreview();rmSync(root,{recursive:true,force:true});}
