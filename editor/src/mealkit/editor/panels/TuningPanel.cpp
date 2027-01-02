#include "mealkit/editor/panels/TuningPanel.h"
#include "mealkit/editor/app/EditorColors.h"
#include "mealkit/editor/RecoveryWork.h"

#include "mealkit/core/Log.h"
#include "mealkit/data/TableCoedit.h"
#include "mealkit/editor/FieldEditor.h"
#include "mealkit/editor/ImGuiLayer.h"
#include "mealkit/editor/project/Project.h"
#include "mealkit/editor/Strings.h"
#include "mealkit/platform/Paths.h"

#include <imgui.h>
#include <map>
#include <imgui_internal.h>

namespace mealkit::editor {
namespace {

// Copy of a value instance through its text (Instance owns DLL-typed memory)
void copyValues(const reflect::Instance& from, reflect::Instance& to) {
    to = reflect::Instance(*from.type());
    reflect::TextFields text;
    reflect::toText(*from.type(), from.data(), text);
    reflect::fromText(*from.type(), to.data(), text);
}

} // namespace

std::string TuningPanel::docPath(const Doc& doc) const {
    return m_projectDir.empty() ? std::string() : m_projectDir + MEALKIT_SEP "assets" MEALKIT_SEP + doc.file;
}

void TuningPanel::setDocType(Doc& doc, const reflect::TypeInfo* type) {
    if (doc.value.type()) { // keep the current values as text
        doc.text.clear();
        reflect::toText(*doc.value.type(), doc.value.data(), doc.text);
    }
    reflect::TextFields saved; // the file's values, also kept as text: the old type's code leaves with the DLL
    const bool hadSaved = doc.saved.type() != nullptr;
    if (hadSaved) reflect::toText(*doc.saved.type(), doc.saved.data(), saved);
    doc.saved = reflect::Instance();
    doc.playBase = reflect::Instance(); // also of the old type; rebuilt below from playText
    if (hadSaved) doc.savedText = std::move(saved);
    doc.value = type ? reflect::Instance(*type) : reflect::Instance();
    if (!type) return;
    const auto resetUndo = [&doc] {
        reflect::TextFields now;
        reflect::toText(*doc.value.type(), doc.value.data(), now);
        doc.undo.reset(std::move(now));
    };
    if (!doc.loaded) {
        load(doc);
        doc.loaded = true;
        resetUndo();
    } else {
        std::string unknown;
        reflect::fromText(*type, doc.value.data(), doc.text, &unknown);
        if (!unknown.empty()) MEALKIT_WARN("%s fields no longer declared: %s", doc.file, unknown.c_str());
        doc.saved = reflect::Instance(*type); // the file's values in the new type
        reflect::fromText(*type, doc.saved.data(), doc.savedText);
        doc.changed = true;
        resetUndo();
    }
    if (doc.playTracked) {
        doc.playBase = reflect::Instance(*type);
        reflect::fromText(*type, doc.playBase.data(), doc.playText);
    }
}

bool TuningPanel::load(Doc& doc) {
    if (!doc.value.type()) return false;
    reflect::TextFields oldFile; // during play: what the file had, to tell its edits from play changes
    if (doc.playTracked && doc.saved.type()) reflect::toText(*doc.saved.type(), doc.saved.data(), oldFile);
    const auto follow = [&doc, &oldFile] {
        if (!doc.playTracked) return;
        reflect::TextFields newFile;
        reflect::toText(*doc.saved.type(), doc.saved.data(), newFile);
        doc.playText = playStartAfterReload(doc.playText, oldFile, newFile);
        doc.playBase = reflect::Instance(*doc.value.type());
        reflect::fromText(*doc.value.type(), doc.playBase.data(), doc.playText);
    };
    doc.value = reflect::Instance(*doc.value.type()); // starting from defaults
    const std::string path = docPath(doc);
    doc.dirty = false;
    doc.changed = true;
    doc.active = -1;
    doc.disk.synced(path.empty() ? 0 : fileWriteTime(path));
    if (path.empty() || !fileExists(path)) {
        copyValues(doc.value, doc.saved);
        follow();
        return false;
    }
    std::string error;
    const bool ok = reflect::loadTextFile(*doc.value.type(), doc.value.data(), path, text::kTuning, &error);
    if (!ok) m_status = trf("Could not read the tuning file: %s", error.c_str());
    copyValues(doc.value, doc.saved);
    follow();
    return ok;
}

bool TuningPanel::save(Doc& doc) {
    const std::string path = docPath(doc);
    if (!doc.value.type() || path.empty()) return false;
    const std::string header =
        std::string("MealKit tuning (") + doc.value.type()->name + "). Edit it in the editor's [Tuning] panel.";
    if (!reflect::updateTextFile(*doc.value.type(), doc.value.data(), path, text::kTuning, header.c_str())) {
        m_status = trf("Could not save tuning: %s", path.c_str());
        return false;
    }
    doc.dirty = false;
    doc.disk.synced(fileWriteTime(path));
    copyValues(doc.value, doc.saved);
    m_status = trf("Tuning saved: %s", (std::string("assets/") + doc.file).c_str());
    return true;
}

bool TuningPanel::unsavedText(int which, std::string& out) const {
    const Doc& doc = which == 0 ? m_tuning : m_viewTuning;
    const std::string path = docPath(doc);
    if (!doc.dirty || !doc.value.type() || path.empty()) return false;
    const std::string header = std::string("MealKit tuning (") + doc.value.type()->name + "). Edit it in the editor's [Tuning] panel.";
    return textAfterSave(m_projectDir, path, out, [&](const std::string& scratch) {
        return reflect::updateTextFile(*doc.value.type(), doc.value.data(), scratch, text::kTuning, header.c_str());
    });
}

bool TuningPanel::recoverText(int which, const std::string& text) {
    Doc& doc = which == 0 ? m_tuning : m_viewTuning;
    const std::string scratch = recoveryScratchFile(m_projectDir);
    if (!doc.value.type() || !writeTextFile(scratch, text)) return false;
    const bool ok = applyFile(doc, scratch);
    if (ok) coeditFlush(doc);
    return ok;
}

void TuningPanel::reloadChanged(bool editing) {
    for (Doc* doc : {&m_tuning, &m_viewTuning}) {
        const std::string path = docPath(*doc);
        if (!doc->loaded || !doc->value.type() || path.empty()) continue;
        const bool held = doc == &m_tuning && !editing; // simulation values of a running match
        const DiskChange change = doc->disk.look(fileWriteTime(path), doc->dirty, held);
        if (change == DiskChange::Ask) m_status = trf("%s changed on disk and has unsaved edits: see [Tuning]", doc->file);
        if (change != DiskChange::Reload) continue;
        load(*doc);
        doc->undo.mark(); // Undo brings the old values back
        coeditFlush(*doc);
        MEALKIT_INFO("Hot reload: %s", path.c_str());
        m_status = trf("Reloaded %s", doc->file);
    }
}

void TuningPanel::resolveRows(const data::TableIndexList& index, std::vector<std::string>* problems) {
    if (m_tuning.value.type()) data::resolveRows(*m_tuning.value.type(), m_tuning.value.data(), index, problems, "game.tuning: ");
}

void TuningPanel::saveDirty() {
    if (m_tuning.dirty) save(m_tuning);
    if (m_viewTuning.dirty) save(m_viewTuning);
}

std::string TuningPanel::writePlayCopy(const Doc& doc, const char* fileName) {
    if (!doc.value.type() || m_projectDir.empty()) return {};
    const std::string dir = buildTreeDirectory(m_projectDir, editorBuildName()) + MEALKIT_SEP "play"; // the same folder as PlaySession's
    createDirectories(dir);
    const std::string path = dir + MEALKIT_SEP + fileName;
    return reflect::saveTextFile(*doc.value.type(), doc.value.data(), path, text::kTuning, "editor play (unsaved values)")
               ? path
               : std::string();
}

int TuningPanel::playDiff(const Doc& doc) {
    if (!doc.playTracked || !doc.value.type()) return 0;
    reflect::TextFields nowFields;
    reflect::toText(*doc.value.type(), doc.value.data(), nowFields);
    const std::map<std::string, std::string> now(nowFields.begin(), nowFields.end());
    const std::map<std::string, std::string> before(doc.playText.begin(), doc.playText.end());
    int count = 0;
    for (const auto& [path, value] : now) {
        const auto it = before.find(path);
        if (it == before.end() || it->second != value) ++count;
    }
    for (const auto& entry : before)
        if (!now.count(entry.first)) ++count;
    return count;
}

void TuningPanel::beginPlay() {
    for (Doc* doc : {&m_tuning, &m_viewTuning}) {
        doc->playTracked = false;
        if (!doc->value.type()) continue;
        doc->playText.clear();
        reflect::toText(*doc->value.type(), doc->value.data(), doc->playText);
        doc->playBase = reflect::Instance(*doc->value.type());
        reflect::fromText(*doc->value.type(), doc->playBase.data(), doc->playText);
        doc->playTracked = true;
    }
}

int TuningPanel::playChangeCount() const { return playDiff(m_tuning) + playDiff(m_viewTuning); }

void TuningPanel::revertPlayChanges() {
    for (Doc* doc : {&m_tuning, &m_viewTuning}) {
        if (!playDiff(*doc)) continue;
        doc->value = reflect::Instance(*doc->value.type());
        reflect::fromText(*doc->value.type(), doc->value.data(), doc->playText);
        reflect::TextFields now, file;
        reflect::toText(*doc->value.type(), doc->value.data(), now);
        reflect::toText(*doc->saved.type(), doc->saved.data(), file);
        doc->dirty = now != file;
        doc->changed = true;
        doc->undo.mark();
        coeditFlush(*doc);
    }
}

void TuningPanel::endPlay() {
    for (Doc* doc : {&m_tuning, &m_viewTuning}) {
        doc->playTracked = false;
        doc->playText.clear();
        doc->playBase = reflect::Instance();
    }
}

bool TuningPanel::takeChanged(Doc& doc) {
    const bool changed = doc.changed;
    doc.changed = false;
    return changed;
}

std::string TuningPanel::presetPath(const Doc& doc, const std::string& name) const {
    std::string stem = doc.file;
    stem.resize(stem.size() - 7); // ".tuning"
    return m_projectDir + MEALKIT_SEP "assets" MEALKIT_SEP + stem + "." + name + ".tuning";
}

// Names of assets/<stem>.<name>.tuning
std::vector<std::string> TuningPanel::presets(const Doc& doc) const {
    std::vector<std::string> out;
    if (m_projectDir.empty()) return out;
    std::string prefix = doc.file;
    prefix.resize(prefix.size() - 6); // keeps the dot: "game."
    for (const std::string& f : listFiles(m_projectDir + MEALKIT_SEP "assets", ".tuning"))
        if (f.size() > prefix.size() + 7 && f.rfind(prefix, 0) == 0) out.push_back(f.substr(prefix.size(), f.size() - prefix.size() - 7));
    return out;
}

bool TuningPanel::applyFile(Doc& doc, const std::string& path) {
    reflect::Instance values(*doc.value.type());
    std::string error;
    if (!reflect::loadTextFile(*doc.value.type(), values.data(), path, text::kTuning, &error)) {
        m_status = trf("Could not read the tuning file: %s", error.c_str());
        return false;
    }
    doc.value = std::move(values);
    doc.changed = true;
    reflect::TextFields now, file;
    reflect::toText(*doc.value.type(), doc.value.data(), now);
    reflect::toText(*doc.saved.type(), doc.saved.data(), file);
    doc.dirty = now != file;
    doc.undo.mark();
    return true;
}

std::string TuningPanel::setValue(int which, const std::string& path, const std::string& text) {
    Doc& doc = which == 0 ? m_tuning : m_viewTuning;
    if (!doc.value.type()) return "no tuning type loaded (the game code isn't loaded)";
    const reflect::ValueInfo* value = nullptr;
    void* data = nullptr;
    if (!reflect::resolvePath(*doc.value.type(), doc.value.data(), path, value, data)) return "no field '" + path + "'";
    if (!reflect::setFromText(*doc.value.type(), doc.value.data(), path, text)) return "'" + text + "' is not a valid value for " + path;
    doc.changed = true;
    reflect::TextFields now, file;
    reflect::toText(*doc.value.type(), doc.value.data(), now);
    reflect::toText(*doc.saved.type(), doc.saved.data(), file);
    doc.dirty = now != file;
    doc.undo.mark();
    coeditFlush(doc); // an agent change is a co-edit change like the inspector's
    return {};
}

// Shows slot A or B: a preset, or the file's values when the slot is empty
void TuningPanel::applySlot(Doc& doc, int slot) {
    if (doc.slot[slot].empty()) {
        copyValues(doc.saved, doc.value);
        doc.changed = true;
        doc.dirty = false;
        doc.undo.mark();
    } else if (!applyFile(doc, presetPath(doc, doc.slot[slot]))) return;
    doc.active = slot;
    m_status = trf("Tuning %s: %s", slot == 0 ? "A" : "B", doc.slot[slot].empty() ? tr("(file)") : doc.slot[slot].c_str());
}

void TuningPanel::drawPresets(Doc& doc) {
    const std::vector<std::string> names = presets(doc);
    // A and B: pick a preset (or the file) for each, then switch while playing
    for (int s = 0; s < 2; ++s) {
        ImGui::PushID(s);
        if (s) ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9.0f);
        const char* shown = doc.slot[s].empty() ? tr("(file)") : doc.slot[s].c_str();
        if (beginCombo(s == 0 ? "A" : "B", shown)) {
            if (ImGui::Selectable(tr("(file)"), doc.slot[s].empty())) doc.slot[s].clear();
            for (const std::string& n : names)
                if (ImGui::Selectable(n.c_str(), n == doc.slot[s])) doc.slot[s] = n;
            ImGui::EndCombo();
        }
        ImGui::PopID();
    }
    ImGui::SameLine();
    const int next = doc.active == 0 ? 1 : 0;
    if (ImGui::Button((trf("Show %s", next == 0 ? "A" : "B") + "##ab").c_str())) applySlot(doc, next);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("Puts the other set's values in place. While playing they apply at once."));
    if (doc.active >= 0) {
        ImGui::SameLine();
        ImGui::TextColored(color::kGood, "%s", trf("Showing %s", doc.active == 0 ? "A" : "B").c_str());
    }
    ImGui::SameLine();
    if (iconButton(icon::kAdd, tr("Save as Preset"))) {
        m_presetName[0] = 0;
        ImGui::OpenPopup("##savepreset");
    }
    if (ImGui::BeginPopup("##savepreset")) {
        ImGui::TextUnformatted(tr("Preset name (letters, digits, - and _)"));
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12.0f);
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        const bool enter = ImGui::InputText("##name", m_presetName, sizeof(m_presetName), ImGuiInputTextFlags_EnterReturnsTrue);
        const std::string name = m_presetName;
        bool valid = !name.empty();
        for (char c : name) valid &= (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
        ImGui::BeginDisabled(!valid);
        if (ImGui::Button(tr("Save")) || (enter && valid)) {
            const std::string path = presetPath(doc, name);
            const std::string header = std::string("MealKit tuning preset (") + doc.value.type()->name + "). A/B sets of the editor's [Tuning] panel.";
            if (reflect::saveTextFile(*doc.value.type(), doc.value.data(), path, text::kTuning, header.c_str()))
                m_status = trf("Preset saved: %s", (std::string("assets\\") + fileName(path)).c_str());
            else m_status = trf("Could not save tuning: %s", path.c_str());
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::EndPopup();
    }
}

void TuningPanel::drawDoc(Doc& doc, bool liveInMultiplayer, bool playing, bool multiplayer,
                          const data::TableIndexList& index) {
    const reflect::TypeInfo* type = doc.value.type();
    ImGui::BeginDisabled(!doc.dirty);
    if (iconButton(icon::kSave, doc.dirty ? tr("Save") : iconTip(tr("Save"), tr("Nothing to save")).c_str())) save(doc);
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (iconButton(icon::kRefresh, iconTip(tr("Reload from File"), tr("Drops unsaved edits; Undo brings them back")).c_str())) {
        load(doc);
        doc.undo.mark();
    }
    ImGui::SameLine();
    if (iconButton(icon::kReset, iconTip(tr("Defaults"), tr("Sets every value to its default; Undo takes it back")).c_str())) {
        doc.value = reflect::Instance(*type);
        doc.dirty = doc.changed = true;
        doc.undo.mark();
    }
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("assets" MEALKIT_SEP "%s (%s)%s", doc.file, type->name, doc.dirty ? " *" : "");
    if (doc.disk.asking) {
        ImGui::TextColored(color::kWarning, "%s", tr("The file changed on disk."));
        ImGui::SameLine();
        if (ImGui::SmallButton(tr("Reload"))) {
            load(doc);
            doc.undo.mark();
            coeditFlush(doc);
        }
        ImGui::SameLine();
        if (ImGui::SmallButton(tr("Keep mine"))) {
            doc.disk.synced(fileWriteTime(docPath(doc)));
        }
    }
    if (m_coedit && m_coedit->active()) checkbox(tr("Apply other editors' changes to the running game"), &m_applyRemote);
    if (playing && (!multiplayer || liveInMultiplayer))
        ImGui::TextColored(color::kGood, "%s", tr("Playing: changes apply immediately"));
    else if (playing)
        ImGui::TextColored(color::kWarning, "%s",
                           tr("Changes do not apply during multiplayer play (from the next play)"));
    drawPresets(doc);
    ImGui::Separator();
    ImGui::PushItemWidth(-ImGui::GetContentRegionAvail().x * 0.45f);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14.0f);
    ImGui::InputTextWithHint("##search", tr("Search"), m_search, sizeof(m_search));
    ImGui::SameLine();
    checkbox(tr("Only changed"), &m_onlyChanged);
    ImGui::SameLine();
    // From play start until the stop question is answered, the dots mark what play changed
    const bool marksPlay = doc.playTracked && doc.playBase.type() == type;
    if (marksPlay) {
        ImGui::TextColored(color::kWarning, "%s", trf("Marked: changed since play started (%d)", playDiff(doc)).c_str());
    } else {
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8.0f);
        // The name is in the tooltip: beside the list it was cut off in a narrow window
        const bool open = beginCombo("##compareWith", doc.compareFile ? tr("File") : tr("Defaults"));
        if (!open) ImGui::SetItemTooltip("%s", tr("Compare with"));
        if (open) {
            if (ImGui::Selectable(tr("Defaults"), !doc.compareFile)) doc.compareFile = false;
            if (ImGui::Selectable(tr("File"), doc.compareFile)) doc.compareFile = true;
            ImGui::EndCombo();
        }
    }
    const reflect::Instance defaults(*type);
    const void* base = marksPlay ? doc.playBase.data() : (doc.compareFile && doc.saved.type() ? doc.saved.data() : defaults.data());
    FieldContext context{&index, base};
    context.filter = m_search;
    context.onlyChanged = m_onlyChanged;
    if (drawFields(*type, doc.value.data(), &context)) {
        doc.dirty = doc.changed = true;
        doc.undo.mark();
    }
    ImGui::PopItemWidth();
    if (doc.undo.settle(ImGui::IsAnyItemActive(), [&] {
            reflect::TextFields now;
            reflect::toText(*type, doc.value.data(), now);
            return now;
        }))
        coeditFlush(doc);
}

void TuningPanel::drawContent(int which, bool playing, bool multiplayer, const data::TableIndexList& index) {
    Doc& doc = which == 0 ? m_tuning : m_viewTuning;
    if (doc.value.type()) drawDoc(doc, which == 1, playing, multiplayer, index); // Game = simulation rule values (content hash), Display = outside the hash, applied at once even in multiplayer
    else if (which == 0) ImGui::TextDisabled("%s", tr("Tuning values appear when the game code is loaded."));
    else ImGui::TextDisabled("%s", tr("The game declares no view tuning (ViewTuningType)."));
}

void TuningPanel::revertDoc(int which) {
    Doc& doc = which == 0 ? m_tuning : m_viewTuning;
    load(doc);
    doc.undo.mark();
    coeditFlush(doc);
}

void TuningPanel::step(int which, bool back) {
    Doc& doc = which == 0 ? m_tuning : m_viewTuning;
    reflect::TextFields text;
    if (!doc.value.type() || !doc.undo.step(back, text)) return;
    doc.value = reflect::Instance(*doc.value.type());
    reflect::fromText(*doc.value.type(), doc.value.data(), text);
    doc.dirty = doc.changed = true;
    coeditFlush(doc);
}

// ---------------------------------------------------------------- Co-edit session

TuningPanel::Doc* TuningPanel::docOf(const std::string& file) {
    if (file == m_tuning.file) return &m_tuning;
    if (file == m_viewTuning.file) return &m_viewTuning;
    return nullptr;
}

void TuningPanel::setCoedit(data::TableCoeditPort* port) {
    m_coedit = port;
    m_tuning.sessionOpen = m_viewTuning.sessionOpen = false;
}

void TuningPanel::coeditUpdate() {
    const bool on = m_coedit && m_coedit->active();
    for (Doc* doc : {&m_tuning, &m_viewTuning}) {
        if (!on) doc->sessionOpen = false;
        else if (doc->value.type() && !doc->sessionOpen) coeditOpen(*doc);
    }
}

void TuningPanel::coeditOpen(Doc& doc) {
    doc.sessionOpen = true;
    std::string text;
    if (m_coedit->view(doc.file, text)) { // somebody has the file already: theirs is the one
        coeditAdopt(doc, text, nullptr);
        return;
    }
    reflect::TextFields now;
    reflect::toText(*doc.value.type(), doc.value.data(), now);
    m_coedit->send(data::openTuningOp(doc.file, now));
}

// What this editor changed since the session's version (with my unanswered ops) goes out as ops
void TuningPanel::coeditFlush(Doc& doc) {
    if (!m_coedit || !m_coedit->active() || !doc.sessionOpen || !doc.value.type()) return;
    std::string text;
    if (!m_coedit->view(doc.file, text)) return;
    reflect::TextFields now;
    reflect::toText(*doc.value.type(), doc.value.data(), now);
    for (const mkcontract::coedit::Op& op : data::diffTuningOps(doc.file, data::tuningFromDocText(text), now)) m_coedit->send(op);
}

void TuningPanel::coeditAdopt(Doc& doc, const std::string& text, const mkcontract::coedit::Op* remote) {
    if (!doc.value.type()) return;
    const reflect::TextFields theirs = data::tuningFromDocText(text);
    reflect::TextFields now;
    reflect::toText(*doc.value.type(), doc.value.data(), now);
    const auto same = [](const reflect::TextFields& a, const reflect::TextFields& b) { return std::map<std::string, std::string>(a.begin(), a.end()) == std::map<std::string, std::string>(b.begin(), b.end()); };
    if (!same(now, theirs)) {
        doc.value = reflect::Instance(*doc.value.type());
        reflect::fromText(*doc.value.type(), doc.value.data(), theirs);
        doc.dirty = true;
        if (m_applyRemote) doc.changed = true; // into the running game
        if (remote) m_status = trf("%s changed by another editor", doc.file);
    }
    if (remote) doc.undo.rewrite([&](reflect::TextFields& snapshot) { data::applyTuningOp(snapshot, *remote); });
}

void TuningPanel::coeditBefore(const std::string& file) {
    if (Doc* doc = docOf(file)) coeditFlush(*doc);
}

void TuningPanel::coeditEvent(const std::string& file, const mkcontract::coedit::Op* remote) {
    Doc* doc = docOf(file);
    std::string text;
    if (!doc || !doc->sessionOpen || !m_coedit || !m_coedit->view(file, text)) return;
    coeditAdopt(*doc, text, remote);
}

} // namespace mealkit::editor
