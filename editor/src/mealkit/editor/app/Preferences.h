#pragma once

#include "mealkit/core/Types.h"
#include "mealkit/platform/Window.h"

#include <map>
#include <string>

// Editor preferences: per user (%LOCALAPPDATA%\MealKit\editor_settings.txt, "key value" lines). Independent of projects.
// Other lines in the same file (language, theme, sizes, toolPath) are read and written by those features and not touched here.
namespace mealkit::editor {

struct Preferences {
    f32 cameraSpeed = 15.0f;          // camera fly speed when the editor starts (values changed with the wheel aren't saved)
    bool compact = false;             // tighter rows, so more fits on small screens
    u32 autosaveSeconds = 90;         // interval for writing unsaved changes to <scene>.autosave (0 = off)
    std::string externalEditor = "code"; // editor used for opening code (VS Code style "-g file:line")
    bool textInCodeEditor = false;    // double-click on a text asset opens it in the code editor above instead of the [Text] window
    bool projectLayout = true;        // keep the window layout per project in build\editor\layout.ini
    f32 snapMove = 0.5f;              // gizmo snap: move (m, also the floor grid spacing)
    f32 snapRotate = 15.0f;           // rotate (degrees)
    f32 snapScale = 0.1f;             // scale
    f32 colorPickerSize = 10.0f;      // color picker width in font heights
    u32 gameAspect = 0;               // play view size preset (Editor kGameAspects): 0 fills the scene tab
    bool playMenus = true;            // solo play starts at the game's first screen (games with menus), like its exe
    bool playRewind = false;          // solo play keeps its past to rewind to (game::PlayOptions::record: memory, and a snapshot every few seconds)
    // Play with several players: simulated network between the editor and the player windows (all 0: off)
    f32 playLagMs = 0.0f;             // added round-trip time
    f32 playJitterMs = 0.0f;          // extra random delay per packet, 0 to this
    f32 playLossPercent = 0.0f;       // dropped packets
    // [Assets] double-click per file extension (".txt" -> "system"): editor, mkrender, mkui, ide, system. Missing = automatic
    std::map<std::string, std::string> openWith;
    WindowPlacement window;           // editor window when it was last closed
};

Preferences loadPreferences();
bool savePreferences(const Preferences& prefs);
// Snap unit input fields (preferences window/viewport toolbar). true if changed (the caller saves)
bool drawSnapSettings(Preferences& prefs);

class PreferencesPanel {
public:
    // true if a value changed (and it was saved)
    bool drawContent(Preferences& prefs);

private:
    char m_editor[260] = {}; // editor path being edited
    bool m_sharedFailed = false; // the suite's settings couldn't be written
    char m_newExt[32] = {};  // file type being added to [Open files with]
};

} // namespace mealkit::editor
