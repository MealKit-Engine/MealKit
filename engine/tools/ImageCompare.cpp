// ImageCompare: compares two PNGs pixel by pixel (check.ps1 golden images, "Vulkan = DX12", Penpot screens). They must be the same size.
// check.ps1 runs this exe; tools/compare_images.ps1 forwards to it so the documented command keeps working.
//
//   mealkit_imagecompare <a.png> <b.png> [--threshold 2] [--max-bad-percent 0.1] [--max-diff 16] [--ignore-bottom 0] [--diff-out d.png]
//
// A pixel is bad when one of its RGB channels differs by more than threshold (alpha is ignored).
// --ignore-bottom: leaves out that many bottom rows (things that differ per run, like the fps text in the editor status bar).
// --diff-out: when there are bad pixels, writes a difference image (A at 1/4 brightness, bad pixels red).
// Output: "max channel diff ..., N of M pixels over T (P%) - limits: ..." then "SAME" or "DIFFERENT".
// Exit code 0 same, 1 different (bad pixels over max-bad-percent, or the largest difference over max-diff), 2 bad arguments or unreadable images.
// Reads any PNG stb_image reads (8/16-bit, gray, palette, RGB, RGBA). Builds without the engine library.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#if defined(_MSC_VER)
#pragma warning(push, 0)
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#endif
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include "stb_image.h"
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#include "stb_image_write.h"
#if defined(_MSC_VER)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace fs = std::filesystem;

namespace {

struct Image {
    int w = 0, h = 0;
    std::vector<unsigned char> rgba;
};

bool load(const std::string& path, Image& out, std::string& error) {
    std::ifstream f(fs::path(path), std::ios::binary);
    if (!f) {
        error = "cannot open " + path;
        return false;
    }
    std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    int n = 0;
    unsigned char* px = stbi_load_from_memory(bytes.data(), int(bytes.size()), &out.w, &out.h, &n, 4);
    if (!px) {
        error = "not a readable PNG: " + path + " (" + stbi_failure_reason() + ")";
        return false;
    }
    out.rgba.assign(px, px + size_t(out.w) * size_t(out.h) * 4);
    stbi_image_free(px);
    return true;
}

void appendBytes(void* context, void* data, int size) {
    auto* v = static_cast<std::vector<unsigned char>*>(context);
    v->insert(v->end(), static_cast<unsigned char*>(data), static_cast<unsigned char*>(data) + size);
}

bool parseInt(const char* s, int& out) {
    char* end = nullptr;
    long v = std::strtol(s, &end, 10);
    if (end == s || *end) return false;
    out = int(v);
    return true;
}

bool parseDouble(const char* s, double& out) {
    char* end = nullptr;
    out = std::strtod(s, &end);
    return end != s && !*end;
}

int usage(const char* why) {
    std::printf("error: %s\nusage: mealkit_imagecompare <a.png> <b.png> [--threshold 2] [--max-bad-percent 0.1] [--max-diff 16] "
                "[--ignore-bottom 0] [--diff-out d.png]\n",
                why);
    return 2;
}

} // namespace

int main(int argc, char** argv) {
    std::string a, b, diffOut;
    int threshold = 2, maxDiff = 16, ignoreBottom = 0;
    double maxBadPercent = 0.1;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        const bool hasValue = i + 1 < argc;
        if (arg == "--threshold" && hasValue) {
            if (!parseInt(argv[++i], threshold)) return usage("--threshold needs a whole number");
        } else if (arg == "--max-diff" && hasValue) {
            if (!parseInt(argv[++i], maxDiff)) return usage("--max-diff needs a whole number");
        } else if (arg == "--ignore-bottom" && hasValue) {
            if (!parseInt(argv[++i], ignoreBottom)) return usage("--ignore-bottom needs a whole number");
        } else if (arg == "--max-bad-percent" && hasValue) {
            if (!parseDouble(argv[++i], maxBadPercent)) return usage("--max-bad-percent needs a number");
        } else if (arg == "--diff-out" && hasValue) {
            diffOut = argv[++i];
        } else if (arg.rfind("--", 0) == 0) {
            return usage(("unknown or incomplete option " + arg).c_str());
        } else if (a.empty()) {
            a = arg;
        } else if (b.empty()) {
            b = arg;
        } else {
            return usage(("extra argument " + arg).c_str());
        }
    }
    if (a.empty() || b.empty()) return usage("two images are needed");

    Image ia, ib;
    std::string error;
    if (!load(a, ia, error) || !load(b, ib, error)) {
        std::printf("error: %s\n", error.c_str());
        return 2;
    }
    if (ia.w != ib.w || ia.h != ib.h) {
        std::printf("error: size differs: %dx%d vs %dx%d\n", ia.w, ia.h, ib.w, ib.h);
        return 2;
    }

    const int w = ia.w, h = std::max(0, ia.h - std::max(0, ignoreBottom));
    const size_t count = size_t(w) * size_t(h);
    long long largest = 0, bad = 0;
    std::vector<unsigned char> diff(count * 4);
    for (size_t i = 0; i < count; ++i) {
        const unsigned char* pa = &ia.rgba[i * 4];
        const unsigned char* pb = &ib.rgba[i * 4];
        unsigned char* pd = &diff[i * 4];
        int d = 0;
        for (int c = 0; c < 3; ++c) d = std::max(d, std::abs(int(pa[c]) - int(pb[c])));
        largest = std::max<long long>(largest, d);
        if (d > threshold) {
            ++bad;
            pd[0] = 255, pd[1] = 0, pd[2] = 0;
        } else {
            for (int c = 0; c < 3; ++c) pd[c] = static_cast<unsigned char>(pa[c] / 4);
        }
        pd[3] = 255;
    }
    if (bad > 0 && !diffOut.empty()) {
        std::vector<unsigned char> png;
        if (!stbi_write_png_to_func(appendBytes, &png, w, h, 4, diff.data(), w * 4)) {
            std::printf("error: could not encode %s\n", diffOut.c_str());
            return 2;
        }
        std::ofstream o(fs::path(diffOut), std::ios::binary);
        if (!o.write(reinterpret_cast<const char*>(png.data()), std::streamsize(png.size()))) {
            std::printf("error: could not write %s\n", diffOut.c_str());
            return 2;
        }
    }

    const double percent = count > 0 ? 100.0 * double(bad) / double(count) : 0.0;
    const bool same = largest <= maxDiff && percent <= maxBadPercent;
    std::printf("max channel diff %lld, %lld of %zu pixels over %d (%.3f%%) - limits: max %d, %g%%\n", largest, bad, count, threshold, percent,
                maxDiff, maxBadPercent);
    std::printf("%s\n", same ? "SAME" : "DIFFERENT");
    return same ? 0 : 1;
}
