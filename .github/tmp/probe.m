#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <objc/runtime.h>
static id<MTLDevice> d;
static void step(const char* s) { printf("    .. %s\n", s); }
static void sizes(void) {
    MTLDataType types[] = {MTLDataTypeTexture, MTLDataTypeSampler, MTLDataTypePointer}; const char* names[] = {"texture", "sampler", "pointer"};
    for (int k = 0; k < 3; ++k) for (int n = 0; n <= 4096; n = n ? n * 64 : 1) {
        MTLArgumentDescriptor* a = [MTLArgumentDescriptor argumentDescriptor]; a.index = 0; a.dataType = types[k]; a.arrayLength = n;
        a.access = k == 1 ? MTLArgumentAccessReadOnly : MTLArgumentAccessReadWrite; if (!k) a.textureType = MTLTextureType2D;
        printf("encoder by descriptor, %s x%d: ", names[k], n); id<MTLArgumentEncoder> e = [d newArgumentEncoderWithArguments:@[a]];
        printf("length %d align %d\n", (int)e.encodedLength, (int)e.alignment); }
}
static void tryIt(const char* space, int count, bool direct) {
    printf("%s x%d %s\n", space, count, direct ? "resource ids" : "encoder");
    NSString* src = [NSString stringWithFormat:@"#include <metal_stdlib>\nusing namespace metal;\nstruct S { array<texture2d<float>, %d> t; };\n"
        "kernel void f(%s S& s [[buffer(0)]], device float4* o [[buffer(1)]], uint i [[thread_position_in_grid]]) { o[i] = s.t[i %% %d].read(uint2(0)); }", count, space, count];
    NSError* e = nil; id<MTLLibrary> lib = [d newLibraryWithSource:src options:nil error:&e];
    if (!lib) { printf("library %s\n", e.localizedDescription.UTF8String); return; }
    step("library"); id<MTLFunction> f = [lib newFunctionWithName:@"f"];
    id<MTLComputePipelineState> p = [d newComputePipelineStateWithFunction:f error:&e];
    if (!p) { printf("pipeline %s\n", e.localizedDescription.UTF8String); return; }
    step("pipeline"); MTLTextureDescriptor* td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm width:1 height:1 mipmapped:NO];
    id<MTLCommandQueue> q = [d newCommandQueue]; id<MTLBuffer> up = [d newBufferWithLength:40 * 256 options:0];
    NSMutableArray* ts = [NSMutableArray array]; td.storageMode = MTLStorageModePrivate;
    id<MTLCommandBuffer> cu = [q commandBuffer]; id<MTLBlitCommandEncoder> b = [cu blitCommandEncoder];
    for (int i = 0; i < 40; ++i) { id<MTLTexture> t = [d newTextureWithDescriptor:td]; uint8_t* px = (uint8_t*)up.contents + i * 256; px[0] = i; px[3] = 255;
        [b copyFromBuffer:up sourceOffset:i * 256 sourceBytesPerRow:256 sourceBytesPerImage:256 sourceSize:MTLSizeMake(1,1,1) toTexture:t destinationSlice:0 destinationLevel:0 destinationOrigin:MTLOriginMake(0,0,0)]; [ts addObject:t]; }
    [b endEncoding]; [cu commit]; [cu waitUntilCompleted]; step("textures");
    id<MTLBuffer> arg;
    if (direct) { arg = [d newBufferWithLength:count * 8 options:0]; MTLResourceID* r = arg.contents; for (int i = 0; i < count; ++i) r[i] = ((id<MTLTexture>)ts[i % 40]).gpuResourceID; printf("    first id %llx %llx\n", ((uint64_t*)arg.contents)[0], ((uint64_t*)arg.contents)[1]); }
    else { id<MTLArgumentEncoder> enc = [f newArgumentEncoderWithBufferIndex:0]; printf("    length %d\n", (int)enc.encodedLength); arg = [d newBufferWithLength:enc.encodedLength options:0]; [enc setArgumentBuffer:arg offset:0]; for (int i = 0; i < count; ++i) [enc setTexture:ts[i % 40] atIndex:i];
        printf("    first words %llx %llx\n", ((uint64_t*)arg.contents)[0], ((uint64_t*)arg.contents)[1]); }
    step("argument buffer"); id<MTLBuffer> out = [d newBufferWithLength:count * 16 options:0];
    id<MTLCommandBuffer> cb = [q commandBuffer]; id<MTLComputeCommandEncoder> c = [cb computeCommandEncoder];
    [c setComputePipelineState:p]; [c setBuffer:arg offset:0 atIndex:0]; [c setBuffer:out offset:0 atIndex:1];
    for (id<MTLTexture> t in ts) [c useResource:t usage:MTLResourceUsageRead];
    [c dispatchThreadgroups:MTLSizeMake(count,1,1) threadsPerThreadgroup:MTLSizeMake(1,1,1)]; [c endEncoding]; [cb commit]; [cb waitUntilCompleted];
    float* o = out.contents; int bad = 0; for (int i = 0; i < count; ++i) if ((int)(o[i * 4] * 255 + 0.5f) != i % 40) ++bad;
    printf("  RESULT status %d %s, wrong %d\n", (int)cb.status, cb.error ? cb.error.localizedDescription.UTF8String : "", bad);
}
static BOOL fam(id s, SEL c, long f) { return (f >= 1001 && f <= 1006) || f == 5001; }
static unsigned long tier(id s, SEL c) { return 1; }
int main(int n, char** v) { @autoreleasepool {
    setvbuf(stdout, NULL, _IONBF, 0);
    d = MTLCreateSystemDefaultDevice(); int t = n > 1 ? atoi(v[1]) : 0;
    if (t == 0) { printf("device %s, tier %d, samplers %d, max buffer %llu\n", class_getName([d class]), (int)d.argumentBuffersSupport + 1, (int)d.maxArgumentBufferSamplerCount, (unsigned long long)d.maxBufferLength); return 0; }
    if (t >= 20) { t -= 20; puts("(raised)"); class_replaceMethod([d class], @selector(supportsFamily:), (IMP)fam, "c@:q"); class_replaceMethod([d class], @selector(argumentBuffersSupport), (IMP)tier, "Q@:"); }
    @try {
    if (t == 1) sizes();
    if (t == 2) tryIt("constant", 16, false);
    if (t == 3) tryIt("constant", 128, false);
    if (t == 4) tryIt("device const", 4096, false);
    if (t == 5) tryIt("constant", 4096, false);
    if (t == 6) tryIt("device const", 16, true);
    if (t == 7) tryIt("device const", 4096, true);
    if (t == 8) tryIt("constant", 4096, true);
    } @catch (NSException* e) { printf("  EXCEPTION %s\n", e.reason.UTF8String); }
} return 0; }
