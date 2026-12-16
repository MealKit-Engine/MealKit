// Vendored copy of module-data v0.1.19; change it in that repo (tools\module.ps1 update), not here.
#pragma once

#include "mealkit/data/Tables.h"

#include <utility>
#include <vector>

// Undo of a table by snapshots, like UndoStack, with one more thing a co-edit session needs: rewrite() changes every snapshot (what somebody
// else did to the table is in the steps too, so undoing my edit doesn't take their edit back).
namespace mealkit::editor {

class TableUndo {
public:
    void reset(data::TableText now) {
        m_settled = std::move(now);
        m_undo.clear();
        m_redo.clear();
        m_pending = false;
    }
    void mark() { m_pending = true; }
    // true: a snapshot was taken (one step: no widget is active any more)
    template <class Capture>
    bool settle(bool widgetActive, Capture capture) {
        if (!m_pending || widgetActive) return false;
        m_undo.push_back(std::move(m_settled));
        if (m_undo.size() > kLimit) m_undo.erase(m_undo.begin());
        m_redo.clear();
        m_settled = capture();
        m_pending = false;
        return true;
    }
    bool canStep(bool back) const { return !(back ? m_undo : m_redo).empty(); }
    bool step(bool back, data::TableText& out) {
        std::vector<data::TableText>& from = back ? m_undo : m_redo;
        if (from.empty()) return false;
        (back ? m_redo : m_undo).push_back(std::move(m_settled));
        m_settled = std::move(from.back());
        from.pop_back();
        out = m_settled;
        m_pending = false;
        return true;
    }
    template <class Change>
    void rewrite(Change&& change) {
        change(m_settled);
        for (data::TableText& t : m_undo) change(t);
        for (data::TableText& t : m_redo) change(t);
    }
    const data::TableText& settled() const { return m_settled; }

private:
    static constexpr size_t kLimit = 100;
    data::TableText m_settled;
    std::vector<data::TableText> m_undo, m_redo;
    bool m_pending = false;
};

} // namespace mealkit::editor
