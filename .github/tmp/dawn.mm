#import <Foundation/Foundation.h>
#include <webgpu/webgpu_cpp.h>
#include <cstdio>
#include <string>
static std::string t(wgpu::StringView v) { std::string_view s = v; return std::string(s); }
int main() { @autoreleasepool {
    setvbuf(stdout, nullptr, _IONBF, 0);
    static const wgpu::InstanceFeatureName w = wgpu::InstanceFeatureName::TimedWaitAny; wgpu::InstanceDescriptor id; id.requiredFeatureCount = 1; id.requiredFeatures = &w;
    wgpu::Instance in = wgpu::CreateInstance(&id); wgpu::Adapter a;
    for (auto level : {wgpu::FeatureLevel::Core, wgpu::FeatureLevel::Compatibility}) {
        wgpu::RequestAdapterOptions o; o.featureLevel = level; a = nullptr;
        in.WaitAny(in.RequestAdapter(&o, wgpu::CallbackMode::WaitAnyOnly, [&](wgpu::RequestAdapterStatus s, wgpu::Adapter x, wgpu::StringView m) { a = x; printf("level %d: status %d %s\n", (int)level, (int)s, t(m).c_str()); }), UINT64_MAX);
        if (a) break; }
    if (!a) return 1;
    wgpu::AdapterInfo i; a.GetInfo(&i); printf("adapter %s | %s\n", t(i.device).c_str(), t(i.description).c_str());
    for (auto f : {wgpu::FeatureName::TextureCompressionBC, wgpu::FeatureName::RG11B10UfloatRenderable, wgpu::FeatureName::CoreFeaturesAndLimits, wgpu::FeatureName::TextureCompressionASTC, wgpu::FeatureName::Float32Filterable, wgpu::FeatureName::TimestampQuery}) printf("feature %x: %d\n", (unsigned)f, (int)a.HasFeature(f));
    wgpu::Limits l; a.GetLimits(&l); printf("immediates %u sampled %u storageBuffers %u storageTextures %u layers %u size %u groups %u\n", l.maxImmediateSize, l.maxSampledTexturesPerShaderStage, l.maxStorageBuffersPerShaderStage, l.maxStorageTexturesPerShaderStage, l.maxTextureArrayLayers, l.maxTextureDimension2D, l.maxBindGroups);
    wgpu::Limits r; r.maxImmediateSize = 64; r.maxSampledTexturesPerShaderStage = 16; r.maxStorageBuffersPerShaderStage = 7;
    wgpu::FeatureName fs[] = {wgpu::FeatureName::RG11B10UfloatRenderable}; wgpu::DeviceDescriptor dd; dd.requiredLimits = &r; if (a.HasFeature(fs[0])) { dd.requiredFeatureCount = 1; dd.requiredFeatures = fs; }
    dd.SetUncapturedErrorCallback([](const wgpu::Device&, wgpu::ErrorType e, wgpu::StringView m) { printf("ERROR %d %s\n", (int)e, t(m).c_str()); });
    wgpu::Device d; in.WaitAny(a.RequestDevice(&dd, wgpu::CallbackMode::WaitAnyOnly, [&](wgpu::RequestDeviceStatus s, wgpu::Device x, wgpu::StringView m) { d = x; printf("device: status %d %s\n", (int)s, t(m).c_str()); }), UINT64_MAX);
    if (!d) return 1;
    wgpu::TextureDescriptor td; td.size = {512, 512, 12}; td.mipLevelCount = 10; td.usage = wgpu::TextureUsage::TextureBinding | wgpu::TextureUsage::CopyDst | wgpu::TextureUsage::CopySrc; td.format = wgpu::TextureFormat::RGB9E5Ufloat;
    wgpu::Texture x = d.CreateTexture(&td); wgpu::TextureViewDescriptor vd; vd.dimension = wgpu::TextureViewDimension::CubeArray; x.CreateView(&vd); puts("cube array view made");
    wgpu::ShaderSourceWGSL src; src.code = "var<immediate> k: vec4u; @group(0) @binding(0) var<storage, read_write> o: array<vec4f>; @group(1) @binding(0) var c: texture_cube_array<f32>; @group(1) @binding(1) var s: sampler;"
        "@compute @workgroup_size(1) fn f() { o[0] = textureSampleLevel(c, s, vec3f(1,0,0), i32(k.x), 0) + vec4f(k); }"; wgpu::ShaderModuleDescriptor sd; sd.nextInChain = &src;
    wgpu::ComputePipelineDescriptor pd; pd.compute.module = d.CreateShaderModule(&sd); wgpu::PipelineLayout none; auto p = d.CreateComputePipeline(&pd); puts("compute pipeline made");
    bool done = false; in.WaitAny(d.GetQueue().OnSubmittedWorkDone(wgpu::CallbackMode::WaitAnyOnly, [&](wgpu::QueueWorkDoneStatus s, wgpu::StringView) { done = true; printf("queue %d\n", (int)s); }), UINT64_MAX);
} return 0; }
