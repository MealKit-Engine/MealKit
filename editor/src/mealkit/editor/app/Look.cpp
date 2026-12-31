#include "mealkit/editor/app/Look.h"

#include "mealkit/platform/ImGuiPlatform.h"
#include "mealkit/platform/Window.h"

#include <imgui.h>
#include <mkkit/Appearance.h>
#include <mkkit/Style.h>

namespace mealkit::editor {
namespace {

bool g_automated = false;
std::string g_theme;       // --theme
float g_shownScale = 0.0f; // what the style has now
int g_shownTheme = -1;
const void* g_context = nullptr; // the start screen has a Dear ImGui context of its own

void applyArgument() {
    mkkit::Appearance look = mkkit::appearance();
    if (g_theme.empty() || !mkkit::themeFromCode(g_theme, look.theme)) return;
    if (!(look == mkkit::appearance())) mkkit::setAppearance(look);
}

} // namespace

void startLook(bool automated, const std::string& theme) {
    g_automated = automated;
    g_theme = theme;
    if (!automated) mkkit::loadAppearance();
    applyArgument();
}

bool updateLook(Window& window) {
    if (!g_automated && mkkit::followAppearance()) applyArgument();
    if (mkkit::appearance().theme == mkkit::Appearance::Pick::System) mkkit::setSystemLight(imguiSystemLight());
    const float scale = imguiDpiScale(window) * mkkit::appearance().scale;
    const int theme = static_cast<int>(mkkit::theme());
    if (scale == g_shownScale && theme == g_shownTheme && g_context == ImGui::GetCurrentContext()) return false;
    if (theme != g_shownTheme) imguiSetCaption(window, mkkit::colors().gray[1], mkkit::colors().light);
    g_shownScale = scale;
    g_shownTheme = theme;
    g_context = ImGui::GetCurrentContext();
    mkkit::applyStyle(scale);
    mkkit::setTextScale(mkkit::appearance().textScale);
    return true;
}

} // namespace mealkit::editor
