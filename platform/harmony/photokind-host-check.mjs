import assert from 'node:assert/strict';
import fs from 'node:fs';
import {stripTypeScriptTypes} from 'node:module';
const source=fs.readFileSync(new URL('./entry/src/main/ets/model/PhotoKind.ets',import.meta.url),'utf8');
const {mustUseRAW}=await import('data:text/javascript;base64,'+Buffer.from(stripTypeScriptTypes(source)).toString('base64'));
const root=process.argv[2];
if(!root)throw new Error('Pass the directory containing licensed real RAW specimens');
for(const name of ['sony_a7iii.arw','fuji_xt3.raf','canon_r8.cr3','nikon_z6_lossless.nef','panasonic_g9.rw2','om1ii.orf']){
 const fd=fs.openSync(root+'/'+name,'r');
 const header=Buffer.alloc(64);
 try {const n=fs.readSync(fd,header,0,64,0);
   assert(mustUseRAW(name,header.subarray(0,n)));
   assert(mustUseRAW('opaque-provider-URI',header.subarray(0,n)));
   assert(mustUseRAW('renamed.jpg',header.subarray(0,n)));
 }finally{fs.closeSync(fd);}
}
const jpeg=Uint8Array.from([255,216,255,224]);
assert(!mustUseRAW('opaque',jpeg));assert(mustUseRAW('disguised.dng',jpeg));
assert(!mustUseRAW('opaque',Uint8Array.from([137,80,78,71,13,10,26,10])));
assert(!mustUseRAW('opaque',Buffer.from('RIFF0000WEBP')));
assert(!mustUseRAW('opaque',Buffer.from('0000ftypheic0000')));
assert(mustUseRAW('opaque',Buffer.from('0000ftypcrx mif1')));
assert(mustUseRAW('opaque',Uint8Array.from([73,73,42,0])));
console.log('PASS six actual camera RAW files with real/opaque/renamed paths, raster signatures and fail-closed ambiguous containers');
