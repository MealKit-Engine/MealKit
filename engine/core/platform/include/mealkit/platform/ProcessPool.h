#pragma once

#include <cstdint>
#include <deque>
#include <memory>
#include <string>
#include <vector>

namespace mealkit {

// Runs queued commands in at most `workers` child processes at a time, one fresh process per job (the verification server,
// docs/IOCP_SERVER_DESIGN.md section 8). Single threaded: call update() regularly from one thread, results come out of take().
// A job that runs past its time limit is terminated (the process and its children) and reported with timedOut = true.
struct PoolJob {
    std::string commandLine;      // as ChildProcess::start
    std::string workingDirectory;
    double timeoutSeconds = 0;    // 0 = no limit
};

struct PoolResult {
    std::uint64_t id = 0;         // what submit() returned
    int exitCode = 0;             // posix: 128 + signal when killed by a signal (also after a timeout)
    bool timedOut = false;
    bool startFailed = false;     // the process could not be started (exitCode is -1)
    double seconds = 0;           // wall time from start to end
    std::string output;           // stdout + stderr, cut at ProcessPool::kMaxOutputBytes
};

class ProcessPool {
public:
    static constexpr std::size_t kMaxOutputBytes = 64 * 1024;

    explicit ProcessPool(unsigned workers);
    ~ProcessPool(); // terminates what is still running

    std::uint64_t submit(PoolJob job);
    // Starts queued jobs, collects output, enforces time limits. Never blocks.
    void update();
    // Next finished job, in the order they finished. false if none.
    bool take(PoolResult& out);

    std::size_t queued() const { return m_queue.size(); }
    std::size_t active() const { return m_active.size(); }
    bool idle() const { return m_queue.empty() && m_active.empty(); }

private:
    struct Slot;
    struct Queued {
        std::uint64_t id;
        PoolJob job;
    };
    unsigned m_workers;
    std::uint64_t m_nextId = 1;
    std::deque<Queued> m_queue;
    std::vector<std::unique_ptr<Slot>> m_active;
    std::deque<PoolResult> m_done;
};

} // namespace mealkit
