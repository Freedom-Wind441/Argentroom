// SPDX-License-Identifier: GPL-3.0-or-later
// The same production N-API callback under host Node; no claim of ArkTS,
// ImageKit codec or physical device throughput. Pass the addon and a
// specified real decoded RGBA fixture (not committed to the repo).
import {createRequire} from 'node:module';
import {readFileSync} from 'node:fs';
import {performance} from 'node:perf_hooks';
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
const req=createRequire(import.meta.url);
const [addon,fixture,widthArg,heightArg]=process.argv.slice(2);
assert(addon&&fixture);
const n=req(addon);
const width=Number(widthArg),height=Number(heightArg);
const copy=b=>Uint8Array.from(b).buffer;
const asView=b=>new Uint8Array(b);
const sha=b=>createHash('sha256').update(asView(b)).digest('hex');
const old=(stored,w,h,stride,straight)=>{
    let rgba=stored;
    if(stride!==w*4){
        rgba=new ArrayBuffer(w*h*4);
        const s=new Uint8Array(stored),d=new Uint8Array(rgba);
        for(let y=0;y<h;y++)d.set(s.subarray(y*stride,y*stride+w*4),y*w*4);
    }
    const d=new Uint8Array(rgba);
    for(let i=0;i<d.length;i+=4){
        if(straight){
            d[i]=Math.round(d[i]*d[i+3]/255);
            d[i+1]=Math.round(d[i+1]*d[i+3]/255);
            d[i+2]=Math.round(d[i+2]*d[i+3]/255);
        }
        d[i+3]=255;
    }
    return rgba;
};
function same(src,w,h,stride,straight){
    const a=copy(src),b=copy(src),prior=sha(b);
    const expect=old(a,w,h,stride,straight);
    const actual=n.normalizeRgba(b,w,h,stride,straight);
    assert(Buffer.from(expect).equals(Buffer.from(actual)));
    if(stride===w*4)assert.equal(actual,b);
    else {assert.notEqual(actual,b);assert.equal(sha(b),prior);}
    return sha(actual);
}
const alpha=new Uint8Array(256*256*4);
for(let a=0;a<256;a++)for(let c=0;c<256;c++){
    const i=(a*256+c)*4;
    alpha[i]=c;alpha[i+1]=255-c;alpha[i+2]=(c*7+a)&255;alpha[i+3]=a;
}
console.log('ALPHA GRID',same(alpha,256,256,1024,true),
    same(alpha,256,256,1024,false));
let exact=0;
for(const w of [1,3,7,16,31,127,321,641])for(const h of [1,2,5,19])
for(const pad of [0,1,13,64,4096])for(const straight of [false,true]){
    const stride=w*4+pad,b=new Uint8Array(stride*h);
    for(let i=0;i<b.length;i++)b[i]=(i*73+(i>>>7)*17+29)&255;
    same(b,w,h,stride,straight);exact++;
}
console.log('STRIDE/ALPHA exact',exact);
const invalid=[
    [1,1,3,false],[0,1,4,false],[1,0,4,false],[1,1,5,false],
    [1,1,4101,false],[16000,16000,64000,false],[1.5,1,4,false],
    [1,NaN,4,false],[1,1,4,1],[1,1,4,'true']
];
for(const a of invalid){
    const b=new Uint8Array([11,22,33,44]).buffer;
    assert.throws(()=>n.normalizeRgba(b,...a));
    assert.deepEqual([...new Uint8Array(b)],[11,22,33,44]);
}
assert.throws(()=>n.normalizeRgba(new Uint8Array(4),1,1,4,false));
assert.throws(()=>n.normalizeRgba(new SharedArrayBuffer(4),1,1,4,false));
console.log('MALFORMED refused',invalid.length+2);
const raw=new Uint8Array(readFileSync(fixture));
assert.equal(raw.length,width*height*4);
console.log('REAL BUFFER',width,height,raw.length,sha(raw.buffer),same(raw,width,height,width*4,false));
// Use the same decoded RGB as a stress base, with deliberately evolving
// synthetic unpremultiplied alpha; this second source is not a real JPEG.
const synthetic=Uint8Array.from(raw);
for(let i=3;i<synthetic.length;i+=4)synthetic[i]=(i>>>2)&255;
console.log('SYNTHETIC ALPHA',same(synthetic,width,height,width*4,true));
function bench(label,src,w,h,stride,straight){
    const times=[[],[]],hash=same(src,w,h,stride,straight);
    for(let i=-2;i<8;i++){
        for(const k of i%2===0?[0,1]:[1,0]){
            const data=copy(src);
            const start=performance.now();
            const out=k===0?old(data,w,h,stride,straight):n.normalizeRgba(data,w,h,stride,straight);
            const end=performance.now();
            assert.equal(sha(out),hash);
            if(i>=0)times[k].push(end-start);
        }
    }
    const med=x=>[...x].sort((a,b)=>a-b).slice(3,5).reduce((a,b)=>a+b,0)/2;
    console.log('BENCH',label,w*h,'old median ms=',med(times[0]).toFixed(3),'native median ms=',med(times[1]).toFixed(3),
        'old trials=',times[0].map(x=>x.toFixed(3)).join(','),
        'native trials=',times[1].map(x=>x.toFixed(3)).join(','));
}
bench('actual opaque JPEG',raw,width,height,width*4,false);
bench('synthetic straight alpha',synthetic,width,height,width*4,true);
const pad=64, stride=width*4+pad,padded=new Uint8Array(stride*height);
for(let y=0;y<height;y++)padded.set(raw.subarray(y*width*4,(y+1)*width*4),y*stride);
bench('synthetic padded real RGB',padded,width,height,stride,false);
