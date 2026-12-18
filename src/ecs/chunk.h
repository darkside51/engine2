#pragma once

#include "mask.h"
#include "meta.h"
#include "common/align.h"
#include "core/lifetime.h"
#include "stl/array.h"
#include "stl/span.h"
#include "stl/vector.h"

#include <cassert>
#include <cstddef>
#include <cstdlib>
#include <limits>
#include <memory>

namespace engine::ecs::memory {

constexpr size_t kChunkSizeInBytes = 16u * 1024u; // 16kb

class Chunk {
    static constexpr uint32_t kUnknownOffset = 0xff'ff'ff'ffu; // uint32_t max

public:
    struct TypeInfo;

private:
    struct Header {
        uint32_t lastIndex = std::numeric_limits<uint32_t>::max();
        const TypeInfo & info;

        Header(const TypeInfo & info) : info(info) {}
    };

public:
    struct TypeInfo {
        stl::array<uint32_t, kMaxComponents> offsets{};
        stl::array<uint32_t, kMaxComponents> versionOffsets{};
        uint32_t capacity = 0u;

        TypeInfo(const Mask & m) {
            if (m.empty()) {
                return;
            }
            
            constexpr auto kVersionStride = align_value(sizeof(uint32_t), alignof(uint32_t));

            size_t totalStride = 0u;
            for (uint16_t i = 0u; i < kMaxComponents; ++i) {
                if (m.check(i)) {
                    const auto & meta = TypeRegistry::info(i);
                    totalStride += align_value(meta.size, meta.align);
                    if (meta.track_changes) {
                        totalStride += kVersionStride;
                    }
                }
            }

            assert(totalStride > 0u);

            constexpr auto kHeaderStride = stride<Header>();
            capacity = (kChunkSizeInBytes - kHeaderStride) / totalStride;
            while (true) {
                size_t offset = kHeaderStride;
                for (uint16_t i = 0u; i < kMaxComponents; ++i) {
                    if (m.check(i)) {
                        const auto & meta = TypeRegistry::info(i);
                        const auto align = std::max(meta.align, kChunkMemoryAlign);
                        offset = align_value(offset, align);
                        offsets[i] = static_cast<uint32_t>(offset);
                        offset += align_value(meta.size, meta.align) * capacity;

                        if (meta.track_changes) { // versions
                            offset = align_value(offset, alignof(uint32_t));
                            versionOffsets[i] = static_cast<uint32_t>(offset);
                            offset += sizeof(uint32_t) * capacity;
                        } else {
                            versionOffsets[i] = kUnknownOffset;
                        }
                    } else {
                        offsets[i] = kUnknownOffset;
                        versionOffsets[i] = kUnknownOffset;
                    }
                }

                if (offset <= kChunkSizeInBytes) {
                    break;
                }
                --capacity;
            }
        }
    };

public:
    Chunk() = default;
    Chunk(void * memory, const TypeInfo & info) :
        _memory{memory} // static_assert(alignof(T) <= alignof(std::max_align_t))
    {        
        new(_memory) Header{info};
    }

    Chunk(Chunk && other) noexcept : _memory(other._memory) {
        other._memory = nullptr;
    }

    Chunk & operator=(Chunk && other) noexcept {
        if (this != &other) {
            release();

            _memory = other._memory;
            other._memory = nullptr;
        }
        return *this;
    }

    ~Chunk() {
        release();
    }

    const Header & header() const noexcept {
        return *std::launder(reinterpret_cast<Header*>(_memory));
    }

    Header & header() noexcept {
        return *std::launder(reinterpret_cast<Header*>(_memory));
    }

    uint32_t capacity() const noexcept {
        return header().info.capacity;
    }

    uint32_t count() const noexcept { // live objects count
        return header().lastIndex + 1u;
    }

    uint32_t offset_of(TypeId id) const noexcept {
        return header().info.offsets[id];
    }

    template<typename T>
    uint32_t offset_of() const noexcept {
        return offset_of(typeId<std::remove_cvref_t<T>>());
    }

    template<typename T>
    stl::span<T> memory_array_of() noexcept {
        using T1 = std::remove_cvref_t<T>;
        auto * mem = reinterpret_cast<std::byte*>(_memory) + offset_of<T1>();
        T * m = start_lifetime_as_array_impl<T1>(mem, capacity());
        return { m, m + capacity() };
    }

    template<typename T>
    stl::span<const T> memory_array_of() const noexcept {
        using T1 = std::remove_cvref_t<T>;
        const auto * mem = reinterpret_cast<const std::byte*>(_memory) + offset_of<T1>();
        const T * m = start_lifetime_as_array_impl<T1>(mem, capacity());
        return { m, m + capacity() };
    }

    template<typename T>
    stl::span<T> array_of() noexcept {
        using T1 = std::remove_cvref_t<T>;
        auto * mem = reinterpret_cast<std::byte*>(_memory) + offset_of<T1>();
        T * m = start_lifetime_as_array_impl<T1>(mem, capacity());
        return { m, m + count() };
    }

    template<typename T>
    stl::span<const T> array_of() const noexcept {
        using T1 = std::remove_cvref_t<T>;
        const auto * mem = reinterpret_cast<const std::byte*>(_memory) + offset_of<T1>();
        const T * m = start_lifetime_as_array_impl<T1>(mem, capacity());
        return { m, m + count() };
    }

    template<typename T>
    stl::span<T> objects_array_of() noexcept {
        // Objects of type T have already been created at the address base_ptr via placement new / construct_at. 
        // std::launder tells the compiler: "there are live objects of type T at this address;
        // do not optimize access based on the original pointer type (std::byte* / void*)".
        using T1 = std::remove_cvref_t<T>;
        auto * mem = reinterpret_cast<std::byte*>(_memory) + offset_of<T1>();
        auto * m = std::launder(reinterpret_cast<T*>(mem));
        return { m, m + count() };
    }

    template<typename T>
    stl::span<const T> objects_array_of() const noexcept {
        // Objects of type T have already been created at the address base_ptr via placement new / construct_at. 
        // std::launder tells the compiler: "there are live objects of type T at this address;
        // do not optimize access based on the original pointer type (std::byte* / void*)".
        using T1 = std::remove_cvref_t<T>;
        const auto * mem = reinterpret_cast<const std::byte*>(_memory) + offset_of<T1>();
        const auto * m = std::launder(reinterpret_cast<const T*>(mem));
        return { m, m + count() };
    }

    bool empty() const noexcept {
        return header().lastIndex == std::numeric_limits<uint32_t>::max();
    }

    bool full() const noexcept {
        return header().lastIndex == header().info.capacity - 1u;
    }

    uint32_t enlarge(uint32_t size = 1u) noexcept {
        auto & h = header();
        auto & idx = h.lastIndex;
        idx += size;
        assert(idx < capacity());

        uint16_t i = 0u;
        for (auto o : h.info.offsets) {
            if (o != kUnknownOffset && TypeRegistry::info(i).track_changes) {
                *get_version_ptr(idx, i) = 0u; // identify version
            }
            ++i;
        }
        return idx;
    }

    void erase(uint32_t idx) noexcept {
        assert(idx < capacity());
        auto & h = header();
        auto & lastIdx = h.lastIndex;
        if (idx == lastIdx) {
            uint16_t i = 0u;
            for (auto o : h.info.offsets) {
                if (o != kUnknownOffset) {
                    const auto & info = TypeRegistry::info(i);
                    if (!info.trivially_destructible) {
                        info.destroy(get_object_ptr(idx, i));
                    }

                    if (info.track_changes) {
                        *get_version_ptr(idx, i) = 0u;
                    }
                }
                ++i;
            }
            --lastIdx;
            return;
        }

        uint16_t i = 0u;
        for (auto o : h.info.offsets) { // erase from all arrays
            if (o != kUnknownOffset) {
                erase_object(idx, i);
            }
            ++i;
        }

        --lastIdx;
    }

    void erase_object(uint32_t idx, TypeId id) noexcept {
        const auto & info = TypeRegistry::info(id);
        const auto last = header().lastIndex;
        auto * a = get_object_ptr(idx, id);
        auto * b = get_object_ptr(last, id);
        
        // swap with last
        if (!info.trivially_relocatable) {
            info.move_replace(a, b);
        } else {
            std::memcpy(a, b, info.size);
        }

        if (info.track_changes) {
            *get_version_ptr(idx, id) = *get_version_ptr(last, id);
        }

        if (!info.trivially_destructible) {
            info.destroy(b);
        }
    }

    template<typename T>
    void erase_object(uint32_t idx) noexcept {
        erase_object(idx, typeId<std::remove_cvref_t<T>>());
    }

    void pop_back() noexcept {
        auto & h = header();
        if (h.lastIndex == std::numeric_limits<uint32_t>::max()) {
            return;
        }
        uint16_t i = 0u;
        for (auto o : h.info.offsets) {
            if (o != kUnknownOffset) {
                const auto & info = TypeRegistry::info(i);
                if (!info.trivially_destructible) {
                    info.destroy(get_object_ptr(h.lastIndex, i));
                }

                if (info.track_changes) {
                    *get_version_ptr(h.lastIndex, i) = 0u;
                }
            }
            ++i;
        }
        --h.lastIndex;
    }

    // move all components from src[srcIdx] to this[dstIdx], replacing the contents of dst,
    // without modify src (the source will be removed later via src.pop_back())
    void move_into(uint32_t dstIdx, Chunk & src, uint32_t srcIdx, bool constructDst) noexcept {
        uint16_t i = 0u;
        const auto & srcOffsets = src.header().info.offsets;
        const auto & dstOffsets = header().info.offsets;

        for (auto o : srcOffsets) {
            if (o != kUnknownOffset && dstOffsets[i] != kUnknownOffset) {
                const auto & info = TypeRegistry::info(i);
                void * d = get_object_ptr(dstIdx, i);
                void * s = src.get_object_ptr(srcIdx, i);
                if (info.trivially_relocatable) {
                    std::memcpy(d, s, info.size);
                } else if (constructDst) {
                    info.move_construct(d, s); // move-construct from src
                } else {
                    info.move_replace(d, s); // destroy dst, move-construct from src
                }

                if (info.track_changes) {
                    *get_version_ptr(dstIdx, i) = *src.get_version_ptr(srcIdx, i);
                }
            }
            ++i;
        }
    }

    void * get_object_ptr(uint32_t idx, TypeId id) noexcept {
        const auto & info = TypeRegistry::info(id);
        return reinterpret_cast<std::byte*>(_memory) + offset_of(id) + idx * align_value(info.size, info.align);
    }

    const uint32_t * get_version_ptr_by_offset(uint32_t offset, uint32_t idx) const noexcept {
        assert(offset != kUnknownOffset);
        return reinterpret_cast<uint32_t*>(reinterpret_cast<std::byte*>(_memory) + offset) + idx;
    }

    uint32_t * get_version_ptr_by_offset(uint32_t offset, uint32_t idx) noexcept {
        assert(offset != kUnknownOffset);
        return reinterpret_cast<uint32_t*>(reinterpret_cast<std::byte*>(_memory) + offset) + idx;
    }

    const uint32_t * get_version_ptr(uint32_t idx, TypeId id) const noexcept {
        return get_version_ptr_by_offset(header().info.versionOffsets[id], idx);
    }

    uint32_t * get_version_ptr(uint32_t idx, TypeId id) noexcept {
        return get_version_ptr_by_offset(header().info.versionOffsets[id], idx);
    }

    template<typename T>
    T & get_object(uint32_t idx) noexcept {
        using T1 = std::remove_cvref_t<T>;
        return *std::launder(reinterpret_cast<T*>(reinterpret_cast<std::byte*>(_memory) + offset_of<T1>() + idx * stride<T1>()));
    }

    template<typename T>
    const T & get_object(uint32_t idx) const noexcept {
        using T1 = std::remove_cvref_t<T>;
        return *std::launder(reinterpret_cast<const T*>(reinterpret_cast<const std::byte*>(_memory) + offset_of<T1>() + idx * stride<T1>()));
    }

    template<typename T>
    uint32_t get_version(uint32_t idx) const noexcept {
        using T1 = std::remove_cvref_t<T>;
        const auto off = header().info.versionOffsets[typeId<T1>()];
        assert(off != kUnknownOffset);
        return *std::launder(reinterpret_cast<uint32_t*>(reinterpret_cast<std::byte*>(_memory) + off) + idx);
    }

    template<typename T>
    void emplace_object(uint32_t idx, T && object) noexcept {
        using T1 = std::remove_cvref_t<T>;
        static_assert(alignof(T1) <= alignof(std::max_align_t));

        assert(idx < capacity());
        auto * mem = reinterpret_cast<std::byte*>(_memory) + offset_of<T1>() + idx * stride<T1>();
        new(mem) T(std::move(object));
    }

    template<typename T, typename... Args>
    void emplace_object(uint32_t idx, Args &&... args) noexcept {
        using T1 = std::remove_cvref_t<T>;
        static_assert(alignof(T1) <= alignof(std::max_align_t));

        assert(idx < capacity());
        auto * mem = reinterpret_cast<std::byte*>(_memory) + offset_of<T1>() + idx * stride<T1>();
        new(mem) T(std::forward<Args>(args)...);
    }

    void * memory() const noexcept {
        return _memory;
    }

    void release() noexcept {
        if (_memory == nullptr) {
            return;
        }

        auto & h = header();
        if (h.lastIndex != std::numeric_limits<uint32_t>::max()) {
            uint32_t i = 0u;
            for (auto o : h.info.offsets) { // need destroy from all arrays
                if (o != kUnknownOffset) {
                    const auto & info = TypeRegistry::info(i);
                    if (!info.trivially_destructible) {
                        for (auto idx = 0u; idx <= h.lastIndex; ++idx) {
                            info.destroy(get_object_ptr(idx, i));
                        }
                    }

                    if (info.track_changes) {
                        for (auto idx = 0u; idx <= h.lastIndex; ++idx) {
                            *get_version_ptr(idx, i) = 0u;
                        }
                    }
                }
                ++i;
            }
        }

        _memory = nullptr;
    }


    void mark_changed(TypeId id, uint32_t idx, uint32_t tick) noexcept {
        const auto offset = header().info.versionOffsets[id];
        if (offset == kUnknownOffset) {
            return;
        }
        *get_version_ptr_by_offset(offset, idx) = tick;
    }

    bool changed_since(TypeId id, uint32_t idx, uint32_t seen) const noexcept { 
        const auto offset = header().info.versionOffsets[id];
        if (offset == kUnknownOffset) {
            return false;
        }
        return *get_version_ptr_by_offset(offset, idx) > seen;
    }

private:
    void * _memory = nullptr;
};

}