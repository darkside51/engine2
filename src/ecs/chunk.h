#pragma once

#include "mask.h"
#include "meta.h"
#include "common/align.h"
#include "core/lifetime.h"
#include "stl/array.h"
#include "stl/span.h"

#include <cassert>
#include <cstddef>
#include <cstdlib>
#include <limits>
#include <memory>

namespace engine::ecs::memory {

class Chunk {
    static constexpr size_t kChunkSizeInBytes = 16u * 1024u; // 16kb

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
        stl::array<uint32_t, kMaxComponents> offsets;
        Mask mask;
        uint32_t capacity;

        TypeInfo(const Mask & m) : mask(m) {
            size_t totalStride = 0u;
            for (uint16_t i = 0u; i < kMaxComponents; ++i) {
                if (m.check(i)) {
                    const auto & meta = TypeRegistry::info(i);
                    totalStride += stride(meta.size, meta.align);
                }
            }

            constexpr auto kHeaderStride = stride<Header>();
            capacity = (kChunkSizeInBytes - kHeaderStride) / totalStride;
            while (true) {
                size_t offset = 0u;
                for (uint16_t i = 0u; i < kMaxComponents; ++i) {
                    if (m.check(i)) {
                        const auto & meta = TypeRegistry::info(i);
                        offsets[i] = offset + kHeaderStride;
                        offset = (offset + meta.align - 1u) / meta.align * meta.align;
                        offset += meta.size * capacity;
                    } else {
                        offsets[i] = 0xff'ff'ff'ffu; // uint32_t max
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
        _memory{std::malloc(kChunkSizeInBytes)}
    {            
        new(_memory) Header{info};
    }

    ~Chunk() {
        std::free(_memory);
    }

    const Header & header() const noexcept {
        return *start_lifetime_as_impl<const Header>(_memory);
    }

    Header & header() noexcept {
        return *start_lifetime_as_impl<Header>(_memory);
    }

    const Mask & mask() const noexcept {
        return header().info.mask;
    }

    uint32_t capacity() const noexcept {
        return header().info.capacity;
    }

    uint32_t offset_of(TypeId id) const noexcept {
        return header().info.offsets[id];
    }

    template<typename T>
    uint32_t offset_of() const noexcept {
        return offset_of(typeId<T>());
    }

    template<typename T>
    stl::span<T> array_of() noexcept {
        auto * mem = reinterpret_cast<std::byte*>(_memory) + offset_of<T>();
        T * m = start_lifetime_as_array_impl<T>(mem, capacity());
        return { m, m + capacity() };
    }

    template<typename T>
    stl::span<const T> array_of() const noexcept {
        const auto * mem = reinterpret_cast<const std::byte*>(_memory) + offset_of<T>();
        const T * m = start_lifetime_as_array_impl<T>(mem, capacity());
        return { m, m + capacity() };
    }


    template<typename T>
    stl::span<T> objects_array_of() noexcept {
        // Objects of type T have already been created at the address base_ptr via placement new / construct_at. 
        // std::launder tells the compiler: "there are live objects of type T at this address;
        // do not optimize access based on the original pointer type (std::byte* / void*)".
        auto * mem = reinterpret_cast<std::byte*>(_memory) + offset_of<T>();
        T * m = std::launder(reinterpret_cast<T*>(mem));
        return { m, m + capacity() };
    }

    template<typename T>
    stl::span<const T> objects_array_of() const noexcept {
        // Objects of type T have already been created at the address base_ptr via placement new / construct_at. 
        // std::launder tells the compiler: "there are live objects of type T at this address;
        // do not optimize access based on the original pointer type (std::byte* / void*)".
        const auto * mem = reinterpret_cast<const std::byte*>(_memory) + offset_of<T>();
        const T * m = std::launder(reinterpret_cast<const T*>(mem));
        return { m, m + capacity() };
    }

    bool empty() const noexcept {
        return header().lastIndex == header().info.capacity - 1u;
    }

    uint32_t emplace() noexcept {
        const auto result = ++header().lastIndex;
        return result;
    }

    void erase(uint32_t idx) noexcept {
        // todo: swap with last
    }

private:
    void * _memory = nullptr;
};

class ChunksArray {
public:
    ChunksArray(const Mask & m) : _typeInfo(m), _chunks{1u} {
        _chunks[0u] = std::make_unique<Chunk>(_typeInfo);
    }

    const Chunk & operator[](uint16_t i) const noexcept {
        assert(i < _chunks.size());
        return *_chunks[i];
    }

    Chunk & operator[](uint16_t i) noexcept {
        assert(i < _chunks.size());
        return *_chunks[i];
    }

private:
    Chunk::TypeInfo _typeInfo;
    std::vector<std::unique_ptr<Chunk>> _chunks;
};

}