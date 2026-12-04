#pragma once

#include "common/type_id.h"
#include "stl/array.h"

#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <type_traits>

namespace engine::ecs {

namespace xtti = rtti;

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
    static const TypeId id = []() noexcept {
        const TypeId v = static_cast<TypeId>(
            xtti::UniqueTypeId<ComponentType, TypeId>::template typeId<std::remove_cvref_t<T>>());
        if (v >= kMaxComponents) {
            assert(false && "too many component types");
            std::abort();
        }
        return v;
    }();
    return id;
}

struct TypeMetaInfo {
    uint16_t size;
    uint16_t align;
};

class TypeRegistry {
    template<typename T>
    constexpr static void buildInfo() noexcept {
        const auto id = typeId<T>();
        _info[id] = {sizeof(T), alignof(T)};
    }

public:
    template<typename... Args>
    constexpr static void register_types() noexcept {
        (buildInfo<Args>(), ...);
    }

    static const TypeMetaInfo & info(TypeId id) noexcept {
        assert(id < kMaxComponents && "too many component types");
        return _info[id];
    }

    template<typename T>
    static const TypeMetaInfo & info() noexcept {
        return info(typeId<T>());
    }

private:
    inline static stl::array<TypeMetaInfo, kMaxComponents> _info = {};
};

struct Entity {
    uint32_t index = 0xff'ff'ff'ffu;
    uint32_t generation = 0u;

    bool operator== (const Entity &) const = default;
};

}