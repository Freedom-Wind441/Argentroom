// SPDX-License-Identifier: GPL-3.0-or-later
// Real file, SHA and interruption behavior of the production ArkTS vault;
// Node represents only the OS file/crypto API boundary, not Huawei hardware.
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {pathToFileURL} from 'node:url';
const [rawSource,jpegSource]=process.argv.slice(2);
const root=fs.mkdtempSync(path.join(os.tmpdir(),'ar-capture-vault-'));
const hash=x=>createHash('sha256').update(x).digest('hex');
const digest=p=>hash(fs.readFileSync(p));
try{
 const shim=`
 import fs from 'node:fs';import crypto from 'node:crypto';
 let fail=false;export function failNextReceipt(){fail=true;}
 export const fileIo={
  OpenMode:{READ_ONLY:0,CREATE:64,WRITE_ONLY:1,TRUNC:512},
  accessSync:fs.existsSync,mkdirSync:(p,r)=>fs.mkdirSync(p,{recursive:r??false}),
  statSync:p=>typeof p==='number'?fs.fstatSync(p):fs.statSync(p),lstatSync:fs.lstatSync,
  openSync:(p,m)=>({fd:fs.openSync(p,m)}),closeSync:f=>fs.closeSync(f.fd),
  read:async(fd,b)=>fs.readSync(fd,new Uint8Array(b),0,b.byteLength,null),
  writeSync:(fd,b)=>fs.writeSync(fd,new Uint8Array(b),0,b.byteLength,null),
  fsyncSync:fs.fsyncSync,unlinkSync:fs.unlinkSync,
  renameSync:(a,b)=>{if(fail&&b.endsWith('.receipt')){fail=false;throw Error('receipt commit interrupted');}fs.renameSync(a,b);}
 };
 export const cryptoFramework={createMd:()=>{let h=crypto.createHash('sha256');return {
  update:async b=>h.update(b.data),digest:async()=>({data:h.digest()})};}};
 export const buffer=Buffer;export const util={generateRandomUUID:crypto.randomUUID,TextEncoder:class{encodeInto(s){return new TextEncoder().encode(s);}}};
 `;
 fs.writeFileSync(path.join(root,'shim.mjs'),shim);
 const model=fs.readFileSync(new URL('./entry/src/main/ets/model/CaptureVault.ets',import.meta.url),'utf8')
   .replace("from '@kit.CoreFileKit'","from './shim.mjs'")
   .replace("from '@kit.CryptoArchitectureKit'","from './shim.mjs'")
   .replace("from '@kit.ArkTS'","from './shim.mjs'");
 fs.writeFileSync(path.join(root,'vault.ts'),model);
 const {CaptureVault,captureFormat}=await import(pathToFileURL(path.join(root,'vault.ts')).href);
 const {failNextReceipt}=await import(pathToFileURL(path.join(root,'shim.mjs')).href);
 const workspace=path.join(root,'library'),vault=new CaptureVault(workspace);
 const raw=fs.readFileSync(rawSource),jpeg=fs.readFileSync(jpegSource);
 const rawsha=hash(raw),jpegsha=hash(jpeg);
 const payload=buf=>buf.buffer.slice(buf.byteOffset,buf.byteOffset+buf.byteLength);
 const a=await vault.retainBytes(payload(raw),'native-source.dng');
 const b=await vault.retainBytes(payload(raw),'same-byte-independent.dng');
 const c=await vault.retainBytes(payload(jpeg),'provider-called-this.dng');
 assert.notEqual(a.id,b.id);
 assert.equal(a.sha256,rawsha);assert.equal(b.sha256,rawsha);
 assert(a.raw&&!a.recovered);assert(c.name.endsWith('.jpg')&&!c.raw);
 assert.equal(c.sha256,jpegsha);assert.equal(digest(vault.path(c.id)),jpegsha);
 assert.equal(captureFormat(Buffer.from('0000ftypheic0000'),'wrong.jpg').extension,'heic');
 const newInstance=new CaptureVault(workspace);
 assert.deepEqual(await newInstance.open(a.id),a);
 assert.deepEqual(await newInstance.open(b.id),b);
 assert.deepEqual(await newInstance.open(c.id),c);
 const file=vault.path(a.id),changed=Buffer.from(raw);changed[changed.length-1]^=1;
 fs.writeFileSync(file,changed);
 await assert.rejects(newInstance.open(a.id),/首次封存/);
 assert.equal(digest(vault.path(b.id)),rawsha);
 fs.writeFileSync(file,raw);
 assert.deepEqual(await newInstance.open(a.id),a);
 const receipt=path.join(workspace,'camera-originals','.receipts',a.id+'.receipt'),saved=fs.readFileSync(receipt);
 fs.appendFileSync(receipt,'x');
 await assert.rejects(newInstance.open(a.id),/校验|SHA/);
 assert.equal(digest(file),rawsha);fs.writeFileSync(receipt,saved);
 // Old captures and interruption before a receipt is written survive.
 const legacy=vault.path('legacy-camera.jpg');fs.writeFileSync(legacy,raw);
 const recovered=await newInstance.open('legacy-camera.jpg');
 assert(recovered.recovered&&recovered.raw&&recovered.name.endsWith('.tif'));
 assert.equal(recovered.sha256,rawsha);
 const pending='interrupted-camera.jpg';fs.writeFileSync(vault.path(pending),jpeg);
 failNextReceipt();await assert.rejects(vault.seal(pending,jpegsha,false),/interrupted/);
 assert.equal(digest(vault.path(pending)),jpegsha);
 const restored=await newInstance.open(pending);
 assert(restored.recovered&&!restored.raw&&restored.sha256===jpegsha);
 const mismatch='different-source.jpg';fs.writeFileSync(vault.path(mismatch),jpeg);
 await assert.rejects(vault.seal(mismatch,rawsha),/来源校验/);
 assert.equal(digest(vault.path(mismatch)),jpegsha);
 const link='linked.jpg';fs.symlinkSync(rawSource,vault.path(link));
 await assert.rejects(vault.open(link));
 assert.deepEqual(await newInstance.open(a.id),a);
 assert.equal(digest(rawSource),rawsha);assert.equal(digest(jpegSource),jpegsha);
 console.log('PASS genuine '+raw.length+'B DNG and '+jpeg.length+'B JPEG; distinct identities, exact original bytes, source mutation rejection, receipt corruption rejection, interrupted seal recovery, verified format labels, old unsealed source recovery, no source modification');
}finally{fs.rmSync(root,{recursive:true,force:true});}
