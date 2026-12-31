#pragma once

#include <imgui.h>
#include <mkkit/Style.h>

// One meaning, one color across the editor panels. Each reads the theme that is on (MkKit Style.h), so use them where they are drawn and
// don't keep a copy.
namespace mealkit::editor::color {

struct Themed {
    ImVec4 (*get)();
    operator ImVec4() const { return get(); }
};
inline constexpr Themed kDanger{+[] { return mkkit::danger(); }};    // errors, missing references, over budget
inline constexpr Themed kWarning{+[] { return mkkit::warning(); }};  // warnings, things that won't apply yet
inline constexpr Themed kGood{+[] { return mkkit::good(); }};        // in sync, applied at once
inline constexpr Themed kChanged{+[] { return mkkit::focus(); }};    // differs from the default, links
inline constexpr Themed kPlay{+[] { return mkkit::colors().light ? mkkit::rgb(0xC45A00) : mkkit::rgb(0xF28C26); }}; // playing

} // namespace mealkit::editor::color
