// SPDX-License-Identifier: GPL-3.0-or-later
// Actual production ArkTS camera project model with OS API adapter: real
// filesystem, SHA and shared C++ manifest transformation. No ArkUI runtime.
import fs from 'node:fs';
import path from 'node:path';
import os from 'node:os';
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {pathToFileURL} from 'node:url';
const [addon,original,expected,standard,expectedMaterials,edrFixtures]=process.argv.slice(2);
const root=fs.mkdtempSync(path.join(os.tmpdir(),'ar-reverse-harmony-'));
const digest=x=>createHash('sha256').update(x).digest('hex');
const sourceBytes=fs.readFileSync(original),parentSHA=digest(sourceBytes);
try{
 const shim=`
 import fs from 'node:fs';import crypto from 'node:crypto';
 export const fileIo={
   OpenMode:{READ_ONLY:0,CREATE:64,WRITE_ONLY:1,TRUNC:512},
   accessSync:fs.existsSync,mkdirSync:(p,r)=>fs.mkdirSync(p,{recursive:r??false}),rmdirSync:fs.rmdirSync,
   listFile:async p=>fs.readdirSync(p),
   statSync:p=>{let s=typeof p==='number'?fs.fstatSync(p):fs.statSync(p);return {size:s.size,isFile:()=>s.isFile(),mtime:s.mtimeMs/1000};},
   openSync:(p,m)=>({fd:fs.openSync(p,m)}),closeSync:f=>fs.closeSync(f.fd),
   read:async (fd,b)=>fs.readSync(fd,new Uint8Array(b),0,b.byteLength,null),
   writeSync:(fd,b)=>fs.writeSync(fd,new Uint8Array(b),0,b.byteLength,null),
   fsyncSync:fs.fsyncSync,unlinkSync:fs.unlinkSync,renameSync:fs.renameSync
 };
 export const cryptoFramework={createMd:()=>{let h=crypto.createHash('sha256');return {update:async b=>h.update(b.data),digest:async()=>({data:h.digest()})}}};
 export const buffer=Buffer;export const util={generateRandomUUID:crypto.randomUUID};
 `;
 fs.writeFileSync(path.join(root,'shim.mjs'),shim);
 const model=fs.readFileSync(new URL('./entry/src/main/ets/model/CameraProjects.ets',import.meta.url),'utf8')
 .replace("from '@kit.CoreFileKit'","from './shim.mjs'")
 .replace("from '@kit.CryptoArchitectureKit'","from './shim.mjs'")
 .replace("from '@kit.ArkTS'","from './shim.mjs'")
 .replace("import native from 'libentry.so';",`import {createRequire} from 'node:module';const native=createRequire(import.meta.url)(${JSON.stringify(path.resolve(addon))});`)
 .replace("import { CameraProjectProjection, Recipe } from 'libentry.so';","type CameraProjectProjection=any;type Recipe=any;");
 fs.writeFileSync(path.join(root,'model.ts'),model);
 const {CameraProjects}=await import(pathToFileURL(path.join(root,'model.ts')).href);
 const store=new CameraProjects(path.join(root,'files'));
 const project=await store.importURI(original);
 const sourceHash=digest(fs.readFileSync(project.path));
 assert.equal(sourceHash,'50bc64ee8cfbbfb6c0531e29ab428ff985506a16fe2d1d2e74656f21b54505f6');
 const base=project.manifest.recipe;
 const target={...base,filmEV:-.75,paperEV:1,shadows:-12,cropActive:true,cropCenterX:.62,cropCenterY:.39,cropSizeX:.35,cropSizeY:.25};
 const derivative=await store.prepareDerived(project.id,target,4000,3000);
 const derivedPath=path.join(root,'derived.argentroom');fs.writeFileSync(derivedPath,'');
 await store.exportPrepared(derivative,derivedPath);
 const actual=fs.readFileSync(derivedPath),known=fs.readFileSync(expected);
 assert.deepEqual(actual,known,"Production Harmony export must be exactly the Android-importer-validated writer artifact");
 assert.equal(digest(fs.readFileSync(original)),parentSHA);
 const immutable=path.join(root,'original-copy.argentroom');fs.writeFileSync(immutable,'');
 await store.exportOriginal(project.id,immutable);assert.deepEqual(fs.readFileSync(immutable),sourceBytes);
 await assert.rejects(store.exportPrepared(derivative,immutable));assert.deepEqual(fs.readFileSync(immutable),sourceBytes);
 await assert.rejects(store.prepareDerived(project.id,base,4000,3000));
 await assert.rejects(store.prepareDerived(project.id,{...target,film:'fujifilm_velvia_100',printHighlightExpansion:undefined},4000,3000));
 const restarted=new CameraProjects(path.join(root,'files'));
 const clone=await restarted.importURI(derivedPath);
 assert.equal(clone.manifest.sourceSha256,sourceHash);assert.equal(clone.manifest.recipe.filmEV,-.75);
 assert.equal(clone.manifest.recipe.shadows,-12);assert.equal(clone.manifest.recipe.cropSizeX,.35);
 assert.equal(digest(fs.readFileSync(clone.path)),sourceHash);
 if(standard&&expectedMaterials){
   const parentBytes=fs.readFileSync(standard),originalSHA=digest(parentBytes);
   const standardProject=await store.importURI(standard);
   const base=standardProject.manifest.recipe;
   const cases=[
    ['slide',{...base,film:'fujifilm_velvia_100',paperID:''}],
    ['negative',{...base,film:'kodak_vision3_500t',paperID:'fujifilm_crystal_archive_typeii'}],
    ['silver',{...base,film:'kodak_tri_x_400',paperID:''}],
    ['paper',{...base,paperID:'kodak_portra_endura'}],
    ['frame',{...base,frameFormat:'120_645',frameFog:.6,frameLeaks:.35}]
   ];
   const projects={};
   async function checkStandard(name,target,from){
     const prepared=await store.prepareDerived(from.id,target,4032,3024);
     const output=path.join(root,name+'.argentroom');fs.writeFileSync(output,'');
     await store.exportPrepared(prepared,output);
     const actual=fs.readFileSync(output);
     assert.deepEqual(actual,fs.readFileSync(path.join(expectedMaterials,name+'.argentroom')),
        name+' exact actual Android-importer-validated file');
     const next=await restarted.importURI(output);
     assert.equal(next.manifest.sourceSha256,sourceHash);
     assert.equal(digest(fs.readFileSync(next.path)),sourceHash);
     projects[name]=next;
     return {name,sha:digest(actual),bytes:actual.length};
   }
   const materialResults=[];
   for(const [name,target] of cases) materialResults.push(await checkStandard(name,target,standardProject));
   materialResults.push(await checkStandard('frameoff',base,projects.frame));
   materialResults.push(await checkStandard('slide-to-negative',{...base,paperID:''},projects.slide));
   const lcParent=await store.importURI(path.join(expectedMaterials,'..','lc-parent.argentroom'));
   materialResults.push(await checkStandard('lc-exit',{...base,film:'fujifilm_velvia_100',paperID:''},lcParent));
   await assert.rejects(store.prepareDerived(standardProject.id,{...base,film:'kodak_tri_x_400',paperID:'kodak_2383'},4032,3024));
   const copied=path.join(root,'standard-original.argentroom');fs.writeFileSync(copied,'');
   await store.exportOriginal(standardProject.id,copied);
   assert.deepEqual(fs.readFileSync(copied),parentBytes);
   assert.equal(digest(fs.readFileSync(standard)),originalSHA);
   if(edrFixtures){
     assert.equal(project.manifest.recipe.printHighlightExpansion,true);
     assert.equal(standardProject.manifest.recipe.printHighlightExpansion,false);
     const edrCases=[
       ['edr-off',project,{...project.manifest.recipe,printHighlightExpansion:false}],
       ['edr-on',standardProject,{...base,printHighlightExpansion:true}],
       ['edr-switch',project,{...project.manifest.recipe,film:'kodak_vision3_500t',paperID:''}],
       ['edr-enable-switch',standardProject,{...base,paperID:'kodak_portra_endura',printHighlightExpansion:true}],
       ['edr-disable-switch',project,{...project.manifest.recipe,film:'kodak_vision3_500t',paperID:'',printHighlightExpansion:false}],
       ['edr-positive',project,{...project.manifest.recipe,film:'fujifilm_velvia_100',paperID:''}]
     ];
     const proof=[];
     for(const [name,source,recipe] of edrCases){
       const transfer=await store.prepareDerived(source.id,recipe,4032,3024);
       const output=path.join(root,name+'.argentroom');fs.writeFileSync(output,'');
       await store.exportPrepared(transfer,output);
       const actual=fs.readFileSync(output);
       assert.deepEqual(actual,fs.readFileSync(path.join(edrFixtures,name+'.argentroom')));
       const fresh=await restarted.importURI(output);
       assert.equal(fresh.manifest.recipe.printHighlightExpansion,recipe.printHighlightExpansion);
       assert.equal(digest(fs.readFileSync(fresh.path)),sourceHash);
       proof.push({name,sha:digest(actual),edr:recipe.printHighlightExpansion});
     }
     console.log(JSON.stringify({actualProductionPrintEDR:proof,legacyUndefinedRefused:true,sourcePreserved:true}));
   }
   console.log(JSON.stringify({actualAndroidStandardParent:originalSHA,materialResults,
     androidImporterValidated:true,originalAndUnknownFieldsRetained:true,independentSourceCopies:true}));
 }
 console.log(JSON.stringify({parentSHA,sourceSHA:sourceHash,derivedSHA:digest(actual),bytes:actual.length,
   exactToValidatedAndroidWriter:true,originalTransferBytePreserved:true,noOverwrite:true,unsupportedRejected:true,reimportedExactSourceAndRecipe:true}));
}finally{fs.rmSync(root,{recursive:true,force:true});}
