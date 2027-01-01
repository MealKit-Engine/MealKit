#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <objc/runtime.h>
static id<MTLDevice> d;
static void tryIt(NSString* name, int count, bool direct) {
    NSString* src = [NSString stringWithFormat:@"#include <metal_stdlib>\nusing namespace metal;\nstruct S { array<texture2d<float>, %d> t; };\n"
        "kernel void f(device const S& s [[buffer(0)]], device float4* o [[buffer(1)]], uint i [[thread_position_in_grid]]) { o[i] = s.t[i %% %d].read(uint2(0)); }", count, count];
    NSError* e = nil; id<MTLLibrary> lib = [d newLibraryWithSource:src options:nil error:&e];
    if (!lib) { printf("%s %d: library %s\n", name.UTF8String, count, e.localizedDescription.UTF8String); return; }
    id<MTLFunction> f = [lib newFunctionWithName:@"f"];
    id<MTLComputePipelineState> p = [d newComputePipelineStateWithFunction:f error:&e];
    if (!p) { printf("%s %d: pipeline %s\n", name.UTF8String, count, e.localizedDescription.UTF8String); return; }
    MTLTextureDescriptor* td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm width:1 height:1 mipmapped:NO];
    NSMutableArray* ts = [NSMutableArray array];
    for (int i = 0; i < 40; ++i) { id<MTLTexture> t = [d newTextureWithDescriptor:td]; uint8_t px[4] = {(uint8_t)i,(uint8_t)(i*2),0,255}; [t replaceRegion:MTLRegionMake2D(0,0,1,1) mipmapLevel:0 withBytes:px bytesPerRow:4]; [ts addObject:t]; }
    id<MTLBuffer> arg;
    if (direct) { arg = [d newBufferWithLength:count * 8 options:0]; MTLResourceID* r = arg.contents; for (int i = 0; i < count; ++i) r[i] = ((id<MTLTexture>)ts[i % 40]).gpuResourceID; }
    else { id<MTLArgumentEncoder> enc = [f newArgumentEncoderWithBufferIndex:0]; arg = [d newBufferWithLength:enc.encodedLength options:0]; [enc setArgumentBuffer:arg offset:0]; for (int i = 0; i < count; ++i) [enc setTexture:ts[i % 40] atIndex:i]; }
    id<MTLBuffer> out = [d newBufferWithLength:count * 16 options:0];
    id<MTLCommandBuffer> cb = [[d newCommandQueue] commandBuffer]; id<MTLComputeCommandEncoder> c = [cb computeCommandEncoder];
    [c setComputePipelineState:p]; [c setBuffer:arg offset:0 atIndex:0]; [c setBuffer:out offset:0 atIndex:1];
    for (id<MTLTexture> t in ts) [c useResource:t usage:MTLResourceUsageRead];
    [c dispatchThreadgroups:MTLSizeMake(count,1,1) threadsPerThreadgroup:MTLSizeMake(1,1,1)]; [c endEncoding]; [cb commit]; [cb waitUntilCompleted];
    float* o = out.contents; int bad = 0; for (int i = 0; i < count; ++i) if ((int)(o[i * 4] * 255 + 0.5f) != i % 40) ++bad;
    printf("%s %d: status %d %s, wrong %d\n", name.UTF8String, count, (int)cb.status, cb.error ? cb.error.localizedDescription.UTF8String : "", bad);
}
int main(void) { @autoreleasepool {
    setvbuf(stdout, NULL, _IONBF, 0);
    d = MTLCreateSystemDefaultDevice(); printf("device %s (%s), argument tier %d, samplers %d, BC %d\n", d.name.UTF8String, class_getName([d class]), (int)d.argumentBuffersSupport + 1, (int)d.maxArgumentBufferSamplerCount, [d respondsToSelector:@selector(supportsBCTextureCompression)] ? d.supportsBCTextureCompression : -1);
    for (int f = 1001; f <= 1010; ++f) printf("Apple%d %d  ", f - 1000, [d supportsFamily:f]);
    printf("Mac2 %d Metal3 %d\n", [d supportsFamily:2002], [d supportsFamily:5001]);
    tryIt(@"encoder", 31, false); tryIt(@"encoder", 128, false); tryIt(@"encoder", 4096, false); tryIt(@"direct", 31, true); tryIt(@"direct", 4096, true);
} return 0; }
