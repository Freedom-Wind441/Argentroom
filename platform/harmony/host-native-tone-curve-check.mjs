// SPDX-License-Identifier: GPL-3.0-or-later
// Production N-API entry points and actual licensed photograph input. Native
// host proof, not a mobile GPU or ArkUI runtime benchmark.
import assert from 'node:assert/strict';import fs from 'node:fs';
import os from 'node:os';import path from 'node:path';
import {createHash} from 'node:crypto';import {createRequire} from 'node:module';
const require=createRequire(import.meta.url);
const [oldAddon,currentAddon,assets,dng,jpeg,curveOracle]=process.argv.slice(2);
const a=require(path.resolve(oldAddon)),b=require(path.resolve(currentAddon));
a.configure(assets);b.configure(assets);
const root=fs.mkdtempSync(path.join(os.tmpdir(),'ar-tone-'));
const sha=f=>createHash('sha256').update(fs.readFileSync(f)).digest('hex');
const before=[sha(dng),sha(jpeg)];
const base={film:'kodak_vision3_500t',filmEV:.4,paperID:'kodak_2383',highlights:0,shadows:0,whites:0,blacks:0,paperEV:0,halo:1,headroom:4,fast:true,grain:false,autoExposure:true,outputRoute:1};
const rawCurve={active:true,contrast:35.5,master:[[0,.04],[.3,.17],[.7,.81],[1,.98]],red:[[0,0],[.3,.36],[.7,.66],[1,1]],green:[[0,.02],[.3,.27],[.7,.74],[1,.97]],blue:[[0,0],[.3,.2],[.7,.8],[1,1]]};
const dormant={...rawCurve,active:false};
let bytes=0;
async function proof(render){
 const first=await render(a,base);
 const neutral=await render(b,base);
 assert.deepEqual(Buffer.from(neutral.rgba),Buffer.from(first.rgba));
 const active=await render(b,{...base,toneCurve:rawCurve});
 assert.notDeepEqual(Buffer.from(active.rgba),Buffer.from(neutral.rgba));
 assert.deepEqual(Buffer.from(active.reference),Buffer.from(neutral.reference));
 const paused=await render(b,{...base,toneCurve:dormant});
 assert.deepEqual(Buffer.from(paused.rgba),Buffer.from(neutral.rgba));
 const redOnly=await render(b,{...base,toneCurve:{...rawCurve,contrast:0,master:[],green:[],blue:[]}});
 assert.notDeepEqual(Buffer.from(redOnly.rgba),Buffer.from(active.rgba));
 assert.notDeepEqual(Buffer.from(redOnly.rgba),Buffer.from(neutral.rgba));
 const repeat=await render(b,{...base,toneCurve:rawCurve});
 assert.deepEqual(Buffer.from(active.rgba),Buffer.from(repeat.rgba));
 bytes+=active.rgba.byteLength+neutral.rgba.byteLength+paused.rgba.byteLength;
 return {width:active.width,height:active.height,bytes:active.rgba.byteLength,rawBits:active.processedBits};
}
try{
 const data=fs.readFileSync(jpeg);
 const jpegResult=await proof((module,recipe)=>module.renderRgba(Uint8Array.from(data).buffer,504,378,recipe,1,true));
 const rawResult=await proof((module,recipe)=>module.renderRaw(dng,root,true,350000,1400*1024*1024,recipe,true));
 assert.equal(rawResult.rawBits,16);
 const binary=fs.readFileSync(curveOracle);
 let cursor=0;
 const word=()=>{const v=binary.readUInt32BE(cursor);cursor+=4;return v;};
 const real=()=>{const v=binary.readFloatBE(cursor);cursor+=4;return v;};
 const points=()=>Array.from({length:word()},()=>[real(),real()]);
 assert.equal(word(),0x41524356);const n=word();let compared=0;
 for(let i=0;i<n;i++){
   const contrast=real(),master=points(),composed=points();
   const expected=Array.from({length:256},()=>real());
   if(i%101===0){
      const actual=b.sampleToneCurve({active:true,contrast,master,red:[],green:[],blue:[]},0,false,256);
      assert.deepEqual(actual,expected);compared+=expected.length;
      const effective=b.sampleToneCurve({active:true,contrast,master,red:[],green:[],blue:[]},0,true,256);
      const fromKotlin=b.sampleToneCurve({active:true,contrast:0,master:composed,red:[],green:[],blue:[]},0,false,256);
      assert.deepEqual(effective,fromKotlin);compared+=effective.length;
   }
 }
 assert.equal(cursor,binary.length);
 for(const malformed of [
   {...rawCurve,contrast:100.0000001},
   {...rawCurve,red:[[.5,.3],[.4,.9]]},
   {...rawCurve,green:[[0,-1e-9],[1,1]]},
   {...rawCurve,blue:[[0,0],[1.00000001,1]]},
   {...rawCurve,master:Array.from({length:17},(_,i)=>[i/16,i/16])}
 ]){
   assert.throws(()=>b.sampleToneCurve(malformed,0,false,128));
   assert.throws(()=>b.renderRgba(Uint8Array.from(data).buffer,504,378,{...base,toneCurve:malformed},1));
 }
 assert.throws(()=>b.sampleToneCurve(rawCurve,2,true,128));
 assert.deepEqual([sha(dng),sha(jpeg)],before);
 console.log(JSON.stringify({actualRAW:rawResult,actualManagedJPEG:jpegResult,comparedRGBABytes:bytes,oldDefaultAndDormantExact:true,activeDistinct:true,sourceReferencesExact:true,repeatExact:true,graphKotlinSamples:compared,invalidRejected:true,sourceHashes:before}));
}finally{fs.rmSync(root,{recursive:true,force:true});}
