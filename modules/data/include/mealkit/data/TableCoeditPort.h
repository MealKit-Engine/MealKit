// Vendored copy of module-data v0.1.24; change it in that repo (tools\module.ps1 update), not here.
#pragma once

#include <mkcontract/Coedit.h>

#include <string>

// What the tables panel needs from a co-edit session (the editor's CoeditHub implements it). The session keeps the server's version of every
// table file it has been told about, plus the ops this editor sent that the server has not answered yet.
namespace mealkit::data {

class TableCoeditPort {
public:
    virtual ~TableCoeditPort() = default;
    virtual bool active() const = 0;
    // The table file as it should be here: the server's version with my unanswered ops on it. false: nobody has opened the file in the session
    virtual bool view(const std::string& file, std::string& text) const = 0;
    // An op of mine (a `table` op): goes to the server, and stays in view() until the server answers
    virtual void send(const mkcontract::coedit::Op& op) = 0;
};

// What the session tells the tables panel (the hub calls it from poll()): coeditUpdate() once a frame while a session is on (the panel opens each
// table in it); coeditBefore(file) just before the session's version of a file changes, coeditEvent(file, remote) just after (remote: the op of
// another editor, nullptr: something else changed it, like the server's version replacing mine)
class TableCoeditSink {
public:
    virtual ~TableCoeditSink() = default;
    virtual void coeditUpdate() = 0;
    virtual void coeditBefore(const std::string& file) = 0;
    virtual void coeditEvent(const std::string& file, const mkcontract::coedit::Op* remote) = 0;
};

} // namespace mealkit::data
