#include "mealkit/platform/ProcessPool.h"

#include "mealkit/platform/Process.h"

#include <algorithm>
#include <chrono>

namespace mealkit {
namespace {

using Clock = std::chrono::steady_clock;

double secondsSince(Clock::time_point t) { return std::chrono::duration<double>(Clock::now() - t).count(); }

} // namespace

struct ProcessPool::Slot {
    std::uint64_t id = 0;
    double timeoutSeconds = 0;
    Clock::time_point started;
    bool timedOut = false;
    ChildProcess process;
    std::string output;
};

ProcessPool::ProcessPool(unsigned workers) : m_workers(std::max(1u, workers)) {}

ProcessPool::~ProcessPool() {
    for (auto& slot : m_active) slot->process.terminate();
}

std::uint64_t ProcessPool::submit(PoolJob job) {
    const std::uint64_t id = m_nextId++;
    m_queue.push_back({id, std::move(job)});
    return id;
}

void ProcessPool::update() {
    // Collect output and finish ended jobs
    for (std::size_t i = 0; i < m_active.size();) {
        Slot& slot = *m_active[i];
        std::string chunk;
        const bool alive = slot.process.poll(chunk);
        if (slot.output.size() < kMaxOutputBytes) slot.output.append(chunk, 0, kMaxOutputBytes - slot.output.size());
        if (alive) {
            if (!slot.timedOut && slot.timeoutSeconds > 0 && secondsSince(slot.started) > slot.timeoutSeconds) {
                slot.timedOut = true;
                slot.process.terminate(); // poll() keeps running until the process is gone and reports the exit code
            }
            ++i;
            continue;
        }
        PoolResult r;
        r.id = slot.id;
        r.exitCode = slot.process.exitCode();
        r.timedOut = slot.timedOut;
        r.seconds = secondsSince(slot.started);
        r.output = std::move(slot.output);
        m_done.push_back(std::move(r));
        m_active.erase(m_active.begin() + static_cast<std::ptrdiff_t>(i));
    }
    // Fill free workers
    while (m_active.size() < m_workers && !m_queue.empty()) {
        Queued q = std::move(m_queue.front());
        m_queue.pop_front();
        auto slot = std::make_unique<Slot>();
        slot->id = q.id;
        slot->timeoutSeconds = q.job.timeoutSeconds;
        slot->started = Clock::now();
        if (!slot->process.start(q.job.commandLine, q.job.workingDirectory)) {
            PoolResult r;
            r.id = q.id;
            r.exitCode = -1;
            r.startFailed = true;
            m_done.push_back(std::move(r));
            continue;
        }
        m_active.push_back(std::move(slot));
    }
}

bool ProcessPool::take(PoolResult& out) {
    if (m_done.empty()) return false;
    out = std::move(m_done.front());
    m_done.pop_front();
    return true;
}

} // namespace mealkit
