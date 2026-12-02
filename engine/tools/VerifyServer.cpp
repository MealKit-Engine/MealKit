// mealkit_verify_server: the verification server (docs/IOCP_SERVER_DESIGN.md section 8, steps 3 and 4).
// Verifies recordings (.rec) by running `<game>_headless --verify-job <rec>` once per file in a fresh child process, N at a time,
// with a time limit per job.
//
// Batch (step 3): prints one RESULT line per file and a SUMMARY line.
//   mealkit_verify_server --worker <game>_headless [--workers N] [--timeout S] [--retries R] [--max-ticks T] [--cwd DIR] <rec or folder>...
// Listen (step 4): accepts uploads over TCP and answers each with its result, until killed (or --exit-after N answers).
//   mealkit_verify_server --worker <game>_headless --listen <port> [--public] [--spool DIR] [--max-queue N] [--max-connections N]
//                         [--idle-timeout S] [--exit-after N] plus the batch options above
// Submit (test client): sends files to a listening server and prints the replies.
//   mealkit_verify_server --submit <host:port> [--timeout S] <rec>...
//
// Wire protocol, one request per connection, all integers little endian:
//   client -> server: u32 size, then size bytes of .rec     (size 0 or above 64 MB: rejected, no body is read)
//   server -> client: u32 size, then size bytes of text, then the server closes
// The reply is "status=<s> reason=<r> ticks=<n> hash=<h> first_mismatch=<t> seconds=<x>" (the worker's VERIFY fields). status is
// ok | mismatch | rejected | timeout | crash | error | busy (queue full, send again later). The listener binds 127.0.0.1 unless
// --public is given: there is no authentication or encryption yet (design doc section 7, item 4).
//
// RESULT status in batch mode: ok | mismatch | rejected (worker VERIFY line), timeout (killed after --timeout), crash (killed by a
// signal or an exception code, never retried), error (no VERIFY line, e.g. project load failed; retried up to --retries times).
// Exit code 0 if every file was ok/mismatch/rejected, 1 if any timeout/crash/error, 2 on bad usage.
#include "mealkit/platform/Paths.h"
#include "mealkit/platform/ProcessPool.h"
#include "mealkit/platform/Socket.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <vector>

using namespace mealkit;

namespace {

using Clock = std::chrono::steady_clock;

constexpr std::uint32_t kMaxUploadBytes = 64u * 1024 * 1024; // same as the worker's limit (game/Headless.h kVerifyMaxFileBytes)

struct Options {
    std::string worker;
    std::string cwd;
    unsigned workers = 0; // 0 = hardware concurrency
    double timeoutSeconds = 120;
    unsigned retries = 1;
    unsigned long maxTicks = 0; // 0 = the worker's default
    std::vector<std::string> inputs;
    // listen
    int listenPort = -1;
    bool listenPublic = false;
    std::string spool = "verify_spool";
    unsigned maxQueue = 256;
    unsigned maxConnections = 256;
    double idleTimeoutSeconds = 30;
    long exitAfter = 0; // listen: stop after this many replies (tests), 0 = never
    // submit
    std::string submitTo;
};

struct Verdict {
    std::string status = "error";
    std::string reason = "-";
    std::map<std::string, std::string> fields; // the worker's VERIFY fields
    bool retry = false;                        // worker error: run again
    std::string field(const char* key) const {
        auto it = fields.find(key);
        return it == fields.end() ? std::string("-") : it->second;
    }
};

// "key=value key=value ..." of the VERIFY line; empty if the output has none
std::map<std::string, std::string> parseVerifyLine(const std::string& output) {
    std::map<std::string, std::string> fields;
    size_t pos = 0;
    while (pos < output.size()) {
        size_t end = output.find('\n', pos);
        if (end == std::string::npos) end = output.size();
        if (output.compare(pos, 7, "VERIFY ") == 0) {
            fields.clear(); // the last line wins
            size_t i = pos + 7;
            while (i < end) {
                size_t sp = output.find(' ', i);
                if (sp == std::string::npos || sp > end) sp = end;
                const std::string token = output.substr(i, sp - i);
                if (const size_t eq = token.find('='); eq != std::string::npos) fields[token.substr(0, eq)] = token.substr(eq + 1);
                i = sp + 1;
            }
        }
        pos = end + 1;
    }
    return fields;
}

// What a finished worker run means (attempts = runs so far including this one)
Verdict judge(const PoolResult& r, unsigned attempts, unsigned retries) {
    Verdict v;
    v.fields = parseVerifyLine(r.output);
    if (r.timedOut) {
        v.status = "timeout";
    } else if (!v.fields.empty() && !r.startFailed) {
        v.status = v.field("status");
        v.reason = v.field("reason");
    } else if (!r.startFailed && (r.exitCode >= 128 || r.exitCode < 0)) {
        v.status = "crash"; // signal (posix 128 + n) or exception code (Windows)
    } else {
        v.status = "error";
        v.retry = attempts <= retries; // worker error (exit 1, no VERIFY line)
    }
    return v;
}

bool quotable(const std::string& s) { return s.find('"') == std::string::npos && s.find('\n') == std::string::npos; }

PoolJob jobFor(const Options& o, const std::string& file) {
    PoolJob p;
    p.commandLine = "\"" + o.worker + "\" --threads 1 --verify-job \"" + file + "\"";
    if (o.maxTicks) p.commandLine += " --verify-max-ticks " + std::to_string(o.maxTicks);
    p.workingDirectory = o.cwd;
    p.timeoutSeconds = o.timeoutSeconds;
    return p;
}

bool isBadUsage(const Options& o) {
    if (!o.submitTo.empty()) return o.inputs.empty();
    if (o.worker.empty() || !quotable(o.worker)) return true;
    return o.listenPort < 0 && o.inputs.empty();
}

bool parseArgs(int argc, char** argv, Options& o) {
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&](std::string& v) { return i + 1 < argc && (v = argv[++i], true); };
        auto number = [](const std::string& v) { return std::strtoul(v.c_str(), nullptr, 10); };
        std::string v;
        if (a == "--worker" && next(v)) o.worker = v;
        else if (a == "--cwd" && next(v)) o.cwd = v;
        else if (a == "--workers" && next(v)) o.workers = static_cast<unsigned>(number(v));
        else if (a == "--timeout" && next(v)) o.timeoutSeconds = std::atof(v.c_str());
        else if (a == "--retries" && next(v)) o.retries = static_cast<unsigned>(number(v));
        else if (a == "--max-ticks" && next(v)) o.maxTicks = number(v);
        else if (a == "--listen" && next(v)) o.listenPort = static_cast<int>(number(v));
        else if (a == "--public") o.listenPublic = true;
        else if (a == "--spool" && next(v)) o.spool = v;
        else if (a == "--max-queue" && next(v)) o.maxQueue = static_cast<unsigned>(number(v));
        else if (a == "--max-connections" && next(v)) o.maxConnections = static_cast<unsigned>(number(v));
        else if (a == "--idle-timeout" && next(v)) o.idleTimeoutSeconds = std::atof(v.c_str());
        else if (a == "--exit-after" && next(v)) o.exitAfter = static_cast<long>(number(v));
        else if (a == "--submit" && next(v)) o.submitTo = v;
        else if (!a.empty() && a[0] != '-') o.inputs.push_back(a);
        else return false;
    }
    return !isBadUsage(o);
}

void sleepBriefly() { std::this_thread::sleep_for(std::chrono::milliseconds(2)); }

// ---------------------------------------------------------------------------------------------------------------------
// Batch mode

int runBatch(const Options& o, unsigned workers) {
    std::vector<std::string> files;
    for (const std::string& in : o.inputs) {
        if (directoryExists(in)) {
            for (const std::string& name : listFiles(in, ".rec")) files.push_back(in + "/" + name);
        } else {
            files.push_back(in);
        }
    }
    std::sort(files.begin(), files.end());
    if (files.empty()) {
        std::printf("No recordings found\n");
        return 2;
    }

    struct Job {
        std::string file;
        unsigned attempts = 0;
    };
    ProcessPool pool(workers);
    std::map<std::uint64_t, Job> jobs;
    auto submit = [&](Job job) {
        ++job.attempts;
        jobs[pool.submit(jobFor(o, job.file))] = std::move(job);
    };
    for (const std::string& f : files) {
        if (!quotable(f)) {
            std::printf("RESULT file=%s status=error reason=bad_path\n", f.c_str());
            continue;
        }
        submit({f, 0});
    }

    const auto begin = Clock::now();
    std::map<std::string, unsigned> counts;
    unsigned finished = 0;
    while (!pool.idle()) {
        pool.update();
        PoolResult r;
        while (pool.take(r)) {
            Job job = std::move(jobs[r.id]);
            jobs.erase(r.id);
            const Verdict v = judge(r, job.attempts, o.retries);
            if (v.retry) {
                submit(std::move(job));
                continue;
            }
            std::printf("RESULT file=%s status=%s reason=%s ticks=%s hash=%s first_mismatch=%s exit=%d seconds=%.2f attempts=%u\n",
                        job.file.c_str(), v.status.c_str(), v.reason.c_str(), v.field("ticks").c_str(), v.field("hash").c_str(),
                        v.field("first_mismatch").c_str(), r.exitCode, r.seconds, job.attempts);
            ++counts[v.status];
            ++finished;
        }
        if (!pool.idle()) sleepBriefly();
    }
    const double seconds = std::chrono::duration<double>(Clock::now() - begin).count();
    const unsigned bad = counts["timeout"] + counts["crash"] + counts["error"];
    std::printf("SUMMARY jobs=%u ok=%u mismatch=%u rejected=%u timeout=%u crash=%u error=%u seconds=%.2f per_second=%.2f workers=%u\n",
                finished, counts["ok"], counts["mismatch"], counts["rejected"], counts["timeout"], counts["crash"],
                counts["error"], seconds, seconds > 0 ? finished / seconds : 0.0, workers);
    return bad ? 1 : 0;
}

// ---------------------------------------------------------------------------------------------------------------------
// Listen mode

void putU32(std::string& out, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<char>((v >> (8 * i)) & 0xFF));
}

std::uint32_t getU32(const unsigned char* p) {
    return static_cast<std::uint32_t>(p[0]) | static_cast<std::uint32_t>(p[1]) << 8 | static_cast<std::uint32_t>(p[2]) << 16 |
           static_cast<std::uint32_t>(p[3]) << 24;
}

std::string frame(const std::string& text) {
    std::string out;
    putU32(out, static_cast<std::uint32_t>(text.size()));
    out += text;
    return out;
}

// One upload connection: reading the request, waiting for the worker, writing the reply
struct Connection {
    enum class State { Reading, Waiting, Replying } state = State::Reading;
    net::TcpStream stream;
    std::string in;            // header (4 bytes) then body
    std::uint32_t expected = 0; // body size once the header is in
    bool haveHeader = false;
    std::string out;           // framed reply
    size_t outSent = 0;
    Clock::time_point lastActivity = Clock::now();
    std::uint64_t jobId = 0;   // while Waiting
    unsigned attempts = 0;
    std::string spoolFile;
};

std::string replyText(const std::string& status, const std::string& reason) {
    return "status=" + status + " reason=" + reason + " ticks=- hash=- first_mismatch=- seconds=0";
}

int runListen(const Options& o, unsigned workers) {
    if (!net::startup()) {
        std::printf("Network startup failed\n");
        return 1;
    }
    net::TcpListener listener;
    if (!listener.open(static_cast<u16>(o.listenPort), !o.listenPublic, 1024)) {
        std::printf("Cannot listen on port %d\n", o.listenPort);
        return 1;
    }
    std::error_code ec;
    const std::filesystem::path spool = std::filesystem::absolute(o.spool, ec);
    std::filesystem::create_directories(spool, ec);
    if (ec) {
        std::printf("Cannot create the spool folder %s\n", spool.string().c_str());
        return 1;
    }
    std::printf("LISTENING port=%u spool=%s workers=%u bind=%s\n", listener.localPort(), spool.string().c_str(), workers,
                o.listenPublic ? "all" : "127.0.0.1");
    std::fflush(stdout);

    ProcessPool pool(workers);
    std::vector<std::unique_ptr<Connection>> connections;
    std::uint64_t nextUpload = 1;
    long replies = 0;
    auto reply = [&](Connection& c, const std::string& text) {
        c.out = frame(text);
        c.state = Connection::State::Replying;
        c.lastActivity = Clock::now();
    };

    for (;;) {
        pool.update();

        // New connections (beyond the limit they are accepted and dropped at once, so the backlog doesn't fill)
        for (net::TcpStream s; listener.accept(s);) {
            if (connections.size() >= o.maxConnections) continue; // s closes
            auto c = std::make_unique<Connection>();
            c->stream = std::move(s);
            connections.push_back(std::move(c));
        }

        // Finished jobs
        PoolResult r;
        while (pool.take(r)) {
            auto it = std::find_if(connections.begin(), connections.end(), [&](auto& c) { return c->state == Connection::State::Waiting && c->jobId == r.id; });
            if (it == connections.end()) continue; // the client left; its spool file goes with the connection
            Connection& c = **it;
            const Verdict v = judge(r, c.attempts, o.retries);
            if (v.retry) {
                ++c.attempts;
                c.jobId = pool.submit(jobFor(o, c.spoolFile));
                continue;
            }
            char tail[160];
            std::snprintf(tail, sizeof tail, " ticks=%s hash=%s first_mismatch=%s seconds=%.2f", v.field("ticks").c_str(),
                          v.field("hash").c_str(), v.field("first_mismatch").c_str(), r.seconds);
            reply(c, "status=" + v.status + " reason=" + v.reason + tail);
        }
        // A job whose client left is not in `connections` any more, so nothing is left to clean up here

        // Reading, replying, timeouts
        const auto now = Clock::now();
        for (size_t i = 0; i < connections.size();) {
            Connection& c = *connections[i];
            bool drop = false;
            if (c.state == Connection::State::Reading) {
                char buffer[64 * 1024];
                for (;;) {
                    const std::uint32_t want = c.haveHeader ? c.expected : 4;
                    const size_t have = c.in.size() - (c.haveHeader ? 4 : 0);
                    if (have >= want && want > 0) break;
                    const i32 n = c.stream.receive(buffer, static_cast<u32>(std::min<size_t>(sizeof buffer, want - have)));
                    if (n < 0) { drop = true; break; }
                    if (n == 0) break;
                    c.in.append(buffer, static_cast<size_t>(n));
                    c.lastActivity = now;
                    if (!c.haveHeader && c.in.size() >= 4) {
                        c.expected = getU32(reinterpret_cast<const unsigned char*>(c.in.data()));
                        c.haveHeader = true;
                        if (c.expected == 0 || c.expected > kMaxUploadBytes) {
                            reply(c, replyText("rejected", c.expected == 0 ? "empty" : "too_large"));
                            break;
                        }
                    }
                }
                if (!drop && c.state == Connection::State::Reading && c.haveHeader && c.in.size() >= 4u + c.expected) {
                    if (pool.queued() >= o.maxQueue) {
                        reply(c, replyText("busy", "queue_full"));
                    } else {
                        c.spoolFile = (spool / (std::to_string(nextUpload++) + ".rec")).string();
                        std::FILE* f = std::fopen(c.spoolFile.c_str(), "wb");
                        const bool written = f && std::fwrite(c.in.data() + 4, 1, c.expected, f) == c.expected;
                        if (f) std::fclose(f);
                        c.in = std::string(); // free the upload
                        if (!written) {
                            reply(c, replyText("error", "spool_write"));
                        } else {
                            c.attempts = 1;
                            c.jobId = pool.submit(jobFor(o, c.spoolFile));
                            c.state = Connection::State::Waiting;
                        }
                    }
                }
            }
            if (c.state == Connection::State::Replying) {
                while (c.outSent < c.out.size()) {
                    const i32 n = c.stream.send(c.out.data() + c.outSent, static_cast<u32>(c.out.size() - c.outSent));
                    if (n < 0) { drop = true; break; }
                    if (n == 0) break;
                    c.outSent += static_cast<size_t>(n);
                    c.lastActivity = now;
                }
                if (!drop && c.outSent >= c.out.size()) {
                    drop = true;
                    ++replies;
                }
            }
            // Idle: stalled uploads and clients that don't read their reply. A waiting job is the worker's time, not the client's
            if (!drop && c.state != Connection::State::Waiting &&
                std::chrono::duration<double>(now - c.lastActivity).count() > o.idleTimeoutSeconds)
                drop = true;
            if (drop) {
                if (!c.spoolFile.empty()) std::filesystem::remove(c.spoolFile, ec);
                connections.erase(connections.begin() + static_cast<std::ptrdiff_t>(i));
            } else {
                ++i;
            }
        }
        if (o.exitAfter > 0 && replies >= o.exitAfter && connections.empty()) break;
        sleepBriefly();
    }
    for (auto& c : connections) if (!c->spoolFile.empty()) std::filesystem::remove(c->spoolFile, ec);
    net::cleanup();
    return 0;
}

// ---------------------------------------------------------------------------------------------------------------------
// Submit (client)

bool readFile(const std::string& path, std::string& data) {
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    char buffer[64 * 1024];
    for (size_t n; (n = std::fread(buffer, 1, sizeof buffer, f)) > 0;) data.append(buffer, n);
    std::fclose(f);
    return true;
}

int runSubmit(const Options& o) {
    if (!net::startup()) return 1;
    net::Address address;
    if (!net::resolveAddress(o.submitTo.c_str(), 0, address) || address.port == 0) {
        std::printf("Bad address %s (host:port)\n", o.submitTo.c_str());
        return 2;
    }
    int failed = 0;
    for (const std::string& file : o.inputs) {
        std::string data;
        if (!readFile(file, data)) {
            std::printf("REPLY file=%s status=error reason=cannot_read\n", file.c_str());
            ++failed;
            continue;
        }
        std::string request;
        putU32(request, static_cast<std::uint32_t>(data.size()));
        request += data;
        net::TcpStream stream;
        const auto begin = Clock::now();
        auto timedOut = [&] { return std::chrono::duration<double>(Clock::now() - begin).count() > o.timeoutSeconds; };
        bool ok = stream.connect(address);
        while (ok && stream.connectState() == 0 && !timedOut()) sleepBriefly();
        ok = ok && stream.connectState() == 1;
        size_t sent = 0;
        while (ok && sent < request.size() && !timedOut()) {
            const i32 n = stream.send(request.data() + sent, static_cast<u32>(std::min<size_t>(request.size() - sent, 1u << 20)));
            if (n < 0) ok = false;
            else if (n == 0) sleepBriefly();
            else sent += static_cast<size_t>(n);
        }
        std::string reply;
        while (ok && !timedOut()) {
            char buffer[4096];
            const i32 n = stream.receive(buffer, sizeof buffer);
            if (n > 0) reply.append(buffer, static_cast<size_t>(n));
            else if (n == 0) sleepBriefly();
            else break; // the server closes after its reply
            if (reply.size() >= 4 && reply.size() >= 4u + getU32(reinterpret_cast<const unsigned char*>(reply.data()))) break;
        }
        if (reply.size() >= 4 && reply.size() >= 4u + getU32(reinterpret_cast<const unsigned char*>(reply.data()))) {
            const std::string text = reply.substr(4, getU32(reinterpret_cast<const unsigned char*>(reply.data())));
            std::printf("REPLY file=%s %s\n", file.c_str(), text.c_str());
            if (text.rfind("status=ok", 0) != 0 && text.rfind("status=mismatch", 0) != 0 && text.rfind("status=rejected", 0) != 0) ++failed;
        } else {
            std::printf("REPLY file=%s status=error reason=%s\n", file.c_str(), timedOut() ? "timeout" : "no_reply");
            ++failed;
        }
    }
    net::cleanup();
    return failed ? 1 : 0;
}

} // namespace

int main(int argc, char** argv) {
    Options o;
    if (!parseArgs(argc, argv, o)) {
        std::printf("usage: mealkit_verify_server --worker <game>_headless [--workers N] [--timeout S] [--retries R]\n"
                    "                             [--max-ticks T] [--cwd DIR] <file.rec | folder>...\n"
                    "       mealkit_verify_server --worker <game>_headless --listen <port> [--public] [--spool DIR]\n"
                    "                             [--max-queue N] [--max-connections N] [--idle-timeout S] [--exit-after N] [...]\n"
                    "       mealkit_verify_server --submit <host:port> [--timeout S] <file.rec>...\n");
        return 2;
    }
    if (!o.submitTo.empty()) return runSubmit(o);
    const unsigned workers = o.workers ? o.workers : std::max(1u, std::thread::hardware_concurrency()); // workers run --threads 1 (section 8, step 1)
    return o.listenPort >= 0 ? runListen(o, workers) : runBatch(o, workers);
}
