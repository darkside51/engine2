#pragma once

#include "types.h"

#include <cstdint>
#include <new>
#include <type_traits>
#include <utility>

namespace engine::ecs {

struct MetaInfo {
    TypeId type = 0u;
    uint32_t size = 0u;
    uint32_t align = 1u;
    bool trivially_relocatable = false;
    bool trivially_destructible = false;
    bool trivially_copyable = false;
    bool track_changes = false;

    void (*move_construct)(void * dst, void * src) noexcept = nullptr;
    void (*move_replace)(void * dst, void * src) noexcept = nullptr;
    void (*destroy)(void * ptr) noexcept = nullptr;

    template <typename T>
    static constexpr MetaInfo of() noexcept {
        static_assert(alignof(T) <= alignof(std::max_align_t)); //!

        static_assert(std::is_nothrow_move_constructible_v<T>);
        static_assert(std::is_nothrow_destructible_v<T>);
        static_assert(!std::is_const_v<T> && !std::is_reference_v<T>);
        return {
            .type = static_cast<uint32_t>(typeId<T>()),
            .size = static_cast<uint32_t>(sizeof(T)), 
            .align = static_cast<uint32_t>(alignof(T)),
            .trivially_relocatable = kTriviallyRelocatable<T>,
            .trivially_destructible = std::is_trivially_destructible_v<T>,
            .trivially_copyable = std::is_trivially_copyable_v<T>,
            .move_construct = [](void * d, void * s) noexcept {
                ::new (d) T(std::move(*static_cast<T*>(s)));
            },
            .move_replace = [](void * d, void * s) noexcept {
                static_cast<T *>(d)->~T();
                ::new (d) T(std::move(*static_cast<T *>(s)));
            },
            .destroy = [](void * p) noexcept { static_cast<T *>(p)->~T(); },
        };
    }
};

// struct TypeMetaInfo {
//     uint16_t size;
//     uint16_t align;

//     template <typename T>
//     static constexpr TypeMetaInfo of() noexcept {
//         return {
//             .size = static_cast<uint32_t>(sizeof(T)), 
//             .align = static_cast<uint32_t>(alignof(T))
//         };
//     }
// };

class TypeRegistry {
public:
    using type_meta = MetaInfo;

    template<typename... Args>
    constexpr static void register_types(bool track_changes = false) noexcept {
        (_build_info<std::remove_cvref_t<Args>>(track_changes), ...);
    }

    template<typename... Args>
    static void track_changes() noexcept {
        ((_info[typeId<std::remove_cvref_t<Args>>()].track_changes = true), ...);
    }

    static const type_meta & info(TypeId id) noexcept {
        assert(id < kMaxComponents && "too many component types");
        return _info[id];
    }

    template<typename T>
    static const type_meta & info() noexcept {
        return info(typeId<T>());
    }

private:
    template<typename T>
    constexpr static void _build_info(bool track_changes) noexcept {
        constexpr auto id = typeId<T>();
        _info[id] = type_meta::of<T>();
        _info[id].track_changes = track_changes;
    }

    TypeRegistry() = delete;
    inline static stl::array<type_meta, kMaxComponents> _info = {};
};

}