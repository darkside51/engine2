#pragma once

#include "common/type_id.h"
#include "core/system.h"
#include "stl/array.h"

#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <type_traits>

namespace engine::ecs {

template <typename T>
inline constexpr bool kTriviallyRelocatable =
#if defined(__cpp_lib_trivially_relocatable)
    std::is_trivially_relocatable_v<T>;
#else
    std::is_trivially_copyable_v<T>;
#endif

constexpr uint16_t kMaxComponents = 0x100u; // 256u
using TypeId = uint32_t;

struct ComponentType;

template <typename T>
inline constexpr TypeId typeId() noexcept {
    constexpr TypeId v = static_cast<TypeId>(
            ctti::UniqueTypeId<ComponentType, TypeId>::template typeId<std::remove_cvref_t<T>>());
    static_assert(v < kMaxComponents && "too many component types");
    return v;
}

struct Entity {
    uint32_t index = 0xff'ff'ff'ffu;
    uint32_t generation = 0u;

    bool operator== (const Entity &) const = default;
};

constexpr auto kChunkMemoryAlign = std::max(kCachelineSize, static_cast<uint32_t>(alignof(std::max_align_t)));

template <typename... Ts> struct Without {};

}