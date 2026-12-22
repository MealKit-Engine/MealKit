#pragma once

#include "mealkit/core/Types.h"

#include <bit>
#include <cstring>
#include <type_traits>

namespace mealkit {

constexpr u64 kFnvOffset = 14695981039346656037ull;
constexpr u64 kFnvPrime = 1099511628211ull;

constexpr u64 fnv1a(const char* text) {
    u64 h = kFnvOffset;
    for (; *text; ++text) {
        h ^= static_cast<u8>(*text);
        h *= kFnvPrime;
    }
    return h;
}

// Simulation state hash (for desync detection), also content hashes and cache keys. Fields are added one by one so struct padding
// doesn't get mixed in. Eight bytes per step: it runs over the whole state every tick. The size of an odd-sized tail is mixed in, so
// bytes(a) then bytes(b) isn't bytes(ab). Every step is reversible: two inputs that differ in one word never give the same value.
// Not for untrusted data. Changing it changes every state and content hash (saved replays are recorded again).
struct Hasher {
    static_assert(std::endian::native == std::endian::little, "state hashes are compared between platforms byte for byte");
    u64 value = kFnvOffset;

    void bytes(const void* data, size_t size) {
        const u8* p = static_cast<const u8*>(data);
        for (; size >= 8; size -= 8, p += 8) {
            u64 w;
            std::memcpy(&w, p, 8);
            word(w);
        }
        if (size == 0) return;
        u64 tail = static_cast<u64>(size) << 56; // at most 7 bytes below it
        u32 shift = 0;
        if (size & 4) {
            u32 w;
            std::memcpy(&w, p, 4);
            tail |= w;
            p += 4;
            shift = 32;
        }
        if (size & 2) {
            u16 w;
            std::memcpy(&w, p, 2);
            tail |= static_cast<u64>(w) << shift;
            p += 2;
            shift += 16;
        }
        if (size & 1) tail |= static_cast<u64>(*p) << shift;
        word(tail);
    }

    void word(u64 w) {
        value = (value ^ w) * 0x9E3779B97F4A7C15ull;
        value ^= value >> 32;
    }

    template <class T>
    void add(const T& v) {
        static_assert(std::is_trivially_copyable_v<T>);
        bytes(&v, sizeof(T));
    }
};

} // namespace mealkit
