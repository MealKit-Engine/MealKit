# Tool design rules

How MkEditor and the suite tools (MkManager, MkAudio, MkUI, MkRender, MkQA, MkFx) look and behave, so they read as one product.
Decisions: `docs/DECISIONS.md` 2026-11-12 "One look for the editor and the tools, icons over words", 2026-11-13 "Suite look follows public design systems" and 2026-11-13 "Adobe Spectrum 2 replaces Fluent 2 and Radix as the token source".
Sources: Adobe Spectrum 2 (colors, shape, type, spacing: the suite is creative tooling like Spectrum's own apps), GNOME HIG (progressive disclosure), Blender HIG and the IntelliJ Platform UI Guidelines (editor tools), Toss's writing (Korean text), Mozilla Fluent (localization). Research note: `notes/archive/UX_DESIGN_REFERENCES_2026-11-13.md` (workspace).

## 1. Icons and words

Two kinds of screens:

- **Work screens** (the editor, the panels and panel toolbars of MkAudio, MkUI, MkRender, MkQA, MkFx): people spend hours here and learn the icons. A row of actions is a row of icon buttons, words go in tooltips (the Blender way, the rest of this section).
- **Occasional screens** (the Manager, a tool's first screen and empty states, dialogs): people open them now and then. Actions are **icon + label** buttons, and each screen has **one main action** drawn as the accent-filled primary button (`New Project`, `Create`). Row actions that are rare (copy path, remove from list) stay in a `More` button and the right-click menu.

- **Icon buttons are square and flat**: clear until hovered, filled with the selection color while a toggle is on (editor `iconButton`, `iconValueButton` for an icon with a count; Manager `App::iconButton`).
- **Panel tabs show the name only** (a glyph on every tab made the strip busy; `docs/DECISIONS.md` 2026-12-21). The title keeps a fixed id after `###` so the saved dock layout survives a language change. MkKit `panelTitle` and the editor's `iconTitle` still take the panel's glyph from the "Panels" table in section 2.
- **Icon-only buttons** for toolbars, row actions, panel headers and the status bar. Each has a tooltip in one form everywhere: **the name, its shortcut dimmed beside it, then what it does in dimmed text** (`Save  Ctrl+S`, below it `The graph and the shader it makes`), and the tooltip still shows while the button is disabled. While it is disabled the text below says why instead (`Select a row first`, `Nothing to save`). MkKit `nameTooltip` draws it: `iconButton` calls it, and it finds the shortcut in the command table by the name. Never add a second `SetTooltip` to an icon button. In the editor write `iconTip(name, about)`.
- **Words stay** where an icon would make people guess:
  - the confirm and cancel buttons of dialogs (`Create`, `Remove`, `Cancel`),
  - menu items: right-click and menu bar items are where people look things up, so they show an icon and the name,
  - a count or a state that is the information itself (`7`, `0.9.2 -> 0.9.4`, `folder missing`),
  - an action with no glyph that clearly fits. Leave it as text instead of inventing an icon, but search the whole font first (about 3,100 names, in the font file itself and in the upstream JSON): the table in section 2 has only the glyphs in use.
- **The same action uses the same glyph in every tool** (table below). When a tool needs a new one, add it to the table first.
- **Every icon action has a second way in**: a right-click menu item with its name, and a shortcut for the common ones. Then icon-only buttons are never the only place an action can be found.
- **Without the icon font** (another OS, the font is missing), the same buttons fall back to their names. Code builds the button from (glyph, name) and never from the glyph alone.
- **No button for what the thing itself already does.** A gesture every panel, list or tab has (double-click a tab to maximize, double-click a row to open, drag an edge) gets a menu item and a shortcut as its second way, not a button on the screen as well. A list that follows its folder by itself has no refresh button. The same count, state or action isn't shown twice on one screen; undo and redo are in the Edit menu, not on each page.
- **Explanations go in tooltips and empty states, not in permanent lines.** Leave out "Right-click for more"-style hints and paragraphs above tables.

## 2. Glyphs

The editor: Fluent UI System Icons (`third_party/fluent-icons`, MIT, 20 px regular faces) on every OS, merged into the UI font (docs/DECISIONS.md 2026-11-22). Glyphs are UTF-8 escapes with the Fluent icon name in a comment, for example `"\xEF\x84\x89" // add` (names from upstream `fonts/FluentSystemIcons-Regular.json`, `ic_fluent_<name>_20_regular`); `editor/include/mealkit/editor/ImGuiLayer.h` `icon::` maps each action below to its Fluent glyph.
The suite tools (Manager, MkAudio, MkUI, MkRender, MkQA, MkFx) use the same font from their own `third_party/fluent-icons`, copied next to the executable, and Pretendard from `third_party/pretendard` the same way. The code point column below is the old Segoe one, kept as the key of each glyph; each tool's icon constants carry the Fluent code point with the Fluent name in a comment.

| Action | Glyph | Code point |
|---|---|---|
| New, add | Add | U+E710 |
| Close, cancel, dismiss | Cancel | U+E711 |
| More | More | U+E712 |
| Settings | Setting | U+E713 |
| Search | Search | U+E721 |
| Refresh, check again | Refresh | U+E72C |
| Favorite off / on | FavoriteStar / FavoriteStarFill | U+E734 / U+E735 |
| Remove from a list (nothing deleted) | Remove | U+E738 |
| Delete files | Delete | U+E74D |
| Upgrade, move up, raise | Up | U+E74A |
| Move down, lower | Fluent `arrow_down` | U+F148 |
| Edit, rename | Edit | U+E70F |
| Play, run, resume / pause / stop | Play / Pause / Stop | U+E768 / U+E769 / U+E71A |
| Loop (a sound, a track, the preview) | RepeatAll (Fluent `arrow_repeat_all`) | U+E8EE |
| Step one tick | Next | U+E893 |
| Save | Save | U+E74E |
| Undo, revert / redo | Undo / Redo | U+E7A7 / U+E7A6 |
| Keep the past to rewind to (play) | Fluent `history` | U+F47E |
| Every value back to its default | Fluent `arrow_reset` | U+F19F |
| Import / export a file of another format (CSV) | Fluent `arrow_import` / `arrow_export_ltr` | U+F159 / U+E0C7 |
| Change the selected table cells by a number (Scale Selected) | Fluent `table_calculator` | U+EEB6 |
| Grid on / off in a 3D view | Fluent `border_all` | U+E19C |
| Snapping on / off (the font has no magnet) | Fluent `grid_dots` | U+E6C4 |
| Collision boxes on / off in a 3D view | Fluent `cube` | U+F335 |
| Clear a log | Clear | U+E894 |
| Accept, approve | Accept | U+E73E |
| Compare two pictures | Fluent `split_vertical` | U+EB60 |
| The mouse plays the screen (Interact) | Fluent `cursor_click` | U+E445 |
| Brushes: flatten / smooth / noise / paint / erase | Fluent `line_horizontal_1` / `blur` / `data_scatter` / `paint_brush` / `eraser` | U+F4E0 / U+F8FA / U+E459 / U+F592 / U+E5E4 |
| Open a web page (repository) | Globe | U+E774 |
| Language (section 4) | LocaleLanguage | U+F2B7 |
| Capture (GPU frame, screenshot) | Camera | U+E722 |
| Set as the start scene | FavoriteStarFill | U+E735 |
| Copy, copy path | Copy | U+E8C8 |
| Cut / paste | Fluent `cut` / `clipboard_paste` | U+F33A / U+F2D5 |
| Linked to a prefab / unlink | Fluent `cube_link` / `link_dismiss` | U+E431 / U+E773 |
| Measure a distance | Fluent `ruler` | U+F67C |
| Open in its program (editor, tool) | OpenInNewWindow | U+E8A7 |
| Folder, import a folder, add a folder | Folder | U+E8B7 |
| Open a file (scene, document) | OpenFile | U+E8E5 |
| Show in Explorer | FolderOpen | U+E838 |
| Send to a shared folder / attach a file | Fluent `share` / `attach` | U+F6AF / U+F1A9 |
| Install, download | Download | U+E896 |
| Update to a newer version | Sync | U+E895 |
| Build | Repair | U+E90F |
| Output, log | Document | U+E8A5 |
| Information / warning / error | Info / Warning / Error | U+E946 / U+E7BA / U+EA39 |
| Visible / hidden, lock / unlock | View / Hide, Lock / Unlock | U+E890 / U+ED1A, U+E72E / U+E785 |

**Panels** (for `panelTitle`/`iconTitle`, section 1; tabs don't draw them). A panel of the same job uses the same glyph in every app; a tool with a new kind of panel adds it here first.

| Panel | Glyph | Code point | Where |
|---|---|---|---|
| Scene or object tree (Hierarchy, Tree, Composition, effect list) | BulletedTree | U+E8FD | editor, MkRender (Hierarchy, Composition), MkUI (Tree), MkFx (Effects) |
| Inspector, properties, detail | (editor `icon::kInspector`) | U+E9E9 | editor, MkRender, MkUI (Properties), MkAudio (Event), MkQA (Detail), MkFx (Effect) |
| Assets, files | Folder | U+E8B7 | editor, MkRender (Assets), MkUI (Files) |
| Scene view | (editor `icon::kCube`) | U+F158 | editor |
| Preview | (editor `icon::kPreview`) | U+E7F4 | editor, MkUI, MkAudio, MkFx, MkRender (Look Dev) |
| Data, values, tables | (editor `icon::kData`) | U+E8EF | editor, MkUI (Values) |
| Environment (sky, light, post) | Brightness | U+E706 | MkRender |
| Stats, performance | (editor `icon::kPerformance`) | U+E9D9 | editor, MkRender (Stats), MkAudio (Loudness) |
| Library, prefabs | Library | U+E8F1 | MkUI |
| Build History (results per build) | Fluent `history` | U+F47E | MkQA |
| Theme (colors, sizes, styles) | Fluent `paint_brush` | U+F592 | MkUI |
| Timeline (keys of an animation), Profiler | Fluent `timeline` | U+ED83 | MkUI, MkAudio (Profiler) |
| Source text | Code | U+E943 | MkUI |
| Lights | Fluent `lightbulb` | U+F4D6 | MkRender |
| Layers | Fluent `layer` | U+F4CB | MkRender |
| Side views | Fluent `board_split` | U+E15D | MkRender |
| Problems | Warning | U+E7BA | MkUI, MkAudio |
| Checks (what a file fails, before and after), Checklists | Fluent `clipboard_task_list_ltr` | U+E361 | MkUI, MkQA |
| Log, output | (editor `icon::kLog`) | U+EA37 | editor |
| Settings | Setting | U+E713 | editor |
| Sound events (list) | Audio | U+E8D6 | MkAudio |
| Buses | MapLayers | U+E81E | MkAudio |
| Music | MusicNote | U+EC4F | MkAudio |
| Mix | Volume | U+E767 | MkAudio |
| Live connection | Connect | U+E703 | MkAudio |
| Bug, crash and replay reports | (editor `icon::kDebug`) | U+EBE8 | MkQA |
| Tests | (editor `icon::kTests`) | U+E9D5 | editor, MkQA |

Kind icons (module keywords, scene object kinds) are listed with their code: `mkcontract::moduleIconKeyword` and the editor's `ImGuiLayer.h` `icon::`.

## 3. Look

### 3.1 Tokens

Every size and color comes from these tables. Pick by the step's job, never a color by eye.

**Colors are chosen in OKLCH** (L lightness, C chroma, h hue): change a token's OKLCH value and convert it to sRGB, never nudge a hex by eye. The **neutral scale** is one blue-gray hue (260) with chroma rising from 0.008 to 0.018 and lightness in even steps, so panels are not dead gray and the steps stay evenly spaced (look taken from Defold, measured in `notes/archive/EDITOR_VISUAL_VS_DEFOLD_2026-12-02.md`). **Text has two levels**: gray 12 for everything, text strong only for the active tab, the selected row and panel titles. The **accent** is one blue and marks "where you are": the selected row's left bar (tabs carry no accent line; the selected tab joins its panel by color). Steps keep the numbering 1..12 so code picks a step by its job:

| Step | OKLCH (L C h) | Value | Job | ImGui |
|---|---|---|---|---|
| gray 1 | 0.250 0.008 260 | `#1F2226` | background base: behind panels, tab strip, status bar, title bar (DWM) | `WindowBg` of the outer window, `MenuBarBg`, `TitleBg*` |
| gray 2 | 0.300 0.010 260 | `#2B2E33` | layer 1: panels, cards | `ChildBg` / panel `WindowBg`, `TabSelected` |
| gray 3 | 0.325 0.011 260 | `#31343A` | layer 2: popups | `PopupBg` |
| gray 4 | 0.345 0.012 260 | `#363940` | controls at rest (fields, filled buttons), hover of flat buttons and clear rows | `FrameBg`, `HeaderHovered`, `ButtonHovered`, `TabHovered` |
| gray 5 | 0.375 0.013 260 | `#3D4148` | selected row, hovered field, pressed flat button | `Header`, `FrameBgHovered`, `ButtonActive` |
| gray 6 | 0.410 0.014 260 | `#464B52` | hovered filled button, borders | `Border`, table borders |
| gray 7 | 0.450 0.015 260 | `#50565E` | pressed filled button, scrollbar grab hovered | `ScrollbarGrabHovered` |
| gray 8 | 0.530 0.016 260 | `#666C75` | disabled text | `TextDisabled` in tools without secondary text |
| gray 9 | 0.620 0.017 260 | `#808791` | outline of an unchecked checkbox or radio button, slider grab (3.8:1 on gray 2) | checkbox helper, `SliderGrab` |
| gray 10 | 0.640 0.017 260 | `#868D97` | placeholder | |
| gray 11 | 0.700 0.018 260 | `#989FAA` | secondary text: dates, hints (5.1:1 on gray 2) | `TextDisabled` |
| gray 12 | 0.840 0.016 260 | `#C5CBD5` | text (8.4:1 on gray 2) | `Text` |
| text strong | 0.960 0.006 255 | `#EFF2F6` | active tab, selected row, panel title (12:1 on gray 2) | `textStrong()` |
| accent | 0.567 0.230 267 (hover 0.620 0.200, down 0.500 0.220) | `#3B63FB` (hover `#507AFD`, down `#2D4FDE`) | the one primary button, check marks, selection bar | primary button, `CheckMark`, `SliderGrabActive` |
| focus | 0.657 0.180 266 | `#5D89FE` | keyboard focus ring | `NavCursor` |

State colors stay as text and icon colors: notice orange `#F39523` (oklch 0.750 0.160 64, needs an action), negative red `#FE6555` (0.700 0.190 29, error, missing), positive green `#2EB675` (0.690 0.150 157, done).

**Shape**: nearly square: fields 4 px rounding, cards and panels 3 px, tooltips and menus square with no outline and tight padding (8x6 px, the Manager 8x5); pills (rounding half the height) only for round buttons such as the editor play button. **Boxes are few**: text and icons sit on the panel; toolbar icons, filter badges and path chips have no fill at rest and fill gray 4 on hover or while on. Only inputs and real buttons (`actionButton`) carry a box. The modal dim is black at 45%. Docked panels are one pixel apart; a splitter keeps the gutter color and turns gray 6 (gray 7 while dragged) under the mouse, and the docking preview is white at 12%. Layers are told apart by color, not outlines: no border on panels and fields; tables have no header band and no zebra rows, only a line under the header and between rows.

**Type ramp** (Spectrum 2 desktop scale, one step up for Korean; Pretendard Regular and SemiBold):

| Name | Size | Weight | Use |
|---|---|---|---|
| Caption | 13 | Regular | shortcuts in tooltips, badge counts |
| Body | 16 | Regular | text |
| Body Strong | 16 | Semibold | names in lists, buttons of occasional screens |
| Body Large | 18 | Regular | empty-state sentence |
| Subtitle | 22 | Semibold | section and panel titles |
| Title | 28 | Semibold | page title on occasional screens |

**Spacing** (4 px grid): 4, 8, 12, 16, 24, 32. Control height 32 on occasional screens, 24 in work-screen toolbars. A two-line list row is 60. Page padding 24 x 20 (occasional) or 10 (work).

### 3.2 Rules

The editor, the suite tools and the Manager take the tokens, theme, fonts, widgets and the command table from MkKit (repo `MkKit`, a tag copied into each `third_party/mkkit`; the engine copies with `tools\update_mkkit.ps1`; DECISIONS 2026-11-30): `applyStyle` (`Screen::Work`; `Screen::Occasional` for the Manager's one-window layout), `loadFonts`, `checkbox`/`radioButton`/`iconButton`/`actionButton`, `searchField`/`emptyState`, `Notices`/`jobLine`, `History`/`UndoStack`, `Commands`/`Palette`/`Shell`, `Form.h`. Change them in MkKit, tag, and move every consumer (MkKit's `tools/bump_mkkit.ps1 -Ref <tag>`); no app keeps its own copy, and each tool's `mkkit_vendor_test` fails on an edited copy.

- **Neutral dark layers**: a background base (gray 1, also the window title bar color through DWM) behind panels (gray 2). Panels are set apart by space and the darker base, not by lines.
- **Tabs are flat**: no fill and no underline. The selected tab joins its panel. The tab strip and the status bar sit on the gutter.
- **The accent is only for selection, focus, active states and the one primary button of an occasional screen** (section 1). No other colored button fills. Other buttons are neutral (gray 4).
- **State colors**: notice orange for "needs an action" (upgrade, not installed), negative red for errors and missing things (values in 3.1). Use them for text and icons (the output icon of a failed job is red), never as button fills.
- **Secondary text is gray 11** (`TextDisabled`): paths, dates, authors, hints. Readable, just quieter.
- **Checkboxes and radio buttons** are the one exception to "no outlines": a gray 4 box on a gray 2 panel is about 1.25:1 and reads as an empty gap, so an unchecked box gets a 1 px (at scale) gray 9 outline, and a checked box is filled with the accent and carries a gray 12 mark (an accent mark on gray 4 is under 3:1). Hover raises the outline to gray 11; disabled dims it like every other control (`DisabledAlpha`). Every control's edge or fill is at least 3:1 against its layer (WCAG 2.1 1.4.11). ImGui has no checkbox colors of its own, so they are drawn through one helper (MkKit's `checkbox`, `radioButton`, which the editor uses too) that pushes `FrameBorderSize`, `Border`, `FrameBg` and `CheckMark`; no direct `ImGui::Checkbox` calls.
- **Hover is one neutral step up**, never the accent. A selected row is gray 5 with a 2 px accent bar on its left (`selectionBar`) and strong text.
- **Show what identifies a row, nothing more** (GNOME HIG): icon, name, one summary line. Paths, folders and sizes go to tooltips, the details of the selection, or `More`. Status shows only when something needs attention (an update, a missing folder, a failed build); a healthy state shows nothing, and no column repeats the same value on every row.
- **Actions sit on the row they act on**: a launcher list opens its row by double-click or Enter, with no Open button on the row; a row's favorite star is always shown, first on the row; an action that fixes a state (`Install Engine 0.9`, `Upgrade`) replaces the state text. No action bar below a list that acts on "the selection".
- **Font**: section 3.1 ramp, before DPI scale. Pretendard Regular and SemiBold on every OS, shipped by each app (`third_party/pretendard`). Without the files, and behind them for characters they lack, MkKit `Fonts.cpp` uses the system fonts: Windows Segoe UI + Malgun Gothic, macOS Arial + Apple SD Gothic Neo, Linux Noto Sans (else DejaVu Sans) + Nanum Gothic (else Noto Sans CJK KR).
- **Form rows** (MkKit `Form.h`): the name in a left column and the control beside it, never wider than 340 px at 100% (`kValueWidth`; a slider across a wide panel is hard to set). In a panel under 190 px the control goes below its name. Two columns of rows when the panel has room for them.
- **Nothing is cut off in a narrow panel**: text ends in "..." with the whole of it in a tooltip (`label`, `fitText`), a row of buttons goes on in the next line (`sameLineIfFits`), tabs get shorter. The menu bar holds menus, the project and the language only; a control of one panel sits in that panel. Check a tool with `--size 1000x640`.
- **Settings most things leave alone** are in a `foldSection`: closed, its title line says what they are.
- **Filter chips** are gray when on, like every other control that isn't the primary button.
- Thin 10 px scrollbars, the shape of section 3.1, the padding and spacing of `applyStyle`.

## 4. Behaviour

- **Text** (Toss's writing): short, plain words, no internal terms (`junction`, `manifest`) on screen. Korean sentences use 해요체 (`폴더를 찾을 수 없어요`), buttons and menu items a verb noun (`열기`, `업데이트`). Say the result (`모듈 2개 업데이트`) and, for errors, what to do next.
- **Every visible string goes through `tr()`** and has its line in every language file (`strings/<code>.txt` of the tool's repository, Korean today; MkKit `Strings.h` has the format); sentences with numbers are one `tr` string with the number in it, never English pieces joined together. Text in a static table is marked `trn("...")` and shown through `tr()`. The strings test of each tool (`mkaudio_strings_test`, `mkui_strings_test`, `mkrender_strings_test`, `mkfx_strings_test`; inside `mkqa_tests` and `mkmanager_tests` for MkQA and the Manager) fails on `tr()`/`trf()`/`trn()` text and panel titles without a line, and on a line whose printf formats differ from the English. Log lines stay English.
- **Commands** (MkKit `Commands.h`; the editor's table is the original): every action of an app is one line in its command table (English name for `tr()`, shortcut, enabled, run). Menus, shortcuts, the command palette and the shortcuts list read that table, so a shortcut shown in a menu is the one that works. No app reads a shortcut with `ImGui::IsKeyPressed` (dialog keys are `confirmPressed`/`cancelPressed`). A shortcut that belongs to a list or view applies only while it has the focus (`keysApply`).
  - **Ctrl+P** opens the command palette: the app's commands and its things (events, screens, objects, reports, projects), Korean or English, with gaps and Korean initial consonants.
  - **F1** lists every command with its key; click one to change it. Each app keeps the user's keys in its own folder (`shortcuts.txt`; the editor `editor_shortcuts.txt`).
  - **Suite shortcuts** (`mkkit::keys`; Ctrl+1..9 is read by MkKit's page switch in `Controls.cpp`): the same job has the same key.

    | Key | Job |
    |---|---|
    | Ctrl+P / F1 | command palette / shortcuts |
    | Ctrl+N / Ctrl+O / Ctrl+S | new main thing / open / save (save also while typing) |
    | Ctrl+Z / Ctrl+Y, Ctrl+Shift+Z | undo / redo |
    | Ctrl+F / Ctrl+, | search / settings |
    | Ctrl+D / Delete / F2 | duplicate / delete or take off a list / rename |
    | Ctrl+1..9 | pages |
    | Shift+Space | maximize the panel under the mouse / restore the layout |
    | F5 | work screens: play (editor, MkRender; MkAudio, MkFx: the preview from the start); occasional screens and MkQA: refresh |
    | Space / Esc / L | MkAudio's preview: play or pause / stop / loop (MkFx: Space plays, L repeats). Space stays with the button or field the keyboard is on |

- **Language** (DECISIONS 2026-11-13 "One suite language"): one setting for the suite, the `language` line of `editor_settings.txt` in the user folder. The Manager's Settings and a LocaleLanguage icon at the right end of each tool's menu bar (MkQA: its top row) both write it; without the line (the first start) the system's language counts, English when there is no file for it. The languages are the files found: `strings/` beside the program and the language packs in the user folder's `languages/`. The icon's list shows each language in its own name (`한국어`, `English`) with a check on the current one, and its tooltip adds `(Language)` while another language is on. Open apps re-read the file once a second when it changed. `--lang <code>` sets one run only (captures).

- **Pages** (occasional screens): few of them, switched by a segmented control in the header (the Manager's `Projects | Tools`), Ctrl+1..9 switch pages, Ctrl+N makes the main new thing, F5 refreshes; the switch tooltips show the shortcut. Things changed now and then (engines, language, default folders) go in a Settings modal behind a gear button (Ctrl+,), not in more pages. Work inside one project (its modules) belongs to the editor, not to the launcher.
- **Notices** (MkKit `Notices`): what just happened. A success goes after a few seconds; a failure stays until closed and can be copied. Work screens show them as a toast at the bottom right of the view; occasional screens use a strip.
- **Status strip** (occasional screens): no permanent status bar. A strip shows only while a job the user started runs, for a few seconds after it succeeds, and until closed after it fails; background checks stay silent unless their result needs attention. The app version goes in the app name's tooltip and Settings.
- **Status bar** (work screens; MkKit `statusBar`): one line at the bottom. Left, the state of the documents (unsaved, problems; a click goes to them); right, what is selected. Notices stay toasts.
- **Panels** (docked work screens; MkKit `DockArea`, `Shell::dock`, DECISIONS 2026-12-22): every panel can fill the window, the same way in the editor and every tool: a double click on its tab (or on a floating panel's title bar), Shift+Space for the one under the mouse, and `Maximize Panel` in the menu with `Reset layout`. A view drawn behind the panels (MkRender) has no tab: Shift+Space over it hides the panels. The menu and status bar stay. While one is maximized a restore button shows after its tab, asking for another panel restores the layout, and the saved layout is never the maximized one. Every panel can also be closed: an X on its tab, shown only while the mouse is over the tab. The View menu (Window in the editor) lists all of them with a check mark on the open ones and opens or closes them; the panel's command (palette, shortcuts, a click in the status bar) opens it and brings it to the front, and `Reset layout` opens every panel (in the editor, those of the picked layout). Closed panels are kept in the layout file. So no panel without a menu item, and no X where nothing brings the panel back. No app calls `ImGui::DockSpaceOverViewport`; a tool draws a panel with `dock.panel(name)` and brings it forward with `dock.show(name)`, not `ImGui::SetWindowFocus`.
- **Projects** (tools that open one; MkKit `ProjectPicker`, DECISIONS 2026-12-22): without a project the window is the start screen, the suite's recent projects and [Open folder...]. With one, its icon and name sit in the menu bar; that menu switches projects and opens this one in the editor or another tool. A project opened in a tool joins the shared recent list. The editor's menu opens the other project in a new window, in its own engine's editor, and has no "Open in" (the Tools menu does that). Switching or closing with unsaved work asks once (`unsavedDialog`: Save, Don't Save, Cancel). Unsaved documents are also kept in the user's folder every 10 s, never in the project (MkKit `Recovery`); after a crash the next start with that project asks once (`recoveryDialog`: Recover, Delete, Ask later), and what is recovered is an unsaved edit that Undo takes back. `mealkit.project` is read through `mkcontract/Project.h` only.
- **Undo**: documents are kept as snapshots in MkKit `History` (`UndoStack` for panels that mark changes); one drag or typed value is one step.
- **Lists** (MkKit `listRow`: picture, name, second line, state): click selects, double-click or Enter opens, Delete removes, the arrow keys move the selection. A right-click menu has the row's actions. Column headers sort where order matters. A truncated path shows in full in its tooltip.
- **Empty states**: one sentence that says what is missing, and the button that fixes it, in the middle of the space (MkKit `emptyState`). No empty tables.
- **Search** (MkKit `searchField`): Ctrl+F focuses it, Esc clears it, it shows `matches / total` while filtering, and a line says when nothing matches (`noMatches`).
- **Long jobs**: show a turning arc with the job name and the seconds so far (MkKit `jobLine`), with the bytes and a bar when the job says how far it is, and a Stop button when it can be stopped. A stopped or failed job that can be done again offers that in the same line. A failed job leaves a short status line and an output button with Copy.
- **Destructive actions** ask first in a small dialog that says what stays (`the folder is kept`, `undo with version control`). Taking a row off a list doesn't ask.

- **Appearance** (`mkkit/Appearance.h`; DECISIONS 2026-12-30): theme (dark, the default; light; high contrast; same as the system), size of everything, size of text and, on Linux, the kind of window are one set for the whole suite, in `editor_settings.txt`. Draw with the style's colors and `mkkit::warning/danger/good/focus`, never a fixed color, so every theme reads. `mkkit::sharedSettings()` draws the rows: the kit's Settings window (Ctrl+,) has them, and the editor's Preferences and the Manager's Settings put them on their own page.
- **Help** (`Shell::help`): a tool names its manual page; the Help menu and Shift+F1 open it online in the user's language, at the part about the panel with the focus.
- **Assets**: pick with `mkkit/AssetPicker.h` (thumbnails), files with `mkkit/FileDialog.h`, long lists with `mkkit/Table.h`, and offer and accept drags between programs with `mkkit/AssetDrag.h`.
- **Window pictures**: `mkkit_golden_test` (`cmake/Golden.cmake`) compares a tool's window with an approved PNG under `tests/window`.

## 5. App identity

Every suite app is recognisable on the taskbar, in the Start menu and on the desktop, not only once it is open.

- **The exe carries its own icon** as resource `1 ICON` in a `.rc` with `#pragma code_page(65001)`, like the editor's `editor/res/MkEditor.rc`. Sizes 16, 20, 24, 32, 40, 48, 64 and 256 px in one `.ico`, made by a script (`tools/make_suite_icons.py` draws every app, the editor's through `tools/make_editor_icon.py`; a new tool adds its function there), never drawn by hand per size.
- **The window uses the same icon** (SDL apps: Windows takes the class icon from resource 1, so nothing else is needed; check the taskbar and Alt+Tab).
- **Shortcuts and the Installed apps entry point at the exe's icon** (`<exe>,0`, Manager `install.ps1`). An exe without an icon resource shows the blank Windows app icon there.
- **One family, the tile**: every app is the same rounded tile (the top-left half one step lighter) in its own color, with one large white symbol in the middle. The color and the symbol say which app: editor orange (cube), Manager blue (four tiles), MkAudio green (waveform), MkUI purple (window), MkRender cyan (lit sphere), QA red (check), MkFx yellow (sparkles), each a Material color with its lighter half one step up. A new tool picks an unused hue and one literal symbol, and adds its function to `make_suite_icons.py`.
- **Drawn the Papirus way** (since 2026-12-17, `docs/DECISIONS.md`; the Papirus icon theme's own conventions): 64×64 grid, flat fills with no gradients, every raised shape (tile, symbol) over a hard black 20 % copy one unit lower with no blur, a one-unit white 20 % highlight along the tile's top edge, rounded corners, one metaphor (the symbol), no letters. 24 px and below use a larger, simpler symbol, not the large one scaled down. Check new icons on both light and dark surfaces (`make_suite_icons.py --out DIR` writes `sheet.png`).
- **Engine logo** (not an app icon): the taped kit box in `docs/brand/` (`tools/make_logo.py`, `docs/DECISIONS.md` 2026-12-17), used for the GitHub organisation, social preview and docs. It has no letters and isn't used as a window icon; the apps use the tiles above.
- **Linux**: the window icon comes from the same drawing, a PNG embedded in the exe (MkKit `SdlAppDesc::iconPng` / `setWindowIcon`, embedded with `mkkit_embed_file`; Manager `ManagerLogo.h`), and the app's `.desktop` entry (`Icon=` the `<App>.png` installed beside the exe, `StartupWMClass=` the exe name, which SDL uses as the X11 class and Wayland app_id) is written when it is installed.
- **Title bar**: dark, in the background base color gray 1 `#1F2226` through DWM (`DWMWA_USE_IMMERSIVE_DARK_MODE`, `DWMWA_CAPTION_COLOR`; MkKit `applyDarkCaption` in `Caption.h`, called by `runSdlApp`), never the light system bar.

## 6. Bringing a tool to this look

A tool is on the suite look only when every line holds; until then it is on the list in section 7. A new tool starts from MkKit's template (MkKit's `tools/new_tool.ps1 -Name <name> -To <folder>`), which passes lines 1 to 5, 8 and 9 from its first screen.

1. MkKit vendored and linked; the window runs through its `runSdlApp` (or `createContext` for an app with its own renderer), which applies the theme. A difference a layout needs is a named variant in the kit (`Screen::Occasional`), not a changed copy.
2. Colors, sizes and spacing from the tokens of section 3.1 (`mkkit/Tokens.h`). Fonts: the ramp of section 3.1 in the two weights of `mkkit::fonts()`, with the icon font merged (section 2).
3. Layout: content on panels over the gutter, tab strip and status bar on the gutter; no full-width ImGui window title bars inside the OS window.
4. Buttons: icon buttons from (glyph, name) on work screens, icon + label and one primary button on occasional screens (section 1), glyphs from the table in section 2. Panel tabs with names only (section 1); checkboxes and radio buttons through the helper of section 3.2.
5. Text: every string through `tr()` with its line in `strings/ko.txt`, written per section 4.
6. Title bar and app icon per section 5.
7. A screenshot of the tool beside the editor at the same DPI shows the same colors and spacing.
8. Actions: every menu item and shortcut from the command table (`Shell`), Ctrl+P and F1 working, the suite shortcuts of section 4, names marked `trn()`.
9. Feedback: notices, job lines, search fields, empty states and undo from MkKit (section 4), no hand-made copy.

## 7. Where each app stands (2026-12-22)

| App | MkKit | Theme, tokens (3.1) | Icon font, icon buttons | Command table, Ctrl+P, F1 | Notices, search, empty states, undo | Korean text | Title bar | App icon |
|---|---|---|---|---|---|---|---|---|
| MkEditor (engine 0.9.59) | 0.10.1 | kit | yes | kit table and palette; shortcuts page in Settings | kit notices and undo; its own search fields and empty states | yes | DWM | yes (`make_editor_icon.py`) |
| MkManager 0.8.0 | 0.10.1 (`Screen::Occasional`) | yes | yes, icon + label | yes | kit search, empty state, job line; its own status strip | yes (follows a language change from a tool) | DWM | yes |
| MkAudio 0.5.4 | 0.10.1 | yes | yes (panel buttons) | yes | yes | yes (language icon) | DWM | yes |
| MkUI Designer 0.24.0 | 0.10.1 | yes | yes (panel buttons) | yes | yes | yes (language icon) | DWM | yes |
| MkRender 0.18.1 | 0.10.1 | yes | yes (panel buttons) | yes | yes | yes (language icon) | DWM | yes |
| MkQA 0.3.0 | 0.10.1 | yes (docked panels) | yes | yes | yes (no undo: it only deletes files, after asking) | yes (language icon) | DWM | yes |
| MkFx 0.3.0 | 0.10.1 (made from the MkKit template, 2026-12-13) | yes | yes (panel buttons) | yes | yes | yes (language icon) | DWM | yes (yellow box, sparkles; 2026-12-17) |

What the design refresh built is in CHANGELOG (2026-12-21). The MkKit column is the tag in each `third_party/mkkit/VERSION.txt` (MkKit itself is at 0.10.1). Update this table when a tool moves.

The start screen, project menu, status bar and unsaved-work question of section 4 are in MkFx, MkQA, MkAudio, MkUI and MkRender (MkQA edits nothing, so it has no question), and the shared list rows in all of them but MkRender, whose hierarchy is a tree. The Manager has the shared project icon and row text. The editor has the project menu; without a project it shows the start screen (engine 0.9.63), and it keeps its own status bar (tasks, notices, fps).
