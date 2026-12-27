// SPDX-License-Identifier: GPL-3.0-only
// Standalone correctness probe only. Build with ARC, macOS 15+ and Xcode 16+.
// This function takes the fixed, trusted 257-pixel fixture from probe.cpp.
#undef device
#undef constant
#undef kernel
#undef thread
#undef BUF
#undef IDX
#import <Metal/Metal.h>
#import <Foundation/Foundation.h>
static_assert(sizeof(Push0)==64 && sizeof(Push1)==36 && sizeof(Push2)==60);
static bool appleTest(const spk::gpu::PointwiseChainRequest& r, Push0 f, Push1 q, Push2 s, const double* ref) {
 @autoreleasepool {
    id<MTLDevice> dev=MTLCreateSystemDefaultDevice();
    id<MTLCommandQueue> queue=[dev newCommandQueue];
    NSError* err=nil;
    NSString* src=[NSString stringWithContentsOfFile:@"Chain.metal" encoding:NSUTF8StringEncoding error:&err];
    if(!src || !queue){NSLog(@"missing source or device %@",err); return false;}
    MTLCompileOptions* opt=[MTLCompileOptions new];
    opt.mathMode=MTLMathModeSafe;
    opt.mathFloatingPointFunctions=MTLMathFloatingPointFunctionsPrecise;
    const char* compiled=getenv("ARGENTROOM_METAL_LIBRARY");
    id<MTLLibrary> lib=compiled ? [dev newLibraryWithURL:[NSURL fileURLWithPath:[NSString stringWithUTF8String:compiled]] error:&err]
        : [dev newLibraryWithSource:src options:opt error:&err];
    if(!lib){NSLog(@"%@",err);return false;}
    NSArray<NSString*>* names=@[@"ar_filming",@"ar_printing",@"ar_scan_spectral_chain"];
    id<MTLComputePipelineState> ps[3];
    for(unsigned j=0;j<3;++j){
        id<MTLFunction> fn=[lib newFunctionWithName:names[j]];
        if(!fn)return false;
        ps[j]=[dev newComputePipelineStateWithFunction:fn error:&err];
        if(!ps[j]){NSLog(@"%@",err);return false;}
    }
    spk::gpu::PointwiseTableSpan tables[]={r.film.tc_lut,r.film.develop_axis,r.film.develop_curve,r.film.dir_axis,r.film.dir_curve,r.print.dye,r.print.illuminant_sensitivity,r.print.paper_axis,r.print.paper_curve,r.scan.dye,r.scan.illuminant_cmf};
    id<MTLBuffer> tb[11];
    for(int i=0;i<11;i++){
        tb[i]=[dev newBufferWithBytes:tables[i].data length:4*tables[i].count options:MTLResourceStorageModeShared];
        if(!tb[i])return false;
    }
    vector<float> baseline(r.input_component_count), out(r.input_component_count);
    baseline[0]=NAN;
    for(unsigned step:{257u,257u,61u}){
        id<MTLBuffer> planes[4];
        for(int i=0;i<4;++i){
            planes[i]=[dev newBufferWithLength:12*step options:((i==1||i==2)?MTLResourceStorageModePrivate:MTLResourceStorageModeShared)];
            if(!planes[i])return false;
        }
        for(unsigned first=0;first<r.pixel_count;first+=step){
            unsigned n=min(step,r.pixel_count-first);
            memcpy(planes[0].contents,r.input_rgb+3*first,n*12);
            memset(planes[3].contents,255,n*12);
            f.npix=q.npix=s.npix=n;
            const void* params[]={&f,&q,&s};
            size_t sizes[]={sizeof f,sizeof q,sizeof s};
            unsigned offsets[]={0,5,9,11};
            id<MTLCommandBuffer> cb=[queue commandBuffer];
            if(!cb)return false;
            for(unsigned j=0;j<3;++j){
                id<MTLComputeCommandEncoder> enc=[cb computeCommandEncoder];
                if(!enc)return false;
                [enc setComputePipelineState:ps[j]];
                [enc setBuffer:planes[j] offset:0 atIndex:0];
                [enc setBuffer:planes[j+1] offset:0 atIndex:1];
                unsigned binding=2;
                for(unsigned t=offsets[j];t<offsets[j+1];t++){
                    [enc setBuffer:tb[t] offset:0 atIndex:binding];
                    ++binding;
                }
                [enc setBytes:params[j] length:sizes[j] atIndex:binding];
                NSUInteger w=ps[j].threadExecutionWidth;
                [enc dispatchThreadgroups:MTLSizeMake((n+w-1)/w,1,1) threadsPerThreadgroup:MTLSizeMake(w,1,1)];
                [enc endEncoding];
            }
            [cb commit]; [cb waitUntilCompleted];
            if(cb.status!=MTLCommandBufferStatusCompleted){NSLog(@"%@",cb.error);return false;}
            memcpy(out.data()+3*first,planes[3].contents,n*12);
        }
        auto e=spk::gpu::test::pointwise_oracle_error(out.data(),ref,out.size());
        printf("Metal step=%u max=%.10g rms=%.10g\n",step,e.max_abs,e.rms);
        if(!(e.max_abs<=2e-5 && e.rms<=5e-6))return false;
        if(isnan(baseline[0]))baseline=out;
        else if(memcmp(out.data(),baseline.data(),4*out.size()))return false;
    }
    return true;
 }
}
