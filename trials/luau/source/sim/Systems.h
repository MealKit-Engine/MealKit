#pragma once

#include "sim/World.h"

#include "mealkit/sim/Commands.h"

// sim/ system functions. World::step() calls them directly in a fixed order (World.cpp).
// When systems need to notify each other, they call functions directly. New systems go in their own file and are declared here.
namespace luautrial {

// Players.cpp
void respawnPawns(World& world);      // a new character for connected players whose respawn wait has ended
void movePawns(World& world);         // input → movement mode (velocity, jump)
void removeFallenPawns(World& world); // below tuning.fallHeight: removed, respawn wait
void sensePawns(World& world);        // physics results → position, velocity
void stepRules(World& world);         // the Luau rules (Rules.cpp)
void startRules(World& world, u64 seed);
u32 rulePlayers(const World& world, luaurules::PlayerView* out); // what the rules see of the players; also for the HUD
void setPresence(World& world, const mealkit::sim::Presence& presence); // connect/disconnect mid-match (engine command)

// Commands.cpp
void applyCommands(World& world, const mealkit::session::TickInputs& inputs); // confirmed commands (at the start of step)

} // namespace luautrial
