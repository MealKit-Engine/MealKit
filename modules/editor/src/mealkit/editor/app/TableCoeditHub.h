// Vendored copy of module-editor v0.2.57; change it in that repo (tools\module.ps1 update), not here.
#pragma once

// A co-edit session of the table files (docs: notes/COEDIT_TABLES_SCOPE, MealKit-Contract "Co-edit session"): the host runs the ordering server and
// a listener and takes part itself, a joiner connects to a host. poll() once a frame does the network work and tells the tables panel what changed.
// The hub keeps the server's version of every table (what all ops so far made) and the ops of this editor that wait for their answer; view() is
// the first with the second on it, which is what the panel shows. A joiner whose connection breaks keeps editing and connects again every second.
#include "mealkit/data/TableCoeditPort.h"

#include <mkcontract/Coedit.h>
#include <mkcontract/CoeditNet.h>
#include <mkcontract/CoeditSession.h>

#include <chrono>
#include <cstdlib>
#include <deque>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <thread>
#include <vector>

namespace mealkit::editor {

class TableCoeditHub : public data::TableCoeditPort {
public:
    enum class Mode { Off, Host, Join };

    ~TableCoeditHub() override { stop(); }

    bool host(uint16_t port, bool lan, std::string token, std::string& error) {
        stop();
        if (lan && token.empty()) token = randomText(6);
        auto server = std::make_unique<mkcontract::coedit::Server>("@format scene 1\n", kHash, 1000, token);
        if (!server->valid()) {
            error = server->error();
            return false;
        }
        if (!m_listener.listen(port, error, lan)) return false;
        m_server = std::move(server);
        m_mode = Mode::Host;
        m_port = m_listener.port();
        m_lan = lan;
        m_token = token;
        m_nextPeer = 1;
        route(m_server->receive(0, mkcontract::coedit::helloLine(kHash, "Host", token, "host"))); // the host takes part as transport peer 0
        return true;
    }

    bool join(const std::string& address, const std::string& token, std::string& error) {
        using namespace mkcontract::coedit;
        stop();
        const size_t colon = address.rfind(':');
        const int port = colon == std::string::npos ? 0 : std::atoi(address.c_str() + colon + 1);
        if (port <= 0 || port > 65535) {
            error = "Use host:port, like 127.0.0.1:7777";
            return false;
        }
        if (!m_link.connect(address.substr(0, colon), static_cast<uint16_t>(port), 3000, error)) {
            error += " (is the host running, and is its firewall open for this port?)";
            return false;
        }
        m_clientId = randomText(16);
        m_link.send(helloLine(kHash, "Editor " + m_clientId.substr(0, 4), token, m_clientId));
        const auto start = Clock::now();
        while (Clock::now() - start < std::chrono::seconds(10)) {
            const std::vector<std::string> batch = m_link.poll();
            for (size_t at = 0; at < batch.size(); ++at) {
                ServerEvent ev;
                std::string why;
                if (!parseServerLine(batch[at], ev, why)) continue;
                if (ev.kind == ServerEvent::Kind::Reject) {
                    error = ev.text;
                    m_link.close();
                    return false;
                }
                if (ev.kind == ServerEvent::Kind::Welcome) {
                    m_mode = Mode::Join;
                    m_port = static_cast<uint16_t>(port);
                    m_address = address;
                    m_token = token;
                    m_lastHeard = m_lastPing = Clock::now();
                    m_events.clear();
                    m_events.push_back(std::move(ev));
                    for (size_t k = at + 1; k < batch.size(); ++k) { // what came in the same read (the tables)
                        ServerEvent later;
                        if (parseServerLine(batch[k], later, why)) m_events.push_back(std::move(later));
                    }
                    return true;
                }
            }
            if (!m_link.open()) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        error = "No answer from " + address;
        m_link.close();
        return false;
    }

    void stop() {
        if (m_mode == Mode::Join && m_link.open()) m_link.send(mkcontract::coedit::byeLine());
        m_link.close();
        m_remote.clear();
        m_listener.close();
        m_server.reset();
        m_events.clear();
        m_confirmed.clear();
        m_pending.clear();
        m_mode = Mode::Off;
        m_port = 0;
        m_peers = 1;
        m_lan = false;
        m_lost = m_resuming = false;
        m_token.clear();
    }

    Mode mode() const { return m_mode; }
    bool lan() const { return m_lan; }
    uint16_t port() const { return m_port; }
    const std::string& token() const { return m_token; }
    size_t participants() const { return m_mode == Mode::Host && m_server ? m_server->participants() : m_peers; }
    bool reconnecting() const { return m_mode == Mode::Join && !m_link.open(); }
    std::string takeNotice() {
        if (m_notices.empty()) return {};
        std::string text = std::move(m_notices.front());
        m_notices.pop_front();
        return text;
    }

    // ---- TableCoeditPort
    bool active() const override { return m_mode != Mode::Off; }

    bool view(const std::string& file, std::string& text) const override {
        using namespace mkcontract::coedit;
        TableDoc doc;
        std::string why;
        bool have = false;
        if (const auto it = m_confirmed.find(file); it != m_confirmed.end()) have = doc.parse(it->second.text(), why);
        for (const Pending& p : m_pending) {
            if (p.op.key != file) continue;
            if (!have && p.op.how == "o") have = doc.parse(p.op.value, why); // my own open, not answered yet
            else if (have) doc.apply(p.op);
        }
        if (have) text = doc.text();
        return have;
    }

    void send(const mkcontract::coedit::Op& op) override {
        m_pending.push_back({++m_cseq, op});
        sendLine(mkcontract::coedit::opLine(m_cseq, op));
    }

    // Network and the server's ops for the tables; call once a frame
    void poll(data::TableCoeditSink* tables) {
        using namespace mkcontract::coedit;
        const auto now = Clock::now();
        if (m_mode == Mode::Host && m_server) {
            for (mkcontract::coedit::net::Connection& c : m_listener.accept()) m_remote[m_nextPeer++] = std::move(c);
            for (auto it = m_remote.begin(); it != m_remote.end();) {
                const uint32_t peer = it->first;
                const std::vector<std::string> lines = it->second.poll();
                const bool open = it->second.open();
                for (const std::string& line : lines) route(m_server->receive(peer, line));
                if (!open) {
                    it = m_remote.erase(it);
                    route(m_server->disconnect(peer));
                } else {
                    ++it;
                }
            }
            m_peers = static_cast<uint32_t>(m_server->participants());
        } else if (m_mode == Mode::Join) {
            if (m_link.open()) {
                const std::vector<std::string> lines = m_link.poll();
                for (const std::string& line : lines) pushLine(line);
                if (!lines.empty()) m_lastHeard = now;
                if (!m_link.open() && !m_lost) lose(now);
                else if (!m_resuming && now - m_lastPing > std::chrono::seconds(1)) {
                    m_lastPing = now;
                    m_link.send(pingLine());
                }
            }
            if (!m_link.open()) {
                if (!m_lost) lose(now);
                m_resuming = false;
                tryReconnect(now);
                if (m_mode == Mode::Off) return;
            }
        }
        while (!m_events.empty()) {
            const ServerEvent ev = std::move(m_events.front());
            m_events.pop_front();
            if (ev.kind == ServerEvent::Kind::Reject && m_mode == Mode::Join) {
                m_notices.push_back("The session ended: " + ev.text);
                std::deque<std::string> keep = std::move(m_notices);
                stop();
                m_notices = std::move(keep);
                return;
            }
            handle(ev, tables);
        }
        if (m_mode != Mode::Off && tables) tables->coeditUpdate();
    }

private:
    using Clock = std::chrono::steady_clock;
    static constexpr const char* kHash = "mealkit-tables";
    struct Pending {
        uint32_t cseq;
        mkcontract::coedit::Op op;
    };

    static std::string randomText(size_t digits) {
        static std::random_device device;
        std::string text;
        for (size_t i = 0; i < digits; ++i) text += "0123456789abcdef"[device() % 16];
        return text;
    }

    void lose(Clock::time_point now) {
        m_lost = true;
        m_lostAt = m_nextTry = now;
        m_resuming = false;
        m_notices.push_back("The connection to the host is lost: connecting again");
    }

    void pushLine(const std::string& line) {
        mkcontract::coedit::ServerEvent ev;
        std::string why;
        if (mkcontract::coedit::parseServerLine(line, ev, why)) m_events.push_back(std::move(ev));
    }

    void route(const std::vector<mkcontract::coedit::Server::Out>& out) {
        for (const auto& o : out) {
            if (o.peer == 0) pushLine(o.line);
            else if (const auto it = m_remote.find(o.peer); it != m_remote.end()) it->second.send(o.line);
        }
    }

    void sendLine(const std::string& line) {
        if (m_mode == Mode::Host && m_server) route(m_server->receive(0, line));
        else if (m_mode == Mode::Join && !m_resuming) m_link.send(line); // while coming back the changes wait in m_pending
    }

    void tryReconnect(Clock::time_point now) {
        using namespace mkcontract::coedit;
        if (now - m_lostAt > std::chrono::seconds(120)) {
            m_notices.push_back("The session ended: the host did not answer for 2 minutes");
            std::deque<std::string> keep = std::move(m_notices);
            stop();
            m_notices = std::move(keep);
            return;
        }
        if (now < m_nextTry) return;
        m_nextTry = now + std::chrono::seconds(1);
        std::string error;
        if (!m_link.connect(m_address.substr(0, m_address.rfind(':')), m_port, 300, error)) return;
        m_resuming = true;
        m_link.send(helloLine(kHash, "Editor " + m_clientId.substr(0, 4), m_token, m_clientId, static_cast<int64_t>(m_lastSeq)));
        m_lastHeard = now;
    }

    void handle(const mkcontract::coedit::ServerEvent& ev, data::TableCoeditSink* tables) {
        using namespace mkcontract::coedit;
        switch (ev.kind) {
        case ServerEvent::Kind::Welcome:
            m_me = ev.peer;
            m_peers = ev.peers;
            m_lastSeq = ev.seq;
            break;
        case ServerEvent::Kind::Resumed:
            m_peers = ev.peers;
            m_resuming = false;
            m_lost = false;
            m_notices.push_back("Connected again");
            for (const Pending& p : m_pending) m_link.send(opLine(p.cseq, p.op)); // the server ignores those it has
            break;
        case ServerEvent::Kind::Peers: m_peers = ev.peers; break;
        case ServerEvent::Kind::Reject: m_notices.push_back(ev.text); break;
        case ServerEvent::Kind::Table: { // a file of the session so far, after the welcome
            TableDoc doc;
            std::string why;
            if (doc.parse(ev.text, why)) {
                if (tables) tables->coeditBefore(ev.name);
                m_confirmed[ev.name] = std::move(doc);
                if (tables) tables->coeditEvent(ev.name, nullptr);
            }
            break;
        }
        case ServerEvent::Kind::Op: {
            m_lastSeq = ev.seq;
            if (ev.op.type != OpType::Table) break;
            const std::string& file = ev.op.key;
            const bool mine = ev.peer == m_me;
            if (mine)
                for (auto it = m_pending.begin(); it != m_pending.end(); ++it)
                    if (it->cseq == ev.cseq) {
                        m_pending.erase(it);
                        break;
                    }
            if (!mine && tables) tables->coeditBefore(file);
            bool applied = false;
            if (ev.ok) {
                if (ev.op.how == "o") {
                    TableDoc made;
                    std::string why;
                    if (m_confirmed.find(file) == m_confirmed.end() && made.parse(ev.op.value, why)) {
                        m_confirmed[file] = std::move(made);
                        applied = true;
                    }
                } else if (const auto it = m_confirmed.find(file); it != m_confirmed.end()) {
                    applied = it->second.apply(ev.op);
                }
            }
            if (mine && !ev.ok) m_notices.push_back("A table change of yours was not accepted: " + file);
            if (tables && (!mine || !ev.ok || !applied)) tables->coeditEvent(file, mine ? nullptr : &ev.op);
            break;
        }
        default: break;
        }
    }

    Mode m_mode = Mode::Off;
    uint16_t m_port = 0;
    bool m_lan = false;
    std::string m_token, m_address, m_clientId;
    uint32_t m_me = 0, m_peers = 1, m_cseq = 0;
    uint64_t m_lastSeq = 0;
    std::map<std::string, mkcontract::coedit::TableDoc> m_confirmed;
    std::vector<Pending> m_pending;
    std::deque<mkcontract::coedit::ServerEvent> m_events;
    std::deque<std::string> m_notices;
    std::unique_ptr<mkcontract::coedit::Server> m_server;
    mkcontract::coedit::net::Listener m_listener;
    std::map<uint32_t, mkcontract::coedit::net::Connection> m_remote;
    uint32_t m_nextPeer = 1;
    mkcontract::coedit::net::Connection m_link;
    Clock::time_point m_lastHeard, m_lastPing, m_nextTry, m_lostAt;
    bool m_resuming = false, m_lost = false;
};

} // namespace mealkit::editor
