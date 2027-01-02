#pragma once

#include "mealkit/core/Types.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Round length and win rate of the balance runs ([Debug] > [Balance]), from the lines a headless run prints for each finished round
// (mealkit/game/Rounds.h): "ROUND <n> ticks <length> winner <side or ->[ slots <bits of the winning players>]". With --bots also
// "EVENT <kind> <times> ..." (what happened) and "PICK <player> <field> <value>" (what each player started with).
namespace mealkit::editor {

struct BalanceRounds {
    u32 finished = 0;
    u32 unwon = 0;            // nobody won: a draw, or a co-op round that was lost
    std::map<u32, u32> wins;  // side (team or player slot) -> rounds won
    f64 total = 0.0;          // ticks
    u32 shortest = 0, longest = 0;
    struct Choice {
        u32 picked = 0, rounds = 0, won = 0; // players who had it; rounds they played with it, and won
    };
    struct Event {
        u64 times = 0;
        u32 matches = 0; // in how many matches at all
    };
    std::map<std::string, Choice> choices; // "body 2"
    std::map<std::string, Event> events;
    u32 matches = 0;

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
    // Adds what one match printed
    void addMatch(const std::vector<std::string>& lines) {
        std::vector<std::pair<u32, std::string>> picks; // player, choice
        std::vector<u32> winners;                       // of each round, one bit a player
        for (const std::string& line : lines) {
            unsigned player = 0, slots = 0, side = 0;
            unsigned long long times = 0;
            char name[64] = {}, value[64] = {};
            if (add(line)) {
                const size_t named = line.find(" slots "), at = line.find(" winner ");
                if (named != std::string::npos && std::sscanf(line.c_str() + named, " slots %u", &slots) == 1) winners.push_back(slots);
                else if (at != std::string::npos && std::sscanf(line.c_str() + at, " winner %u", &side) == 1 && side < 32) winners.push_back(1u << side);
                else winners.push_back(0);
            } else if (std::sscanf(line.c_str(), "EVENT %63s %llu", name, &times) == 2) {
                Event& e = events[name];
                e.times += times;
                e.matches += times > 0;
            } else if (std::sscanf(line.c_str(), "PICK %u %63s %63s", &player, name, value) == 3) {
                picks.emplace_back(player, std::string(name) + " " + value);
            }
        }
        for (const auto& [player, choice] : picks) {
            Choice& c = choices[choice];
            ++c.picked;
            for (const u32 won : winners) {
                ++c.rounds;
                if (player < 32 && (won >> player & 1u)) ++c.won;
            }
        }
        ++matches;
    }
};

} // namespace mealkit::editor
