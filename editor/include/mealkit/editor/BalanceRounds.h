#pragma once

#include "mealkit/core/Types.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <string_view>

// Round length and win rate of the balance runs ([Debug] > [Balance]), from the lines a headless run prints for each finished round
// (mealkit/game/Rounds.h): "ROUND <n> ticks <length> winner <side or ->".
namespace mealkit::editor {

struct BalanceRounds {
    u32 finished = 0;
    u32 unwon = 0;            // nobody won: a draw, or a co-op round that was lost
    std::map<u32, u32> wins;  // side (team or player slot) -> rounds won
    f64 total = 0.0;          // ticks
    u32 shortest = 0, longest = 0;

    f64 average() const { return finished ? total / finished : 0.0; }
    f64 rate(u32 count) const { return finished ? 100.0 * count / finished : 0.0; } // percent
    u32 won(u32 side) const {
        const auto it = wins.find(side);
        return it == wins.end() ? 0u : it->second;
    }
    // Adds the round if the line is one
    bool add(std::string_view line) {
        unsigned round = 0, ticks = 0;
        char winner[16] = {};
        char text[96] = {};
        std::copy_n(line.data(), std::min(line.size(), sizeof(text) - 1), text);
        if (std::sscanf(text, "ROUND %u ticks %u winner %15s", &round, &ticks, winner) != 3) return false;
        shortest = finished ? std::min(shortest, static_cast<u32>(ticks)) : static_cast<u32>(ticks);
        longest = std::max(longest, static_cast<u32>(ticks));
        total += ticks;
        ++finished;
        unsigned side = 0;
        if (std::sscanf(winner, "%u", &side) == 1) ++wins[side];
        else ++unwon;
        return true;
    }
};

} // namespace mealkit::editor
