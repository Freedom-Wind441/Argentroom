/* Argentroom — explicit, diagnostic-only real LiteRT device work. GPL-3.0-only. */
package com.argentroom.app;

import android.content.Context;
import android.os.Build;
import android.os.Debug;
import android.os.PowerManager;
import android.os.Process;
import android.os.SystemClock;
import com.google.ai.edge.litert.Accelerator;
import com.google.ai.edge.litert.CompiledModel;
import com.google.ai.edge.litert.Environment;
import com.google.ai.edge.litert.TensorBuffer;
import org.json.JSONArray;
import org.json.JSONObject;
import java.io.InputStream;
import java.security.MessageDigest;
import java.util.Arrays;
import java.util.List;

/** Not a release gate, vendor advertisement, or change to the shipping backend.
 * Invoke explicitly on a test-signed, matching test APK; run disconnected and cool.
 */
final class SkinBackendProbe {
    private static final String ASSET = "models/selfie_multiclass_256x256.tflite";
    private static final String SHA = "c6748b1253a99067ef71f7e26ca71096cd449baefa8f101900ea23016507e0e0";
    private static final int INPUT = 256*256*3, OUTPUT = 256*256*6;
    private static final int RUNS = 12;
    private static class Result {
        final JSONObject metrics;
        final float[][] logits;
        Result(JSONObject metrics, float[][] logits) { this.metrics = metrics; this.logits = logits; }
    }
    static String run(Context c) throws Exception {
        final MessageDigest digest = MessageDigest.getInstance("SHA-256");
        long total = 0;
        try (InputStream in = c.getAssets().open(ASSET)) {
            final byte[] b = new byte[64*1024];
            for (int n; (n=in.read(b))>=0;) {
                if (n==0) continue;
                total+=n;digest.update(b,0,n);
            }
        }
        StringBuilder sha = new StringBuilder();
        for (byte b:digest.digest()) sha.append(String.format(java.util.Locale.ROOT,"%02x",b&255));
        if(total!=16371837L || !SHA.equals(sha.toString())) throw new IllegalStateException("model digest mismatch");
        final PowerManager pm = (PowerManager)c.getSystemService(Context.POWER_SERVICE);
        final JSONObject report = new JSONObject();
        report.put("schema","argentroom.skin_backend_probe.v1");
        report.put("modelSha256",SHA);
        report.put("model",Build.MODEL);
        report.put("soc",Build.VERSION.SDK_INT>=31 ? Build.SOC_MODEL : "unavailable");
        report.put("sdk",Build.VERSION.SDK_INT);
        report.put("availableProcessors",Runtime.getRuntime().availableProcessors());
        report.put("thermalStatusBefore",Build.VERSION.SDK_INT>=29 ? pm.getCurrentThermalStatus() : -1);
        final JSONArray rows = new JSONArray();
        final Environment env = Environment.create();
        try {
            report.put("reportedAvailableAccelerators",env.getAvailableAccelerators().toString());
            final float[][] inputs = makeInputs();
            final int cpus = Runtime.getRuntime().availableProcessors();
            final int[] choices = {0,1,2,4,8};
            float[][] reference = null;
            for (int n : choices) {
                if(n>cpus) continue;
                final CompiledModel.Options options = new CompiledModel.Options(Accelerator.CPU);
                if(n>0) options.setCpuOptions(new CompiledModel.CpuOptions(n,null,null));
                Result result = measure(c,env,options,inputs,"CPU"+(n==0?"-runtime-default":"-"+n));
                if(reference==null) reference=result.logits;
                compare(reference,result);
                rows.put(result.metrics);
            }
            if(reference==null) throw new IllegalStateException("missing CPU baseline");
            // The Kotlin 2.3.0 convenience Options(NPU) adds CPU fallback.
            // NONE prevents the single-element automatic fallback. This is
            // still a strict candidate, not device placement proof by itself.
            if(env.getAvailableAccelerators().contains(Accelerator.NPU)) {
                try{
                    Accelerator none = Accelerator.valueOf("NONE");
                    Result result=measure(c,env,new CompiledModel.Options(Accelerator.NPU,none),inputs,"NPU-strict-candidate");
                    compare(reference,result);
                    result.metrics.put("placementProof","unverified; strict compile and real run only");
                    rows.put(result.metrics);
                } catch (Exception | LinkageError e) {
                    rows.put(new JSONObject().put("backend","NPU-strict").put("available",false).put("reason",e.getClass().getSimpleName()));
                }
            } else {
                rows.put(new JSONObject().put("backend","NPU-strict").put("available",false).put("reason","runtime reports no registered NPU; vendor libraries are not shipped in generic APK"));
            }
        } finally { env.close(); }
        report.put("thermalStatusAfter",Build.VERSION.SDK_INT>=29 ? pm.getCurrentThermalStatus() : -1);
        report.put("results",rows);
        report.put("limitations","Synthetic inputs; PSS and process CPU time are noisy whole-process metrics; no rail-power measurement; no device-level A/B inference about film pipeline.");
        return report.toString();
    }
    private static float[][] makeInputs(){
        final float[][] a=new float[3][INPUT];
        for(int i=0;i<INPUT;i+=3){
            int x=(i/3)%256,y=(i/3)/256;
            a[0][i]=x/127.5f-1;a[0][i+1]=y/127.5f-1;a[0][i+2]=(x+y)/255f-1;
            a[1][i]=((x*73+y*19)&255)/127.5f-1;
            a[1][i+1]=((x*17+y*59)&255)/127.5f-1;
            a[1][i+2]=((x*11+y*23)&255)/127.5f-1;
            a[2][i]=a[2][i+1]=a[2][i+2]=0;
        }
        return a;
    }
    private static Result measure(Context c,Environment env,CompiledModel.Options options,float[][] input,String name) throws Exception{
        long begin=SystemClock.elapsedRealtimeNanos();
        CompiledModel model=null;
        List<TensorBuffer> ins=null,outs=null;
        try {
            model=CompiledModel.create(c.getAssets(),ASSET,options,env);
            ins=model.createInputBuffers();
            outs=model.createOutputBuffers();
            long setupNs=SystemClock.elapsedRealtimeNanos()-begin;
            if(ins.size()!=1 || outs.size()!=1) throw new IllegalStateException("unexpected model signature");
            // Exclude first three invocations from warm samples; record first separately.
            long first=SystemClock.elapsedRealtimeNanos();
            ins.get(0).writeFloat(input[0]);model.run(ins,outs);outs.get(0).readFloat();
            long firstNs=SystemClock.elapsedRealtimeNanos()-first;
            for(int i=1;i<3;i++){ins.get(0).writeFloat(input[i]);model.run(ins,outs);outs.get(0).readFloat();}
            long cpuBefore=Process.getElapsedCpuTime();
            long[] elapsed=new long[RUNS];
            float[][] logits=new float[input.length][];
            Debug.MemoryInfo mem=new Debug.MemoryInfo();Debug.getMemoryInfo(mem);
            for(int i=0;i<RUNS;i++){
                final int sample=i%input.length;
                long t=SystemClock.elapsedRealtimeNanos();
                ins.get(0).writeFloat(input[sample]);
                model.run(ins,outs);
                final float[] output=outs.get(0).readFloat();
                elapsed[i]=SystemClock.elapsedRealtimeNanos()-t;
                if(output.length!=OUTPUT) throw new IllegalStateException("invalid tensor shape");
                for(float v:output) if(!Float.isFinite(v)) throw new IllegalStateException("non-finite logits");
                logits[sample]=output;
            }
            long cpuMs=Process.getElapsedCpuTime()-cpuBefore;
            Arrays.sort(elapsed);
            JSONObject row=new JSONObject();
            row.put("backend",name);row.put("available",true);
            row.put("setupMs",setupNs/1e6);row.put("firstInvokeMs",firstNs/1e6);
            row.put("warmP50Ms",(elapsed[5]+elapsed[6])/2e6);
            row.put("warmP90Ms",elapsed[10]/1e6);
            row.put("warmProcessCpuMs",cpuMs);row.put("warmPssKiB",mem.getTotalPss());
            return new Result(row,logits);
        }finally{
            if(outs!=null)for(TensorBuffer t:outs)t.close();
            if(ins!=null)for(TensorBuffer t:ins)t.close();
            if(model!=null)model.close();
        }
    }
    private static void compare(float[][] ref,Result r) throws Exception{
        double mae=0,max=0,skinMAE=0;int same=0;long cells=0,values=0;
        for(int s=0;s<ref.length;s++)for(int i=0;i<OUTPUT;i+=6){
            int aa=0,bb=0;double ma=ref[s][i],mb=r.logits[s][i];
            for(int k=0;k<6;k++){
                float a=ref[s][i+k],b=r.logits[s][i+k];
                double error=Math.abs((double)a-b);mae+=error;max=Math.max(max,error);values++;
                if(a>ref[s][i+aa])aa=k;if(b>r.logits[s][i+bb])bb=k;
                ma=Math.max(ma,a);mb=Math.max(mb,b);
            }
            if(aa==bb)same++;
            double na=0,nb=0,sa=0,sb=0;
            for(int k=0;k<6;k++){
                final double a=Math.exp(ref[s][i+k]-ma),b=Math.exp(r.logits[s][i+k]-mb);
                na+=a;nb+=b;if(k==2||k==3){sa+=a;sb+=b;}
            }
            skinMAE+=Math.abs(sa/na-sb/nb);cells++;
        }
        r.metrics.put("logitMAE",mae/values);r.metrics.put("maxLogitDiff",max);
        r.metrics.put("skinProbabilityMAE",skinMAE/cells);r.metrics.put("argmaxAgreement",same/(double)cells);
    }
}
