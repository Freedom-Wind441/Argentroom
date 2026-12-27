// SPDX-License-Identifier: GPL-3.0-or-later
// Actual production N-API optical routes using real CC0 camera sensor data.
import fs from 'node:fs';import os from 'node:os';import path from 'node:path';import assert from 'node:assert/strict';
import {createRequire} from 'node:module';import{createHash}from'node:crypto';
const [addon,assets,source]=process.argv.slice(2);
const native=createRequire(import.meta.url)(path.resolve(addon));
const root=fs.mkdtempSync(path.join(os.tmpdir(),'ar-native-route-'));
const sha=x=>createHash('sha256').update(x).digest('hex');
try{
 const hash=sha(fs.readFileSync(source));assert.equal(hash,'50bc64ee8cfbbfb6c0531e29ab428ff985506a16fe2d1d2e74656f21b54505f6');
 native.configure(assets);
 const base={film:'kodak_portra_400',paperID:'kodak_2383',filmEV:.5,paperEV:0,highlights:-15,shadows:25,whites:0,blacks:0,
  halo:.75,headroom:3,fast:true,grain:false,autoExposure:true,rawWhiteBalance:3,rawTemperature:4200,rawTint:1.15};
 async function render(recipe){const p=await native.renderRaw(source,root,true,350000,1400*1024*1024,recipe,false,false);
  assert.equal(p.processedBits,16);assert.equal(p.reference.byteLength,0);return {w:p.width,h:p.height,rgba:Buffer.from(p.rgba)};}
 const old=await render(base),print=await render({...base,outputRoute:1}),scan=await render({...base,outputRoute:2}),
 di=await render({...base,outputRoute:3}),blue=await render({...base,outputRoute:3,digitalBlueCompensation:true});
 assert.deepEqual(old,print);assert.notDeepEqual(print,scan);assert.notDeepEqual(scan,di);
 assert.notDeepEqual(di,blue);assert.deepEqual(di,await render({...base,outputRoute:3,printHighlightExpansion:true}));
 assert.deepEqual(di,await render({...base,outputRoute:3,paperID:'kodak_portra_endura'}));
 const frame={...base,frameFormat:'120_645',frameFog:.6,frameLeaks:.35};
 const diFrame=await render({...frame,outputRoute:3}),scanFrame=await render({...frame,outputRoute:2});
 assert.deepEqual([diFrame.w,diFrame.h],[scanFrame.w,scanFrame.h]);assert.notDeepEqual(diFrame,scanFrame);
 assert.ok(diFrame.w>di.w&&diFrame.h>di.h);
 const positive={...base,film:'fujifilm_velvia_100'};
 assert.deepEqual(await render(positive),await render({...positive,outputRoute:2}));
 assert.equal(native.supportsPrintHighlightExpansion(positive.film,positive.paperID),false);
 assert.equal(native.supportsPrintHighlightExpansion(positive.film,positive.paperID,1),true);
 assert.equal(native.supportsPrintHighlightExpansion(positive.film,positive.paperID,2),false);
 assert.notDeepEqual(await render({...positive,outputRoute:1}),await render({...positive,outputRoute:1,printHighlightExpansion:true}));
 assert.throws(()=>native.validateRecipe({...positive,outputRoute:3}));
 assert.throws(()=>native.validateRecipe({...base,outputRoute:4}));
 assert.equal(sha(fs.readFileSync(source)),hash);
 console.log(JSON.stringify({physicalPrint:sha(print.rgba),negativeScan:sha(scan.rgba),di:sha(di.rgba),
  blue:sha(blue.rgba),width:di.w,height:di.h,frame:[diFrame.w,diFrame.h],
  legacyExact:true,positiveDirectExact:true,positiveDIRejected:true,sourceUnchanged:true}));
}finally{fs.rmSync(root,{recursive:true,force:true});}
