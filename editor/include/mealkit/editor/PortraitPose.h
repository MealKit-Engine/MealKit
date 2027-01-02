#pragma once

#include "mealkit/asset/ModelCache.h"

#include <cctype>
#include <string>

namespace mealkit::editor {

// The anim MkEditor --portrait draws: the one asked for, else the model's idle clip, since an avatar is modeled in a T pose, else none (as modeled)
inline std::string portraitPose(const asset::Model& model, const std::string& asked) {
    if (!asked.empty()) return asked;
    for (const asset::AnimationClip& clip : model.clips) {
        std::string name = clip.name;
        for (char& c : name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (name == "idle") return clip.name;
    }
    return {};
}

} // namespace mealkit::editor
