// SPDX-License-Identifier: GPL-3.0-or-later
// Actual C++/N-API displayed-photo histogram, independent JS count oracle.
import {createRequire} from 'node:module';
import {readFileSync,mkdtempSync,rmSync} from 'node:fs';
import path from 'node:path';
import os from 'node:os';
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
const [addon,assets,raw]=process.argv.slice(2);
const native=createRequire(import.meta.url)(path.resolve(addon));
const root=mkdtempSync(path.join(os.tmpdir(),'ar-display-hist-'));
const sha=x=>createHash('sha256').update(Buffer.from(x)).digest('hex');
const recipe={film:'kodak_portra_400',paperID:'kodak_2383',filmEV:0,paperEV:0,highlights:0,shadows:0,
  whites:0,blacks:0,halo:1,headroom:4,fast:true,grain:false,autoExposure:true};
function count(result){
  const p=new Uint8Array(result.rgba),N=result.width*result.height,S=Math.min(N,2_000_000);
  const ref={red:Array(64).fill(0),green:Array(64).fill(0),blue:Array(64).fill(0),luma:Array(64).fill(0),
    samples:S,nearBlack:0,nearWhite:0,anyHighChannel:0};
  for(let k=0;k<S;k++){let i=4*Math.floor((k*N+Math.floor(N/2))/S);
    const r=p[i],g=p[i+1],b=p[i+2],y=(54*r+183*g+19*b+128)>>8;
    ref.red[r>>2]++;ref.green[g>>2]++;ref.blue[b>>2]++;ref.luma[y>>2]++;
    if(Math.max(r,g,b)<=5)ref.nearBlack++;
    if(Math.min(r,g,b)>=250)ref.nearWhite++;
    if(Math.max(r,g,b)>=250)ref.anyHighChannel++;
  }
  assert.deepEqual(result.histogram,ref);
}
try{
 native.configure(assets);
 const before=sha(readFileSync(raw));
 let first=await native.renderRaw(raw,root,true,850000,1400000000,recipe,true,true);
 count(first);
 let noAnalysis=await native.renderRaw(raw,root,true,850000,1400000000,recipe,true,false);
 assert.equal(noAnalysis.histogram,undefined);assert.deepEqual(first.rgba,noAnalysis.rgba);
 let second=await native.renderRaw(raw,root,true,850000,1400000000,{...recipe,paperEV:1.25},true,true);
 count(second);assert.notDeepEqual(first.histogram,second.histogram);
 const w=173,h=127,bytes=new Uint8Array(w*h*4);
 for(let i=0;i<w*h;i++){bytes[i*4]=i%251;bytes[i*4+1]=(i*9)%255;bytes[i*4+2]=(i*7)%255;bytes[i*4+3]=255;}
 const jpeg=await native.renderRgba(bytes.buffer,w,h,recipe,2,true,true);
 count(jpeg);
 assert.equal(sha(readFileSync(raw)),before);
 console.log('PASS real RAW displayed preview '+first.width+'x'+first.height+', actual exposure-dependent RGB/LUMA changed; independent exact counting and clipping, P3 JPEG ingestion, analysis-disabled byte parity, unchanged original SHA');
}finally{native.releasePreview();rmSync(root,{recursive:true,force:true});}
