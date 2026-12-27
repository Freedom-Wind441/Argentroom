// SPDX-License-Identifier: GPL-3.0-or-later
// Standard Node N-API host proof, not ArkTS runtime or HAP evidence.
import { createRequire } from 'node:module';
import { readFileSync, writeFileSync, mkdtempSync, rmSync } from 'node:fs';
import { createHash } from 'node:crypto';
import { tmpdir } from 'node:os';
import path from 'node:path';
import assert from 'node:assert/strict';
const [binary,assets,fixture]=process.argv.slice(2);
const native=createRequire(import.meta.url)(path.resolve(binary));
const hash=bytes=>createHash('sha256').update(bytes).digest('hex');
const file=readFileSync(fixture);
assert.equal(hash(file),'a2716529da4bdf3af5db8841a112a9f76b17e8603969259cc5be2366f5f7dec7');
assert.equal(file.subarray(0,8).toString('hex'),'41524750524f4a01');
const bytes=file.readUInt32BE(8),manifest=file.subarray(12,12+bytes),original=file.subarray(12+bytes,-32);
assert.equal(hash(file.subarray(0,-32)),file.subarray(-32).toString('hex'));
const input=native.inspectProject(manifest.buffer.slice(manifest.byteOffset,manifest.byteOffset+manifest.byteLength));
assert.equal(input.sourceBytes,original.length);assert.equal(input.sourceSha256,hash(original));
assert.equal(input.raw,true);assert.equal(input.recipeState,2);
assert.equal(input.recipe.film,'kodak_portra_400');assert.equal(input.recipe.paperID,'kodak_2383');
assert.equal(input.recipe.filmEV,.5);assert.equal(input.recipe.shadows,25);assert.equal(input.recipe.highlights,-15);
assert.equal(input.recipe.halo,.75);assert.equal(input.recipe.headroom,3);
assert.equal(input.recipe.rawWhiteBalance,3);assert.equal(input.recipe.rawTemperature,4200);
assert.ok(Math.abs(input.recipe.rawTint-1.15)<1e-6);
assert.equal(input.masksPending,false);assert.equal(input.geometryPending,false);
const root=mkdtempSync(path.join(tmpdir(),'ar-project-napi-'));
try{
 const imagePath=path.join(root,'original.dng');writeFileSync(imagePath,original,{flag:'wx'});
 native.configure(assets);
 const run=recipe=>native.renderRaw(imagePath,root,true,350000,0,recipe,true);
 const a=await run(input.recipe), b=await run(input.recipe);
 assert.ok(a.rgba.byteLength>0);assert.equal(a.processedBits,16);
 assert.deepEqual(a.rgba,b.rgba);assert.deepEqual(a.reference,b.reference);
 const edit=await run({...input.recipe,filmEV:1});
 assert.notEqual(hash(Buffer.from(a.rgba)),hash(Buffer.from(edit.rgba)));
 assert.equal(hash(readFileSync(imagePath)),input.sourceSha256);
 assert.equal(hash(readFileSync(fixture)),hash(file));
 console.log('PASS real Android container / complete header and source hashes / IRL N-API RAW projection /'+
   ' '+a.processedBits+'-bit real RAW output '+a.width+'x'+a.height+' / deterministic rerender / editable exposure / source identical');
 native.releasePreview();
}finally{rmSync(root,{recursive:true,force:true})}
