#!/usr/bin/env python3
"""Optional host probe for the unchanged pinned Selfie model, no device inference.
Requires ai-edge-litert==2.3.0, numpy, ml_dtypes. No network fetch or model edits.
"""
import argparse, hashlib, json, os, random, statistics, time
from pathlib import Path
import numpy as np
from ai_edge_litert.compiled_model import CompiledModel
from ai_edge_litert.options import Options, CpuOptions, HardwareAccelerator


def main():
    ap=argparse.ArgumentParser()
    ap.add_argument("model",type=Path)
    ap.add_argument("--out",type=Path,required=True)
    args=ap.parse_args()
    sha=hashlib.sha256(args.model.read_bytes()).hexdigest()
    assert sha=="c6748b1253a99067ef71f7e26ca71096cd449baefa8f101900ea23016507e0e0"
    y,x=np.mgrid[0:256,0:256]
    inputs=[
        np.stack([x/127.5-1,y/127.5-1,(x+y)/255-1],-1).astype('f4'),
        np.stack([((x*73+y*19)&255)/127.5-1,((x*17+y*59)&255)/127.5-1,((x*11+y*23)&255)/127.5-1],-1).astype('f4'),
        np.zeros((256,256,3),'f4'),
    ]
    count=len(os.sched_getaffinity(0)) if hasattr(os,"sched_getaffinity") else os.cpu_count() or 1
    threads=[n for n in [0,1,2,4,6,8] if n<=count]
    handles={}
    rows={}
    def make(backend,n=0):
        t=time.perf_counter()
        cm=CompiledModel.from_file(str(args.model),options=Options(hardware_accelerators=backend,cpu_options=CpuOptions(num_threads=n) if backend==HardwareAccelerator.CPU else None))
        ins=cm.create_input_buffers(0);outs=cm.create_output_buffers(0)
        return cm,ins,outs,(time.perf_counter()-t)*1000
    def run(handle,inp):
        cm,ins,outs,_=handle
        t=time.perf_counter();cpu=time.process_time()
        ins[0].write(inp.ravel())
        cm.run_by_index(0,ins,outs)
        a=outs[0].read(256*256*6,np.float32).reshape(256,256,6).copy()
        assert np.isfinite(a).all()
        return a,(time.perf_counter()-t)*1000,(time.process_time()-cpu)*1000
    try:
        for n in threads:
            handles[n]=make(HardwareAccelerator.CPU,n)
            first=run(handles[n],inputs[0])[1]
            rows[n]={"setup_ms":handles[n][3],"first_ms":first,"times":[],"cpu":[],"output":[]}
            for a in inputs:run(handles[n],a)
        # Interleaved order avoids falsely ranking warm/cold runs by order.
        rng=random.Random(147)
        reference=[]
        for a in inputs:reference.append(run(handles[0],a)[0])
        for trial in range(12):
            order=threads.copy();rng.shuffle(order)
            sample=trial%len(inputs)
            for n in order:
                a,wall,cpu=run(handles[n],inputs[sample])
                r=reference[sample]
                sa=np.exp(a-a.max(2,keepdims=True));sa=sa/sa.sum(2,keepdims=True)
                sr=np.exp(r-r.max(2,keepdims=True));sr=sr/sr.sum(2,keepdims=True)
                rows[n]["times"].append(wall);rows[n]["cpu"].append(cpu)
                rows[n]["output"].append({
                    "max_logit_diff":float(np.max(np.abs(a-r))),
                    "skin_probability_mae":float(np.mean(np.abs(sa[:,:,2:4].sum(2)-sr[:,:,2:4].sum(2)))),
                    "argmax_agree":float(np.mean(a.argmax(2)==r.argmax(2)))})
        reports=[]
        for n,data in rows.items():
            p=sorted(data["times"])
            reports.append({"threads":n,"setup_ms":round(data["setup_ms"],2),"first_ms":round(data["first_ms"],2),
                "warm_p50_ms":round(statistics.median(p),2),"warm_p90_ms":round(p[10],2),
                "process_cpu_p50_ms":round(statistics.median(data["cpu"]),2),
                "max_logit_diff":max(a["max_logit_diff"] for a in data["output"]),
                "skin_probability_mae_max":max(a["skin_probability_mae"] for a in data["output"]),
                "argmax_agreement_min":min(a["argmax_agree"] for a in data["output"])})
        optional={}
        for backend in [HardwareAccelerator.NPU,HardwareAccelerator.GPU]:
            try:
                h=make(backend);run(h,inputs[0]);h[0].close()
                optional[backend.name]="strict compile/run succeeded; placement and device still unverified"
            except Exception as exc:optional[backend.name]=str(exc).splitlines()[0]
        data={"model_sha256":sha,"host":os.uname().machine,"allowed_cores":count,"samples":"three synthetic inputs, same pinned model, interleaved trials; not labeled accuracy or phone",
              "cpu_reports":reports,"optional_backends":optional}
        args.out.write_text(json.dumps(data,indent=2)+"\n")
        print(json.dumps(data,indent=2))
    finally:
        for cm,_,_,_ in handles.values():cm.close()
if __name__=="__main__":main()
