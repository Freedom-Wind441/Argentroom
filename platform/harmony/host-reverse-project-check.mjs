// SPDX-License-Identifier: GPL-3.0-or-later
// Actual production ArkTS camera project model with OS API adapter: real
// filesystem, SHA and shared C++ manifest transformation. No ArkUI runtime.
import fs from 'node:fs';
import path from 'node:path';
import os from 'node:os';
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {pathToFileURL} from 'node:url';
const [addon,original,expected,standard,expectedMaterials,edrFixtures,scanFixtures,gradeFixtures,wbFixtures,toneFixtures,developmentFixtures]=process.argv.slice(2);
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
 await assert.rejects(store.prepareDerived(project.id,{...target,film:'fujifilm_velvia_100',outputRoute:2,printHighlightExpansion:undefined},4000,3000));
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
    ['slide',{...base,film:'fujifilm_velvia_100',paperID:'',outputRoute:2}],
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
   materialResults.push(await checkStandard('lc-exit',{...base,film:'fujifilm_velvia_100',paperID:'',outputRoute:2},lcParent));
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
       ['edr-positive',project,{...project.manifest.recipe,film:'fujifilm_velvia_100',paperID:'',outputRoute:2}]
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
   if(scanFixtures){
     const routeProjects={},proof=[];
     async function checkRoute(name,source,recipe){
       const transfer=await store.prepareDerived(source.id,recipe,4032,3024);
       const output=path.join(root,name+'.argentroom');fs.writeFileSync(output,'');
       await store.exportPrepared(transfer,output);
       const bytes=fs.readFileSync(output);
       assert.deepEqual(bytes,fs.readFileSync(path.join(scanFixtures,name+'.argentroom')));
       const fresh=await restarted.importURI(output);
       assert.equal(fresh.manifest.recipe.outputRoute,recipe.outputRoute);
       assert.equal(digest(fs.readFileSync(fresh.path)),sourceHash);
       assert.equal(fresh.manifest.recipe.printHighlightExpansion,true);
       routeProjects[name]=fresh;proof.push({name,sha:digest(bytes),route:recipe.outputRoute});
       return fresh;
     }
     const a=project.manifest.recipe;
     const direct=await checkRoute('route-scan',project,{...a,outputRoute:2});
     const di=await checkRoute('route-di',project,{...a,outputRoute:3});
     const blue=await checkRoute('route-blue',di,{...di.manifest.recipe,digitalBlueCompensation:true});
     await checkRoute('route-di-frame',di,{...di.manifest.recipe,frameFormat:'135',frameFog:.5,frameLeaks:0,
       cropActive:true,cropCenterX:.5,cropCenterY:.5,cropSizeX:.55,cropSizeY:.4});
     await checkRoute('route-di-film',blue,{...blue.manifest.recipe,film:'kodak_vision3_500t',paperID:''});
     const dormant=await store.importURI(path.join(scanFixtures,'controlled-dormant-parent.argentroom'));
     await checkRoute('route-scan-film',dormant,{...dormant.manifest.recipe,film:'kodak_vision3_500t',paperID:''});
     const positive=await checkRoute('route-positive',blue,{...blue.manifest.recipe,film:'fujifilm_velvia_100',paperID:'',outputRoute:2});
     await checkRoute('route-back-negative',positive,{...positive.manifest.recipe,film:'kodak_portra_400',paperID:'',outputRoute:1});
     await checkRoute('route-back-print',blue,{...blue.manifest.recipe,outputRoute:1});
     await assert.rejects(store.prepareDerived(di.id,{...di.manifest.recipe,outputRoute:undefined,paperEV:1},4032,3024));
     await assert.rejects(store.prepareDerived(di.id,{...di.manifest.recipe,outputRoute:1,printHighlightExpansion:undefined},4032,3024));
     await assert.rejects(store.prepareDerived(positive.id,{...positive.manifest.recipe,outputRoute:3},4032,3024));
     console.log(JSON.stringify({actualNativeRouteWriters:proof,sourcePreserved:true,dormantFlagsPreserved:true,legacyMismatchRefused:true}));
   }
   if(gradeFixtures){
     const proof=[];
     async function checkGrade(name,source,recipe){
       const transfer=await store.prepareDerived(source.id,recipe,4032,3024);
       const output=path.join(root,name+'.argentroom');fs.writeFileSync(output,'');
       await store.exportPrepared(transfer,output);
       const bytes=fs.readFileSync(output);
       assert.deepEqual(bytes,fs.readFileSync(path.join(gradeFixtures,name+'.argentroom')));
       const fresh=await restarted.importURI(output);
       for(const k of ['gradeSaturation','gradeVibrance','gradeGamut'])assert.equal(fresh.manifest.recipe[k],recipe[k]);
       assert.equal(digest(fs.readFileSync(fresh.path)),sourceHash);
       proof.push({name,sha:digest(bytes)});
       return fresh;
     }
     const a=project.manifest.recipe;
     const mixed=await checkGrade('grade-mixed',project,{...a,gradeSaturation:28,gradeVibrance:-19,gradeGamut:53});
     await checkGrade('grade-muted',mixed,{...mixed.manifest.recipe,gradeSaturation:-45,gradeVibrance:32,gradeGamut:18});
     await checkGrade('grade-neutral',mixed,{...mixed.manifest.recipe,gradeSaturation:0,gradeVibrance:0,gradeGamut:0});
     await checkGrade('grade-other',mixed,{...mixed.manifest.recipe,shadows:-12});
     await assert.rejects(store.prepareDerived(mixed.id,{...mixed.manifest.recipe,gradeSaturation:undefined,gradeVibrance:undefined,gradeGamut:undefined,shadows:-12},4032,3024));
     const curve=await store.importURI(path.join(gradeFixtures,'controlled-curve-parent.argentroom'));
     assert.equal(curve.manifest.toneCurvePending,false);
     assert.equal(curve.manifest.recipe.toneCurve.active,true);
     await assert.rejects(store.prepareDerived(curve.id,{...curve.manifest.recipe,toneCurve:undefined,gradeSaturation:28},4032,3024));
     const mapped=await store.prepareDerived(curve.id,{...curve.manifest.recipe,gradeSaturation:28},4032,3024);
     const mappedPath=path.join(root,'grade-and-existing-curve.argentroom');fs.writeFileSync(mappedPath,'');
     await store.exportPrepared(mapped,mappedPath);
     const mappedBack=await restarted.importURI(mappedPath);
     assert.deepEqual(mappedBack.manifest.recipe.toneCurve,curve.manifest.recipe.toneCurve);
     assert.equal(mappedBack.manifest.recipe.gradeSaturation,28);
     console.log(JSON.stringify({actualNativeColorGradeWriters:proof,sourcePreserved:true,legacyCurveRefused:true,representedCurvePreserved:true,oldNativeGradeMismatchRefused:true}));
   }
   if(wbFixtures){
     const proof=[];
     async function checkWB(name,source,recipe){
       const transfer=await store.prepareDerived(source.id,recipe,4032,3024);
       const output=path.join(root,name+'.argentroom');fs.writeFileSync(output,'');
       await store.exportPrepared(transfer,output);
       const bytes=fs.readFileSync(output);
       assert.deepEqual(bytes,fs.readFileSync(path.join(wbFixtures,name+'.argentroom')));
       const fresh=await restarted.importURI(output);
       for(const k of ['creativeTemperature','creativeTint','rawWhiteBalance','rawTemperature','rawTint'])
         assert.equal(fresh.manifest.recipe[k],recipe[k]);
       assert.equal(digest(fs.readFileSync(fresh.path)),sourceHash);
       proof.push({name,sha:digest(bytes)});
       return fresh;
     }
     const a=project.manifest.recipe;
     const warm=await checkWB('wb-warm',project,{...a,creativeTemperature:35,creativeTint:-20});
     await checkWB('wb-cold',warm,{...warm.manifest.recipe,creativeTemperature:-35,creativeTint:20});
     await checkWB('wb-neutral',warm,{...warm.manifest.recipe,creativeTemperature:0,creativeTint:0});
     await checkWB('wb-other',warm,{...warm.manifest.recipe,shadows:-12});
     await assert.rejects(store.prepareDerived(warm.id,{...warm.manifest.recipe,creativeTemperature:undefined,creativeTint:undefined,shadows:-12},4032,3024));
     const stock=await store.importURI(path.join(wbFixtures,'controlled-stock-balance-parent.argentroom'));
     assert.equal(stock.manifest.stockBalancePending,true);
     await assert.rejects(store.prepareDerived(stock.id,{...stock.manifest.recipe,creativeTemperature:35,creativeTint:-20},4032,3024));
     console.log(JSON.stringify({actualNativeCreativeWBWriters:proof,sourcePreserved:true,unmappedStockBalanceRefused:true,oldNativeWBMismatchRefused:true}));
   }
   console.log(JSON.stringify({actualAndroidStandardParent:originalSHA,materialResults,
     androidImporterValidated:true,originalAndUnknownFieldsRetained:true,independentSourceCopies:true}));
 }
 if(toneFixtures){
   const proof=[];
   const fixture=JSON.parse(fs.readFileSync(path.join(toneFixtures,'tone-fixtures-evidence.json'),'utf8'));
   const copyCurve=e=>({active:e.active,contrast:e.contrast,...e.points});
   async function checkTone(name,source,recipe){
     const transfer=await store.prepareDerived(source.id,recipe,4032,3024);
     const output=path.join(root,name+'.argentroom');fs.writeFileSync(output,'');
     await store.exportPrepared(transfer,output);
     const bytes=fs.readFileSync(output);
     assert.deepEqual(bytes,fs.readFileSync(path.join(toneFixtures,name+'.argentroom')));
     const fresh=await restarted.importURI(output);
     assert.deepEqual(fresh.manifest.recipe.toneCurve,copyCurve(fixture[name]));
     assert.equal(digest(fs.readFileSync(fresh.path)),sourceHash);
     assert.equal(fresh.manifest.recipe.gradeSaturation,fixture[name].saturation);
     proof.push({name,sha:digest(bytes)});
     return fresh;
   }
   const a=project.manifest.recipe;
   const mixed=await checkTone('tone-mixed',project,{...a,toneCurve:copyCurve(fixture['tone-mixed']),gradeSaturation:28});
   await checkTone('tone-dormant',mixed,{...mixed.manifest.recipe,toneCurve:copyCurve(fixture['tone-dormant'])});
   await checkTone('tone-neutral',mixed,{...mixed.manifest.recipe,toneCurve:copyCurve(fixture['tone-neutral'])});
   await checkTone('tone-other',mixed,{...mixed.manifest.recipe,shadows:-12});
   const unknown=await store.importURI(path.join(toneFixtures,'controlled-unknown-parent.argentroom'));
   await checkTone('tone-mixed-parent',unknown,{...unknown.manifest.recipe,toneCurve:copyCurve(fixture['tone-mixed-parent']),gradeSaturation:28});
   await assert.rejects(store.prepareDerived(mixed.id,{...mixed.manifest.recipe,toneCurve:undefined,shadows:-12},4032,3024));
   const invalid=await store.importURI(path.join(toneFixtures,'controlled-invalid-parent.argentroom'));
   assert.equal(invalid.manifest.toneCurvePending,true);
   await assert.rejects(store.prepareDerived(invalid.id,{...invalid.manifest.recipe,toneCurve:copyCurve(fixture['tone-mixed']),shadows:-12},4032,3024));
   await assert.rejects(store.prepareDerived(mixed.id,{...mixed.manifest.recipe,toneCurve:{...mixed.manifest.recipe.toneCurve,red:[[0.8,0.5],[0.3,0.9]]}},4032,3024));
   console.log(JSON.stringify({actualNativeToneWriters:proof,sourcePreserved:true,legacyMismatchRefused:true,invalidCurveRefused:true}));
 }
 if(developmentFixtures){
   const proof=[];
   const fixture=JSON.parse(fs.readFileSync(path.join(developmentFixtures,'development-fixtures-evidence.json'),'utf8'));
   const target=(base,name)=>{
     const def=fixture[name];return {...base,film:def.film,paperID:def.paper,outputRoute:def.di?3:1,
       filmDevelopmentSeconds:def.filmTime,printDevelopmentSeconds:def.printTime};
   };
   async function checkDevelopment(name,source,recipe){
     const transfer=await store.prepareDerived(source.id,recipe,4032,3024);
     const output=path.join(root,name+'.argentroom');fs.writeFileSync(output,'');
     await store.exportPrepared(transfer,output);
     const bytes=fs.readFileSync(output);
     assert.deepEqual(bytes,fs.readFileSync(path.join(developmentFixtures,name+'.argentroom')));
     const fresh=await restarted.importURI(output);
     for(const k of ['film','paperID','filmDevelopmentSeconds','printDevelopmentSeconds','outputRoute'])
       assert.equal(fresh.manifest.recipe[k],recipe[k]);
     assert.equal(digest(fs.readFileSync(fresh.path)),sourceHash);
     proof.push({name,sha:digest(bytes)});
     return fresh;
   }
   const a=await checkDevelopment('development-lab',project,target(project.manifest.recipe,'development-lab'));
   const b=await checkDevelopment('development-short',a,target(a.manifest.recipe,'development-short'));
   await checkDevelopment('development-long',b,target(b.manifest.recipe,'development-long'));
   await checkDevelopment('development-standard',b,target(b.manifest.recipe,'development-standard'));
   await checkDevelopment('development-print-only',a,target(a.manifest.recipe,'development-print-only'));
   await checkDevelopment('development-di',b,target(b.manifest.recipe,'development-di'));
   const dormant=await checkDevelopment('development-dormant',b,target(b.manifest.recipe,'development-dormant'));
   await checkDevelopment('development-reactivate',dormant,target(dormant.manifest.recipe,'development-reactivate'));
   await assert.rejects(store.prepareDerived(b.id,{...b.manifest.recipe,filmDevelopmentSeconds:undefined,printDevelopmentSeconds:undefined,shadows:-12},4032,3024));
   await assert.rejects(store.prepareDerived(dormant.id,{...target(dormant.manifest.recipe,'development-reactivate'),filmDevelopmentSeconds:undefined,printDevelopmentSeconds:undefined},4032,3024));
   const unknown=await store.importURI(path.join(developmentFixtures,'controlled-unmapped-time.argentroom'));
   assert.equal(unknown.manifest.developmentPending,true);
   await assert.rejects(store.prepareDerived(unknown.id,{...unknown.manifest.recipe,filmDevelopmentSeconds:240,printDevelopmentSeconds:120},4032,3024));
   const grain=await store.importURI(path.join(developmentFixtures,'controlled-grain-time.argentroom'));
   await assert.rejects(store.prepareDerived(grain.id,{...grain.manifest.recipe,filmDevelopmentSeconds:0,printDevelopmentSeconds:0},4032,3024));
   console.log(JSON.stringify({actualNativeDevelopmentWriters:proof,sourcePreserved:true,unknownTimingRejected:true,legacyActivationRejected:true,silverGrainRejected:true}));
 }
 console.log(JSON.stringify({parentSHA,sourceSHA:sourceHash,derivedSHA:digest(actual),bytes:actual.length,
   exactToValidatedAndroidWriter:true,originalTransferBytePreserved:true,noOverwrite:true,unsupportedRejected:true,reimportedExactSourceAndRecipe:true}));
}finally{fs.rmSync(root,{recursive:true,force:true});}
