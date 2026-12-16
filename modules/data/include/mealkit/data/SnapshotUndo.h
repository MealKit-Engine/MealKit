// Vendored copy of module-data v0.1.20; change it in that repo (tools\module.ps1 update), not here.
#pragma once

#include <cstddef>
#include <utility>
#include <vector>

// Undo of a document by snapshots, like mkkit::UndoStack, with one more thing a co-edit session needs: rewrite() changes every snapshot (what somebody
// else did to the document is in the steps too, so undoing my edit doesn't take their edit back).
namespace mealkit::data {


template <class T>
class SnapshotUndo {
public:
    void reset(T now) {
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
    bool step(bool back, T& out) {
        std::vector<T>& from = back ? m_undo : m_redo;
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
        for (T& t : m_undo) change(t);
        for (T& t : m_redo) change(t);
    }
    const T& settled() const { return m_settled; }

private:
    static constexpr size_t kLimit = 100;
    T m_settled;
    std::vector<T> m_undo, m_redo;
    bool m_pending = false;
};

} // namespace mealkit::data
