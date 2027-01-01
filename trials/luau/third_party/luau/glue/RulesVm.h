#pragma once

// Game rules written in Luau (trial). Plain C++ only: no Luau and no MealKit headers, so sim/ and the bench can both use it.
//
// The promise: nothing a script does survives the tick except what it writes into the declared state. That state is `cells`, a block of
// u64 the game keeps in its WorldState, so the engine's hash, snapshots, late join, replays and rewind work without knowing Luau.
// The script's own variables and tables are frozen after loading, and a script that tries to remember something by itself is refused.

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace luaurules {

struct Limits {
    uint32_t steps = 2000000;             // loop turns and calls in one tick; the same on every PC, so stopping there stays in sync
    size_t memoryBytes = 32 * 1024 * 1024; // going over ends the rules for good (not in sync-safe code paths, see RulesVm::dead)
    double watchdogSeconds = 2.0;         // the last resort against one slow call after another; ends the rules for good
};

struct PlayerView { // what the engine tells the rules about a player each tick
    bool connected = false;
    bool alive = false; // has a character in the world
    double x = 0, y = 0, z = 0;
    bool action = false;
};

struct Event {
    uint32_t kind = 0; // index into eventNames()
    int32_t player = -1;
    double x = 0, z = 0;
};

struct ThingView { // for drawing and tests
    uint32_t kind = 0, slot = 0, generation = 0;
    double x = 0, z = 0;
};

struct KindInfo {
    std::string name;
    uint32_t color = 0xFFFFFFFFu; // r | g << 8 | b << 16 | a << 24
    float size = 0.5f;
    uint32_t max = 0;
};

inline constexpr uint32_t kMaxPlayers = 8;

class RulesVm {
public:
    RulesVm() = default;
    ~RulesVm();
    RulesVm(const RulesVm&) = delete;
    RulesVm& operator=(const RulesVm&) = delete;

    // Compiles and freezes the rules. On failure the old rules stay, and error() says what is wrong, with the line.
    bool load(const std::string& source, const std::string& name, uint32_t cellCount, const Limits& limits = {});
    void swap(RulesVm& o) { std::swap(m, o.m), std::swap(m_error, o.m_error); }
    bool loaded() const { return m != nullptr; }
    bool dead() const;                       // ended by the memory limit or the watchdog
    const std::string& error() const { return m_error; }
    uint64_t sourceHash() const;

    // Match start: writes the declared defaults and the random seed into the cells, then runs rules.start
    void start(uint64_t* cells, uint64_t seed, const PlayerView* players, uint32_t playerCount);
    // A changed file while playing: state that still exists under the same name keeps its value
    void migrate(const RulesVm& from, const uint64_t* oldCells, uint64_t* cells) const;
    // One tick. Returns false when the rules stopped with an error (what they did until then stays, the same on every PC)
    bool tick(uint64_t* cells, const PlayerView* players, uint32_t playerCount, uint32_t tick, double dt);
    std::string hud(const uint64_t* cells, const PlayerView* players, uint32_t playerCount, uint32_t player); // view side, can't write

    const std::vector<Event>& events() const;
    const std::vector<std::string>& eventNames() const;
    const std::vector<KindInfo>& kinds() const;
    double playerSpeed(const uint64_t* cells, uint32_t player) const; // the built-in player field "speed" (1: normal)
    void things(const uint64_t* cells, std::vector<ThingView>& out) const;
    double number(const uint64_t* cells, const char* path) const; // "state.timer", "player.0.hearts": tests
    uint32_t cellsUsed() const;
    uint32_t stepsLastTick() const;
    size_t memoryUsed() const;

    struct Impl;

private:
    Impl* m = nullptr;
    std::string m_error;
};

} // namespace luaurules
