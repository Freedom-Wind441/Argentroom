// Exercise the same pure mapping used by ArkTS. No claim of SDK PixelMap
// execution: these marker-grid operations are the host geometry oracle.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import {stripTypeScriptTypes} from 'node:module';
const source=fs.readFileSync(new URL('./entry/src/main/ets/model/JPEGOrientation.ets',import.meta.url),'utf8');
const {jpegOrientation}=await import('data:text/javascript;base64,'+Buffer.from(stripTypeScriptTypes(source)).toString('base64'));
const expected=['abc/def','cba/fed','fed/cba','def/abc','ad/be/cf','da/eb/fc','fc/eb/da','cf/be/ad'];
const names=['Top-left','Top-right','Bottom-right','Bottom-left','Left-top','Right-top','Right-bottom','Left-bottom'];
function transform({horizontal,vertical,clockwise}) {
 let rows=[['a','b','c'],['d','e','f']];
 if(horizontal)rows=rows.map(r=>r.reverse());
 if(vertical)rows.reverse();
 for(let i=0;i<clockwise/90;i++)rows=rows[0].map((_,x)=>rows.map(r=>r[x]).reverse());
 return rows.map(r=>r.join('')).join('/');
}
for(let n=1;n<=8;n++){
 assert.equal(transform(jpegOrientation(String(n))),expected[n-1]);
 assert.equal(transform(jpegOrientation(names[n-1])),expected[n-1]);
}
assert.equal(transform(jpegOrientation('')),expected[0]);
assert.equal(transform(jpegOrientation('unknown')),expected[0]);
console.log('PASS 8 EXIF orientations × numeric/named metadata, 2 unknown/default cases');
