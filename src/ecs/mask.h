#pragma once

#include "common/hash.h"
#include "stl/array.h"
#include "types.h"

#include <cassert>
#include <cstdint>

namespace engine::ecs {

struct Mask {
    static constexpr size_t kWords = (kMaxComponents + 63u) / 64u;
    using type = stl::array<uint64_t, kWords>;
    type bits{};

    template<typename... Args>
    constexpr static Mask from_types() noexcept {
        Mask m;
        (m.set<Args>(), ...);
        return m;
    }

    // bits[id >> 6u] - array index, (id & 63u) - bit index
    void set(TypeId id) noexcept { 
        assert(id < kMaxComponents);
        bits[id >> 6u] |=  (1ull << (id & 63u));
    }

    void reset(TypeId id) noexcept {
        assert(id < kMaxComponents);
        bits[id >> 6u] &= ~(1ull << (id & 63u)); 
    }

    bool check(TypeId id) const noexcept {
        assert(id < kMaxComponents);
        return (bits[id >> 6u] & (1ull << (id & 63u))) != 0u; 
    }

    template <typename T>
    auto set() noexcept { return set(typeId<T>()); }

    template <typename T>
    auto reset() noexcept { return reset(typeId<T>()); }

    template <typename T>
    auto check() const noexcept { return check(typeId<T>()); }

    // A contain all B bits
    bool contains(const Mask & other) const noexcept {
        for (uint16_t i = 0u; i < bits.size(); ++i) {
            if ((bits[i] & other.bits[i]) != other.bits[i]) {
                return false;
            }
        }
        return true;
    }

    bool intersects(const Mask & other) const noexcept {
        for (uint16_t i = 0u; i < bits.size(); ++i) {
            if ((bits[i] & other.bits[i]) != 0u) {
                return true;
            }
        }
        return false;
    }

    void append(const Mask & other) noexcept {
        for (uint16_t i = 0u; i < bits.size(); ++i) {
            bits[i] |= other.bits[i];
        }
    }

    void substract(const Mask & other) noexcept {
        for (uint16_t i = 0u; i < bits.size(); ++i) {
            bits[i] &= ~other.bits[i];
        }
    }

    template<typename... Args>
    void append() noexcept {
        (set<Args>(), ...);
    }

    template<typename... Args>
    void substract() noexcept {
        (reset<Args>(), ...);
    }

    bool empty() const noexcept { 
        for (uint64_t v : bits) {
            if (v != 0u) {
                return false;
            }
        }
        return true;
     }

    bool operator== (const Mask &) const noexcept = default;
};

////////////// some helpers

template <typename... Args>
inline typename std::enable_if<sizeof...(Args) == 0>::type fillMask(Mask &) noexcept { }

template <typename T, typename... Args>
inline void fillMask(Mask & mask) noexcept {
    mask.set<T>();
    fillMask<Args...>(mask);
}

template<typename... Args>
inline Mask createMask() noexcept { // const suto mask = createMask<T0, T1, T3, T4>();
    Mask mask;
    fillMask<Args...>(mask);
    return mask;
}

}

namespace engine::hash {

template<>
struct Hasher<ecs::Mask> {
    size_t operator()(const ecs::Mask & m) const noexcept {
        size_t r = 0u;
        for (uint64_t b : m.bits) { 
            hash_combine(r, b);
        }
		
        return r;
    }
};

using Mask_hash = Hasher<ecs::Mask>;

}