#pragma once
// The same rules as assets/rules/main.luau in C++, written as a MealKit game would: plain arrays and system functions. For the speed
// comparison, and as proof: after every tick all values must be equal to the script's, bit for bit.
#include "RulesVm.h"
#include "mealkit/core/DetMath.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace native {
using luaurules::PlayerView;

enum Phase { Countdown, Playing, Won, Lost };
enum Status : uint8_t { Free, New, Alive, Dying };
struct Player { double hearts = 3, embers = 0, score = 0, safe = 0, help = 0, speed = 1; bool down = false; };
struct Ember { Status status = Free; uint16_t gen = 0; double x = 0, z = 0; };
struct Shade { Status status = Free; uint16_t gen = 0; double x = 0, z = 0, speed = 2.5, stun = 0; };

template <uint32_t Embers, uint32_t Shades>
struct Game {
    static constexpr double kArena = 17;
    int phase = Countdown;
    double timer = 3, fire = 50, emberTimer = 0, shadeTimer = 4, wave = 0;
    double shadesPerWave = 2, shadesCap = 10, drain = 1.2, drainWave = 0.1, feed = 4, harm = 1, light = 6.25; // the bench changes these in both
    Player players[8];
    Ember embers[Embers];
    Shade shades[Shades];
    uint64_t rng = 0, inc = 0;
    const PlayerView* view = nullptr;
    uint32_t count = 0;

    uint32_t next() {
        const uint64_t old = rng;
        rng = old * 6364136223846793005ull + inc;
        const uint32_t x = static_cast<uint32_t>(((old >> 18u) ^ old) >> 27u), r = static_cast<uint32_t>(old >> 59u);
        return (x >> r) | (x << ((32u - r) & 31u));
    }
    double random(double lo, double hi) { const double v = (next() >> 8) * (1.0 / 16777216.0); return lo + (hi - lo) * v; }
    template <class T, uint32_t N> T* spawn(T (&pool)[N]) {
        for (T& t : pool)
            if (t.status == Free) { const uint16_t g = t.gen; t = T{}; t.gen = g; t.status = New; return &t; }
        return nullptr;
    }
    template <class T, uint32_t N> void endTick(T (&pool)[N]) {
        for (T& t : pool)
            if (t.status == New) t.status = Alive;
            else if (t.status == Dying) { const uint16_t g = t.gen; t = T{}; t.gen = static_cast<uint16_t>(g + 1); }
    }
    void begin() {
        phase = Countdown; timer = 3; fire = 50; emberTimer = 0; shadeTimer = 4; wave = 0;
        for (uint32_t i = 0; i < count; ++i) {
            if (!view[i].connected) continue;
            Player& p = players[i];
            p.hearts = 3; p.embers = 0; p.safe = 0; p.down = false; p.help = 0;
        }
        for (Shade& s : shades) if (s.status == Alive) s.status = Dying;
        for (Ember& e : embers) if (e.status == Alive) e.status = Dying;
    }
    void start(uint64_t seed, const PlayerView* v, uint32_t n) {
        view = v; count = n;
        inc = (0xda3e39cb94b95bdbull << 1u) | 1u; next(); rng += seed; next();
        begin();
    }
    void tick(const PlayerView* v, uint32_t n, double dt) {
        view = v; count = n;
        if (phase != Playing) {
            timer -= dt;
            if (timer <= 0) { if (phase == Countdown) phase = Playing; else begin(); }
        } else play(dt);
        endTick(embers); endTick(shades);
    }
    void play(double dt) {
        fire -= (drain + drainWave * wave) * dt;
        emberTimer -= dt;
        if (emberTimer <= 0) {
            emberTimer = 1.5;
            const double x = random(-kArena, kArena), z = random(-kArena, kArena);
            if (Ember* e = spawn(embers)) { e->x = x; e->z = z; }
        }
        shadeTimer -= dt;
        if (shadeTimer <= 0) {
            shadeTimer = 6; wave += 1;
            for (int i = 1; i <= std::min(shadesPerWave + wave, shadesCap); ++i) {
                const double a = random(0, 2 * 3.14159265358979323846);
                const double x = double(mealkit::detCos(float(a))) * kArena, z = double(mealkit::detSin(float(a))) * kArena;
                const double speed = random(2, 3) + 0.1 * wave;
                if (Shade* s = spawn(shades)) { s->x = x; s->z = z; s->speed = speed; }
            }
        }
        for (Shade& s : shades) {
            if (s.status != Alive) continue;
            if (s.stun > 0) { s.stun -= dt; continue; }
            int prey = -1; double best = HUGE_VAL;
            for (uint32_t i = 0; i < count; ++i) {
                if (!view[i].connected || !view[i].alive || players[i].down) continue;
                const double dx = view[i].x - s.x, dz = view[i].z - s.z, d = dx * dx + dz * dz;
                if (d < best) { best = d; prey = int(i); }
            }
            const double distance = std::sqrt(best);
            if (prey >= 0) {
                Player& p = players[prey];
                if (distance < 1) {
                    if (p.safe <= 0) { p.hearts -= harm; p.safe = 1.5; if (p.hearts <= 0) { p.down = true; p.embers = 0; p.help = 0; } }
                    s.stun = 1;
                } else {
                    s.x += (view[prey].x - s.x) / distance * s.speed * dt;
                    s.z += (view[prey].z - s.z) / distance * s.speed * dt;
                }
            }
            if (s.x * s.x + s.z * s.z < light) s.status = Dying;
        }
        for (uint32_t i = 0; i < count; ++i) {
            if (!view[i].connected) continue;
            Player& p = players[i]; const PlayerView& me = view[i];
            if (p.safe > 0) p.safe -= dt;
            if (p.down) {
                bool helped = false;
                for (uint32_t j = 0; j < count; ++j) {
                    if (j == i || !view[j].connected || !view[j].alive || players[j].down) continue;
                    const double dx = view[j].x - me.x, dz = view[j].z - me.z;
                    if (dx * dx + dz * dz < 1.5 * 1.5) helped = true;
                }
                p.help = helped ? p.help + dt : 0;
                if (p.help >= 2) { p.down = false; p.hearts = 2; p.safe = 2; }
            } else if (me.alive) {
                for (Ember& e : embers) {
                    if (e.status != Alive || !(p.embers < 3)) continue;
                    const double dx = me.x - e.x, dz = me.z - e.z;
                    if (dx * dx + dz * dz < 1) { p.embers += 1; e.status = Dying; }
                }
                if (p.embers > 0 && me.x * me.x + me.z * me.z < 6.25) { fire += feed * p.embers; p.score += p.embers; p.embers = 0; }
            }
            p.speed = p.down ? 0 : 1 - 0.1 * p.embers;
        }
        int standing = 0;
        for (uint32_t i = 0; i < count; ++i) standing += view[i].connected && !players[i].down;
        if (fire >= 100) { phase = Won; timer = 5; }
        else if (fire <= 0 || standing == 0) { phase = Lost; timer = 5; }
    }
};
} // namespace native
