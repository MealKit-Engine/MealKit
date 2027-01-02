#pragma once

#include "mealkit/core/Reflect.h"
#include "mealkit/data/Tables.h"
#include "mealkit/data/SnapshotUndo.h"
#include "mealkit/data/TableCoeditPort.h"
#include "mealkit/editor/DiskState.h"

#include <string>
#include <vector>

// Tuning pages of the editor [Data] window: edits game tuning (assets/game.tuning, simulation/content hash) and view tuning (assets/view.tuning)
// with types declared by the game DLL. Value instances are of the DLL's types, so they're kept as text before unloading the DLL and put back into the new type.
namespace mealkit::editor {

class TuningPanel : public data::TableCoeditSink {
public:
    static constexpr const char* kPlayViewTuningFile = "play.view.tuning";

    void setProjectDirectory(const std::string& directory) { m_projectDir = directory; }
    // Game tuning type (nullptr before unloading the DLL). Read from the file when first received.
    void setTuningType(const reflect::TypeInfo* type) { setDocType(m_tuning, type); }
    // View tuning (GameModule::viewTuningType)
    void setViewTuningType(const reflect::TypeInfo* type) { setDocType(m_viewTuning, type); }

    // When play starts: writes unsaved tuning values to a temp file and returns the path (empty string if no type = default file)
    std::string writePlayTuning() { return writePlayCopy(m_tuning, "play.tuning"); }
    // Copy of view tuning read by join windows (written when multiplayer play starts, rewritten when values change)
    std::string writePlayViewTuning() { return writePlayCopy(m_viewTuning, kPlayViewTuningFile); }
    // true once if changed (passed to the running game)
    bool takeTuningChanged() { return takeChanged(m_tuning); }
    bool takeViewTuningChanged() { return takeChanged(m_viewTuning); }
    reflect::View tuning() const { return {m_tuning.value.type(), m_tuning.value.data()}; }
    reflect::View viewTuning() const { return {m_viewTuning.value.type(), m_viewTuning.value.data()}; }

    // Resolves game tuning row references against the current tables and adds missing row references to problems ([Tables] panel list)
    void resolveRows(const data::TableIndexList& index, std::vector<std::string>* problems);

    // Play changes stay (docs/DECISIONS.md 2026-11-25): beginPlay() remembers the values play starts with, the fields that differ from them are
    // marked while the doc is open, and when play stops the editor asks about them. Nothing reverts by itself.
    // An edit made in the file on disk during play is not one of them: read again, it is also what those fields started with.
    void beginPlay();
    int playChangeCount() const;  // fields of both docs that differ from the values at play start
    void revertPlayChanges();     // puts the play-start values back (undoable)
    void endPlay();               // forgets the play-start values

    bool dirty() const { return m_tuning.dirty || m_viewTuning.dirty; }
    void saveDirty(); // saves only edited files
    // which: 0 game tuning, 1 view tuning. playing/multiplayer are used for the "applied immediately" hint.
    void drawContent(int which, bool playing, bool multiplayer, const data::TableIndexList& index);
    bool docDirty(int which) const { return (which == 0 ? m_tuning : m_viewTuning).dirty; }
    bool canStep(int which, bool back) const { return (which == 0 ? m_tuning : m_viewTuning).undo.canStep(back); }
    void step(int which, bool back);
    void saveDoc(int which) { save(which == 0 ? m_tuning : m_viewTuning); }
    // Crash recovery: what saving would write now (false: nothing unsaved), and that text put back as one undoable unsaved edit
    bool unsavedText(int which, std::string& out) const;
    bool recoverText(int which, const std::string& text);
    // Every so often: a file changed on disk is read again (game.tuning only while editing, view.tuning also during play).
    // One with unsaved edits asks first
    void reloadChanged(bool editing);
    void revertDoc(int which); // undoable
    // Agent link: sets one value by path as the inspector would (undoable, marked as changed, passed to the running game, not saved). Empty = ok, else why not
    std::string setValue(int which, const std::string& path, const std::string& text);
    // Co-edit session (the table files game.tuning and view.tuning go through the same session as the tables). A change of another editor
    // goes into the values, and into the running game while applyRemote() is on (the panel's own switch, on by default)
    void setCoedit(data::TableCoeditPort* port);
    void coeditUpdate() override;
    void coeditBefore(const std::string& file) override;
    void coeditEvent(const std::string& file, const mkcontract::coedit::Op* remote) override;
    bool applyRemote() const { return m_applyRemote; }
    // Text to show in the status bar (empty string if none)
    std::string takeStatus() { return std::move(m_status); }

private:
    struct Doc {
        const char* file = ""; // file name inside assets
        reflect::Instance value;
        reflect::TextFields text; // keeps values when swapping the DLL
        bool loaded = false;
        bool dirty = false;   // differs from the file
        bool changed = false; // not yet passed to the running game
        DiskState disk;       // changes of the file made elsewhere
        data::SnapshotUndo<reflect::TextFields> undo;
        bool sessionOpen = false; // the co-edit session knows this file
        // D8 tuning A/B presets: presets are assets/<stem>.<name>.tuning beside the file ([Balance] compares them too)
        reflect::Instance saved;  // values in the file, the base of "Compare with: File"
        reflect::TextFields savedText; // the same as text while the DLL is swapped
        std::string slot[2];      // A and B: preset name, empty = the file
        int active = -1;          // slot shown now (-1 = neither applied yet)
        bool compareFile = false; // dots and "Only changed" against the file instead of the defaults
        bool playTracked = false; // beginPlay() ran and endPlay() has not
        reflect::TextFields playText;
        reflect::Instance playBase; // the same values as an instance: the base of the dots while tracked
    };
    static int playDiff(const Doc& doc);

    Doc* docOf(const std::string& file);
    void coeditOpen(Doc& doc);
    void coeditFlush(Doc& doc);
    void coeditAdopt(Doc& doc, const std::string& text, const mkcontract::coedit::Op* remote);
    data::TableCoeditPort* m_coedit = nullptr;
    bool m_applyRemote = true;
    void setDocType(Doc& doc, const reflect::TypeInfo* type);
    std::string docPath(const Doc& doc) const;
    bool load(Doc& doc);
    bool save(Doc& doc);
    std::string writePlayCopy(const Doc& doc, const char* fileName);
    static bool takeChanged(Doc& doc);
    std::string presetPath(const Doc& doc, const std::string& name) const;
    std::vector<std::string> presets(const Doc& doc) const;
    bool applyFile(Doc& doc, const std::string& path); // values from a tuning file, undoable; false if unreadable
    void applySlot(Doc& doc, int slot);
    void drawPresets(Doc& doc);
    void drawDoc(Doc& doc, bool liveInMultiplayer, bool playing, bool multiplayer, const data::TableIndexList& index);

    std::string m_projectDir;
    Doc m_tuning{"game.tuning"};     // game tuning (simulation, content hash)
    Doc m_viewTuning{"view.tuning"}; // view tuning
    std::string m_status;
    char m_search[64] = {};
    bool m_onlyChanged = false;
    char m_presetName[48] = {};
};

} // namespace mealkit::editor
