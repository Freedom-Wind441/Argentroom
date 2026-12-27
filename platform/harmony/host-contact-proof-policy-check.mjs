// SPDX-License-Identifier: GPL-3.0-or-later
import assert from 'node:assert/strict';import fs from 'node:fs';import os from 'node:os';import path from 'node:path';import{pathToFileURL}from'node:url';
const dir=fs.mkdtempSync(path.join(os.tmpdir(),'ar-contact-proof-'));
try{
 const src=fs.readFileSync(new URL('./entry/src/main/ets/model/ContactProofPolicy.ets',import.meta.url),'utf8').replace("import { Recipe } from 'libentry.so';",'');
 const p=path.join(dir,'policy.ts');fs.writeFileSync(p,src);
 const {proofDefaults,selectedPaper,selectedRoute,proofVariant,PROOF_CAP,PROOF_OUTPUT_CAP}=await import(pathToFileURL(p).href);
 const stock=(id,group='color_negative',monochrome=false)=>({id,name:id,group,monochrome});
 const films=[stock('fujifilm_velvia_100','color_reversal'),stock('kodak_portra_400'),stock('fujifilm_provia_100f','color_reversal'),stock('kodak_vision3_500t'),stock('kodak_tri_x_400','black_and_white',true),stock('extra')];
 const base={film:films[1].id,filmEV:.7,paperID:'colour',paperEV:-.1,highlights:15,shadows:22,whites:5,blacks:-3,halo:.8,headroom:4,fast:false,grain:true,autoExposure:true,printHighlightExpansion:true,
  filmDevelopmentSeconds:240,printDevelopmentSeconds:120,
  toneCurve:{active:false,contrast:35.5,master:[[0,0],[.5,.7],[1,1]],red:[],green:[],blue:[]},
  rawWhiteBalance:3,rawTemperature:3900,rawTint:1.14,creativeTemperature:35,creativeTint:-20,manualRotation:90,cropActive:true,cropCenterX:.51,cropCenterY:.43,cropSizeX:.66,cropSizeY:.41,frameFormat:'135',frameFog:1,frameLeaks:.4};
 assert.equal(new Set(proofDefaults(films[1].id,films)).size,5);assert.equal(proofDefaults('extra',films).length,6);
 assert.equal(selectedPaper('colour',films[1].id,films[0]),'');assert.equal(selectedPaper('colour',films[1].id,films[4]),'');assert.equal(selectedPaper('mono',films[4].id,films[4]),'mono');assert.equal(selectedPaper('colour',films[1].id,films[1]),'colour');
 assert.equal(selectedPaper('colour',films[1].id,films[3]),'');
 const original=JSON.stringify(base);const variant=proofVariant(base,films[4]);
 assert.equal(JSON.stringify(base),original);assert.equal(variant.film,films[4].id);assert.equal(variant.paperID,'');assert.equal(variant.frameFormat,'');
 for(const k of Object.keys(base).filter(k=>!['film','paperID','frameFormat','frameFog','frameLeaks'].includes(k)))assert.deepEqual(variant[k],base[k],k);
 assert.notEqual(variant.toneCurve,base.toneCurve);assert.notEqual(variant.toneCurve.master[1],base.toneCurve.master[1]);
 variant.toneCurve.master[1][1]=.2;assert.equal(base.toneCurve.master[1][1],.7);
 assert.equal(selectedRoute({...base,outputRoute:3},films[3],false),3);
 assert.equal(selectedRoute({...base,outputRoute:3},films[0],false),2);
 assert.equal(selectedRoute({...base,film:films[0].id,outputRoute:2},films[1],true),1);
 assert.equal(selectedRoute({...base,outputRoute:3},films[1],false),3);
 const diProof=proofVariant({...base,outputRoute:3,digitalBlueCompensation:true},films[3],false);
 assert.equal(diProof.outputRoute,3);assert.equal(diProof.digitalBlueCompensation,true);
 assert.equal(variant.frameFog,0);assert.equal(variant.frameLeaks,0);assert.equal(PROOF_CAP,300000);assert.equal(PROOF_OUTPUT_CAP,650000);
 console.log('PASS proof policy: at most six unique real catalog IDs, catalog default route for different stock; explicit current-stock paper retained, source calibration/crop/colour/exposure exact, frame exclusion explicit, original recipe unchanged');
}finally{fs.rmSync(dir,{recursive:true,force:true});}
