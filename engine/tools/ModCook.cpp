// mealkit_modcook <mod folder>: converts the glTF, glb and HDR files of a mod folder into the cooked files a shipped game reads (docs/MODDING.md,
// docs/DECISIONS.md 2026-12-16 "Model mods"). Then `<game> --make-mod <folder>` packs them. Needs a development build: the glTF reader is only there
#include "mealkit/game/ModPack.h"

#include <cstdio>
#include <string>

int main(int argc, char** argv) {
    if (argc != 2 || std::string(argv[1]) == "--help") {
        std::printf("usage: mealkit_modcook <mod folder>\n"
                    "  writes <file>.mkmodel / .mkcam for each .glb/.gltf/.vrm and <file>.mkenv for each .hdr under <mod folder>/assets,\n"
                    "  skipping files that are up to date. Then: <game> --make-mod <mod folder>\n");
        return argc == 2 ? 0 : 1;
    }
    return mealkit::game::runCookMod(argv[1]);
}
