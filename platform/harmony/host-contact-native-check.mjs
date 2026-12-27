// SPDX-License-Identifier: GPL-3.0-or-later
// Actual production ArkTS recipe policy + actual portable N-API bridge; the
// OS Image Kit/UI/physical camera are not claimed by this host evidence.
import fs from 'node:fs';import os from 'node:os';import path from 'node:path';import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';import {createRequire} from 'node:module';import {pathToFileURL} from 'node:url';
const [addon,assets,rawFile]=process.argv.slice(2),native=createRequire(import.meta.url)(path.resolve(addon));
const dir=fs.mkdtempSync(path.join(os.tmpdir(),'ar-contact-native-'));
const digest=x=>createHash('sha256').update(x).digest('hex');
try{
 const source=fs.readFileSync(new URL('./entry/src/main/ets/model/ContactProofPolicy.ets',import.meta.url),'utf8').replace("import { Recipe } from 'libentry.so';",'');
 const policyFile=path.join(dir,'policy.ts');fs.writeFileSync(policyFile,source);
 const {proofDefaults,proofVariant,PROOF_CAP,PROOF_OUTPUT_CAP}=await import(pathToFileURL(policyFile).href);
 const catalog=JSON.parse(fs.readFileSync(path.join(assets,'catalog.json'),'utf8')).stocks;
 const entries=Object.entries(catalog).map(([id,v])=>({id,name:v.name,group:v.group,monochrome:v.monochrome===true,kind:v.kind}));
 const films=entries.filter(x=>x.kind==='film'),papers=entries.filter(x=>x.kind==='print_paper'||x.kind==='print_film');
 const base={film:'fujifilm_velvia_100',filmEV:.4,paperID:'',highlights:4,shadows:19,whites:3,blacks:0,paperEV:.1,halo:.8,headroom:4,fast:true,grain:true,autoExposure:true,
  rawWhiteBalance:3,rawTemperature:4200,rawTint:1.1,cropActive:true,cropCenterX:.51,cropCenterY:.49,cropSizeX:.66,cropSizeY:.46,frameFormat:'135',frameFog:.2,frameLeaks:.3};
 const exact=JSON.stringify(base),hashBefore=digest(fs.readFileSync(rawFile));assert.equal(hashBefore,'50bc64ee8cfbbfb6c0531e29ab428ff985506a16fe2d1d2e74656f21b54505f6');
 native.configure(assets);const ids=proofDefaults(base.film,films);assert.equal(ids.length,5);
 const tiles=[];let dimensions='';const times=[];
 for(const id of ids){const recipe=proofVariant(base,films.find(f=>f.id===id),papers);const start=performance.now();
  const r=await native.renderRaw(rawFile,dir,true,PROOF_CAP,1400*1024*1024,recipe,false,false);times.push(performance.now()-start);
  assert.equal(r.processedBits,16);assert(r.proxy&&r.outputExternal);assert(r.width*r.height<=PROOF_OUTPUT_CAP);assert.equal(r.reference.byteLength,0);assert.equal(r.histogram,undefined);
  const geometry=`${r.width}x${r.height}`;if(!dimensions)dimensions=geometry;assert.equal(geometry,dimensions);
  tiles.push({id,buffer:r.rgba,sha:digest(Buffer.from(r.rgba))});
 }
 assert.equal(new Set(tiles.map(t=>t.sha)).size,ids.length);
 native.releasePreview();if(global.gc)global.gc();
 for(const tile of tiles)assert.equal(digest(Buffer.from(tile.buffer)),tile.sha,'owned proof output remains valid after cache release');
 assert.equal(JSON.stringify(base),exact);assert.equal(digest(fs.readFileSync(rawFile)),hashBefore);
 const bytes=new Uint8Array(400*300*4);for(let i=0;i<400*300;i++){bytes[i*4]=i%251;bytes[i*4+1]=(i/7)%255;bytes[i*4+2]=(i/13)%255;bytes[i*4+3]=255;}
 const sdrHash=digest(bytes),colour=[];
 for(const id of ids){const r=await native.renderRgba(bytes.buffer,400,300,proofVariant(base,films.find(f=>f.id===id),papers),2,false,false);
  assert(r.outputExternal&&r.width*r.height<=PROOF_OUTPUT_CAP);assert.equal(r.reference.byteLength,0);colour.push(digest(Buffer.from(r.rgba)));}
 assert.equal(new Set(colour).size,ids.length);assert.equal(digest(bytes),sdrHash);
 // Native cancellation must not publish a stale proof. Reopen the same
 // source afterwards, and verify the original retained proof still matches.
 const task=native.renderRaw(rawFile,dir,true,PROOF_CAP,1400*1024*1024,proofVariant({...base,rawTemperature:4500},films.find(f=>f.id===ids[0]),papers),false,false);
 native.cancel();await assert.rejects(task);native.releasePreview();
 const again=await native.renderRaw(rawFile,dir,true,PROOF_CAP,1400*1024*1024,proofVariant(base,films.find(f=>f.id===ids[0]),papers),false,false);
 assert.equal(digest(Buffer.from(again.rgba)),tiles[0].sha);assert.equal(digest(fs.readFileSync(rawFile)),hashBefore);
 console.log('PASS five distinct actual real-DNG contact proofs',dimensions,'same source SHA',hashBefore,'total RGBA bytes',tiles.reduce((n,x)=>n+x.buffer.byteLength,0));
 console.log('cold/warm host ms',times.map(x=>x.toFixed(1)).join(','),'actual 16bit processed; same crop/WB; external ownership, no reference/histogram; release and cancellation pass');
 console.log('PASS five distinct P3-encoded synthetic same-source proof renders; input bytes and full original recipe unchanged, no UI or hardware claim');
}finally{try{native.releasePreview();}catch{}fs.rmSync(dir,{recursive:true,force:true});}
