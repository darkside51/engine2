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
        uint32_t capacity = 0u;

        TypeInfo(const Mask & m) {
            if (m.empty()) {
                return;
            }
            
            size_t totalStride = 0u;
            for (uint16_t i = 0u; i < kMaxComponents; ++i) {
                if (m.check(i)) {
                    const auto & meta = TypeRegistry::info(i);
                    totalStride += align_value(meta.size, meta.align);
                }
            }

            constexpr auto kHeaderStride = stride<Header>();
            capacity = (kChunkSizeInBytes - kHeaderStride) / totalStride;
            while (true) {
                size_t offset = kHeaderStride;
                for (uint16_t i = 0u; i < kMaxComponents; ++i) {
                    if (m.check(i)) {
                        const auto & meta = TypeRegistry::info(i);
                        offset = align_value(offset, meta.align);
                        offsets[i] = static_cast<uint32_t>(offset);
                        offset += align_value(meta.size, meta.align) * capacity;
                    } else {
                        offsets[i] = kUnknownOffset;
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
    Chunk(const TypeInfo & info) :
        _memory{::operator new(kChunkSizeInBytes, std::align_val_t{alignof(std::max_align_t)})}, // static_assert(alignof(T) <= alignof(std::max_align_t))
        _ownsMemory(true)
    {        
        // todo chunks must get memory from common pool and no use _ownsMemory flag!
        new(_memory) Header{info};
    }

    Chunk() = default;

    Chunk(void * memory, const TypeInfo & info) :
        _memory{memory}, // static_assert(alignof(T) <= alignof(std::max_align_t))
        _ownsMemory(false)
    {        
        new(_memory) Header{info};
    }

    Chunk(Chunk && other) noexcept : _memory(other._memory), _ownsMemory(other._ownsMemory) {
        other._ownsMemory = false;
        other._memory = nullptr;
    }

    Chunk & operator=(Chunk && other) noexcept {
        if (this != &other) {
            release();

            _memory = other._memory;
            _ownsMemory = other._ownsMemory;
            other._ownsMemory = false;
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
        return offset_of(typeId<T>());
    }

    template<typename T>
    stl::span<T> memory_array_of() noexcept {
        auto * mem = reinterpret_cast<std::byte*>(_memory) + offset_of<T>();
        T * m = start_lifetime_as_array_impl<T>(mem, capacity());
        return { m, m + capacity() };
    }

    template<typename T>
    stl::span<const T> memory_array_of() const noexcept {
        const auto * mem = reinterpret_cast<const std::byte*>(_memory) + offset_of<T>();
        const T * m = start_lifetime_as_array_impl<T>(mem, capacity());
        return { m, m + capacity() };
    }

    template<typename T>
    stl::span<T> array_of() noexcept {
        auto * mem = reinterpret_cast<std::byte*>(_memory) + offset_of<T>();
        T * m = start_lifetime_as_array_impl<T>(mem, capacity());
        return { m, m + count() };
    }

    template<typename T>
    stl::span<const T> array_of() const noexcept {
        const auto * mem = reinterpret_cast<const std::byte*>(_memory) + offset_of<T>();
        const T * m = start_lifetime_as_array_impl<T>(mem, capacity());
        return { m, m + count() };
    }

    template<typename T>
    stl::span<T> objects_array_of() noexcept {
        // Objects of type T have already been created at the address base_ptr via placement new / construct_at. 
        // std::launder tells the compiler: "there are live objects of type T at this address;
        // do not optimize access based on the original pointer type (std::byte* / void*)".
        auto * mem = reinterpret_cast<std::byte*>(_memory) + offset_of<T>();
        T * m = std::launder(reinterpret_cast<T*>(mem));
        return { m, m + count() };
    }

    template<typename T>
    stl::span<const T> objects_array_of() const noexcept {
        // Objects of type T have already been created at the address base_ptr via placement new / construct_at. 
        // std::launder tells the compiler: "there are live objects of type T at this address;
        // do not optimize access based on the original pointer type (std::byte* / void*)".
        const auto * mem = reinterpret_cast<const std::byte*>(_memory) + offset_of<T>();
        const T * m = std::launder(reinterpret_cast<const T*>(mem));
        return { m, m + count() };
    }

    bool empty() const noexcept {
        return header().lastIndex == std::numeric_limits<uint32_t>::max();
    }

    bool full() const noexcept {
        return header().lastIndex == header().info.capacity - 1u;
    }

    uint32_t enlarge(uint32_t size = 1u) noexcept {
        auto & idx = header().lastIndex;
        idx += size;
        assert(idx < capacity());
        return idx;
    }

    void erase(uint32_t idx) noexcept {
        assert(idx < capacity());
        auto & lastIdx = header().lastIndex;
        if (idx == lastIdx) {
            uint16_t i = 0u;
            for (auto o : header().info.offsets) {
                if (o != kUnknownOffset) {
                    const auto & info = TypeRegistry::info(i);
                    if (!info.trivially_destructible) {
                        info.destroy(get_object_ptr(idx, i));
                    }
                }
                ++i;
            }
            --lastIdx;
            return;
        }

        auto & h = header();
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
        auto * a = get_object_ptr(idx, id);
        auto * b = get_object_ptr(header().lastIndex, id);
        
        // swap with last
        if (!info.trivially_relocatable) {
            info.move_replace(a, b);
        } else {
            std::memcpy(a, b, info.size);
        }

        if (!info.trivially_destructible) {
            info.destroy(b);
        }
    }

    template<typename T>
    void erase_object(uint32_t idx) noexcept {
        erase_object(idx, typeId<T>());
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
            }
            ++i;
        }
        --h.lastIndex;
    }

    // move all components from src[srcIdx] to this[dstIdx], replacing the contents of dst,
    // without modify src (the source will be removed later via src.pop_back())
    void move_into(uint32_t dstIdx, Chunk & src, uint32_t srcIdx) noexcept {
        uint16_t i = 0u;
        for (auto o : header().info.offsets) {
            if (o != kUnknownOffset) {
                const auto & info = TypeRegistry::info(i);
                void * d = get_object_ptr(dstIdx, i);
                void * s = src.get_object_ptr(srcIdx, i);
                if (info.trivially_relocatable) {
                    std::memcpy(d, s, info.size);
                } else {
                    info.move_replace(d, s); // destroy dst, move-construct from src
                }
            }
            ++i;
        }
    }

    void * get_object_ptr(uint32_t idx, TypeId id) noexcept {
        const auto & info = TypeRegistry::info(id);
        return reinterpret_cast<std::byte*>(_memory) + offset_of(id) + idx * align_value(info.size, info.align);
    }

    template<typename T>
    T & get_object(uint32_t idx) noexcept {
        return *std::launder(reinterpret_cast<T*>(reinterpret_cast<std::byte*>(_memory) + offset_of<T>() + idx * stride<T>()));
    }

    template<typename T>
    const T & get_object(uint32_t idx) const noexcept {
        return *std::launder(reinterpret_cast<const T*>(reinterpret_cast<const std::byte*>(_memory) + offset_of<T>() + idx * stride<T>()));
    }

    template<typename T>
    void emplace_object(uint32_t idx, T && object) noexcept {
        static_assert(alignof(T) <= alignof(std::max_align_t));

        assert(idx < capacity());
        auto * mem = reinterpret_cast<std::byte*>(_memory) + offset_of<T>() + idx * stride<T>();
        new(mem) T(std::move(object));
    }

    template<typename T, typename... Args>
    void emplace_object(uint32_t idx, Args &&... args) noexcept {
        static_assert(alignof(T) <= alignof(std::max_align_t));

        assert(idx < capacity());
        auto * mem = reinterpret_cast<std::byte*>(_memory) + offset_of<T>() + idx * stride<T>();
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
                }
                ++i;
            }
        }

        if (_ownsMemory) {
            ::operator delete(_memory, std::align_val_t{alignof(std::max_align_t)});
        }

        _ownsMemory = false;
        _memory = nullptr;
    }

private:
    void * _memory = nullptr;
    bool _ownsMemory = false; // use it, or it must be false alltimes?
};

class ChunksArray { // use archetype instead!
public:
    ChunksArray(const Mask & m) : _typeInfo(m), _chunks{1u} {
        _chunks[0u] = {_typeInfo};
    }

    const Chunk & operator[](uint16_t i) const noexcept {
        assert(i < _chunks.size());
        return _chunks[i];
    }

    Chunk & operator[](uint16_t i) noexcept {
        assert(i < _chunks.size());
        return _chunks[i];
    }

private:
    Chunk::TypeInfo _typeInfo;
    stl::vector<Chunk> _chunks;
};

}