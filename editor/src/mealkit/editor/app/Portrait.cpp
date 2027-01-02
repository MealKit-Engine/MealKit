// A model drawn alone on a transparent background. The renderer has no transparent targets, so the picture is drawn twice, on black and on white: a
// pixel that didn't change between them is the model, one that changed as much as the background is empty. Works with every material and render
// backend. Drawn at twice the size and averaged down, which gives the edges their soft alpha.
#include "mealkit/editor/app/Portrait.h"

#include "mealkit/asset/ModelCache.h"
#include "mealkit/editor/PortraitPose.h"
#include "mealkit/game/ProjectSettings.h"
#include "mealkit/platform/Image.h"
#include "mealkit/platform/Paths.h"
#include "mealkit/platform/Window.h"
#include "mealkit/render/ModelDraw.h"
#include "mealkit/render/Renderer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace mealkit::editor {
namespace {

constexpr f32 kPi = 3.14159265f;
constexpr f32 kFovY = 20.0f * kPi / 180.0f; // narrow: little perspective distortion on a face
constexpr u32 kSupersample = 2;
constexpr u32 kMaxSide = 4096;

render::FrameParams framed(const asset::Model& model, const PortraitOptions& o) {
    const Vec3 lo = model.boundsMin, hi = model.boundsMax, size = hi - lo;
    // The part of the height in the picture, from a little above the model downwards
    const f32 part = o.framing == "bust" ? 0.42f : o.framing == "half" ? 0.62f : 1.04f;
    const f32 top = hi.y + 0.04f * size.y, bottom = hi.y - part * size.y;
    const f32 aspect = static_cast<f32>(o.width) / static_cast<f32>(o.height);
    const f32 tanHalf = std::tan(kFovY * 0.5f);
    f32 half = 0.5f * (top - bottom);
    // The whole model also has to fit sideways; a bust or half may cut off outstretched arms
    // A character stands at its origin: an arm or a weapon on one side mustn't push the face out of the middle
    const f32 x = model.skinned() && lo.x < 0.0f && hi.x > 0.0f ? 0.0f : (lo.x + hi.x) * 0.5f;
    const f32 reach = std::max(hi.x - x, x - lo.x);
    if (o.framing == "full") half = std::max(half, 0.55f * std::sqrt(4.0f * reach * reach + size.z * size.z) / aspect);
    half = std::max(half, 0.01f);
    const f32 distance = half / tanHalf + 0.5f * size.z;
    const Vec3 center{x, 0.5f * (top + bottom), (lo.z + hi.z) * 0.5f};
    const f32 yaw = o.yaw * kPi / 180.0f;
    const Vec3 eye = center + Vec3{std::sin(yaw), 0.0f, std::cos(yaw)} * distance; // characters face +z
    render::FrameParams frame;
    frame.viewProj = lookAtLH(eye, center, {0, 1, 0}) * perspectiveReversedZ(kFovY, aspect, distance * 0.02f, distance * 4.0f);
    frame.cameraPos = eye;
    frame.cameraForward = normalize(center - eye);
    frame.sunDirection = normalize(Vec3{std::sin(yaw + 0.6f), 0.8f, std::cos(yaw + 0.6f)});
    frame.sunColor = {1.0f, 1.0f, 1.0f};
    frame.skyColor = {0.40f, 0.40f, 0.42f};
    frame.groundColor = {0.22f, 0.21f, 0.20f};
    frame.fogDensity = 0.0f;
    return frame;
}

// black and white: the same picture on the two backgrounds, factor times the wanted size
bool cutOut(const Image& black, const Image& white, u32 factor, Image& out) {
    const auto difference = [&](size_t i) {
        return static_cast<i32>(white.rgba[i]) - black.rgba[i] + white.rgba[i + 1] - black.rgba[i + 1] + white.rgba[i + 2] - black.rgba[i + 2];
    };
    const i32 background = difference(0); // the corner: framed() leaves room above the model
    if (background < 96) return false;
    out.width = black.width / factor;
    out.height = black.height / factor;
    out.rgba.assign(static_cast<size_t>(out.width) * out.height * 4, 0);
    for (u32 y = 0; y < out.height; ++y)
        for (u32 x = 0; x < out.width; ++x) {
            f32 alpha = 0.0f, rgb[3] = {};
            for (u32 sy = 0; sy < factor; ++sy)
                for (u32 sx = 0; sx < factor; ++sx) {
                    const size_t i = (static_cast<size_t>(y * factor + sy) * black.width + x * factor + sx) * 4;
                    f32 a = std::clamp(1.0f - static_cast<f32>(difference(i)) / static_cast<f32>(background), 0.0f, 1.0f);
                    if (a < 0.02f) continue;
                    if (a > 0.98f) a = 1.0f;
                    alpha += a;
                    for (u32 c = 0; c < 3; ++c) rgb[c] += std::max(0.0f, black.rgba[i + c] - (1.0f - a) * black.rgba[c]);
                }
            if (alpha <= 0.0f) continue;
            u8* p = &out.rgba[(static_cast<size_t>(y) * out.width + x) * 4];
            for (u32 c = 0; c < 3; ++c) p[c] = static_cast<u8>(std::min(255.0f, rgb[c] / alpha + 0.5f));
            p[3] = static_cast<u8>(alpha / static_cast<f32>(factor * factor) * 255.0f + 0.5f);
        }
    return true;
}

} // namespace

int renderPortrait(const ProjectInfo& project, const PortraitOptions& o) {
    if (o.framing != "bust" && o.framing != "half" && o.framing != "full") {
        std::printf("PORTRAIT --portrait-frame is bust, half or full\n");
        return 1;
    }
    if (o.width < 16 || o.height < 16 || o.width > kMaxSide || o.height > kMaxSide) {
        std::printf("PORTRAIT size: 16 to %u pixels a side\n", kMaxSide);
        return 1;
    }
    setProjectRoot(project.directory);
    const u32 factor = std::max(o.width, o.height) * kSupersample <= kMaxSide ? kSupersample : 1;
    Window window;
    if (!window.create({"MealKit portrait", 320, 200, kDefaultCaptionColor, WindowShow::Hidden})) return 1;
    render::Renderer renderer;
    if (!renderer.init({window.nativeHandle(), window.width(), window.height(), false, false})) {
        std::printf("PORTRAIT renderer: %s\n", renderer.initError());
        return 1;
    }
    asset::ModelCache models;
    render::ModelUploader uploader(renderer);
    models.setGpu(&uploader);
    {
        asset::ModelKindSettings kinds[asset::kModelKindCount];
        game::modelKindSettings(project.settings, kinds);
        models.setKindSettings(kinds);
    }
    const asset::Model* model = models.get(o.model);
    if (!model || !model->lodCount) {
        std::printf("PORTRAIT cannot load the model %s\n", o.model.c_str());
        renderer.shutdown();
        return 1;
    }
    const std::string pose = portraitPose(*model, o.clip);
    const rhi::RenderTarget target = renderer.createRenderTarget(o.width * factor, o.height * factor);
    render::FrameParams params = framed(*model, o);
    render::DrawList list;
    Image black, white;
    // A few frames first, so that everything the model uses is uploaded; then one on black and one on white
    constexpr u32 kBlack = 4, kWhite = 5;
    for (u32 frame = 0; frame <= kWhite && target && window.pumpMessages(); ++frame) {
        renderer.waitForFrame();
        const f32 shade = frame == kWhite ? 1.0f : 0.0f;
        params.fogColor = {shade, shade, shade}; // without a sky picture this is the background
        list.clear();
        render::addModel(list, *model, model->lods[0], {Vec3{}, 0xFFFFFFFF, Quat{}, Vec3{1, 1, 1}, 0}, pose);
        render::FrameParams screen;
        screen.viewport = {0.0f, 0.0f, static_cast<f32>(window.width()), static_cast<f32>(window.height())};
        if (!renderer.beginFrame(screen)) continue;
        renderer.drawToTarget(target, params, list, render::LightingModel::Pbr);
        if (frame == kBlack) renderer.captureTarget(target, &black);
        if (frame == kWhite) renderer.captureTarget(target, &white);
        renderer.endFrame();
    }
    renderer.shutdown();
    Image out;
    if (black.rgba.empty() || white.rgba.size() != black.rgba.size() || !cutOut(black, white, factor, out)) {
        std::printf("PORTRAIT the model could not be drawn\n");
        return 1;
    }
    if (!savePng(o.png, out)) {
        std::printf("PORTRAIT cannot write %s\n", o.png.c_str());
        return 1;
    }
    std::printf("PORTRAIT %s %ux%u -> %s\n", o.model.c_str(), out.width, out.height, o.png.c_str());
    std::fflush(stdout);
    return 0;
}

} // namespace mealkit::editor
