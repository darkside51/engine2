#pragma once

#include "mask.h"
#include "meta.h"
#include "common/align.h"
#include "core/lifetime.h"
#include "stl/array.h"
#include "stl/span.h"

#include <cstddef>
#include <cstdlib>
#include <limits>

namespace engine::ecs::memory {

class Chunk {
    static constexpr size_t kChunkSizeInBytes = 16u * 1024u; // 16kb

public:
    struct ChunkMetaInfo;

private:
    struct Header {
        uint32_t lastIndex = std::numeric_limits<uint32_t>::max();
        // нужны offsets до каждого массива компонент, относительно _memory, хранить где - то снаружи, чтоб не копировать во все чанки, тут можно держать ссылку
        const ChunkMetaInfo & info;

        Header(const ChunkMetaInfo & info) : info(info) {}
    };

public:
    struct ChunkMetaInfo {
        stl::array<uint32_t, kMaxComponents> offsets;
        uint32_t capacity;

        ChunkMetaInfo(const Mask & m) {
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
    Chunk(const Mask & m) : 
        _memory{std::malloc(kChunkSizeInBytes)} {            
        // kChunkSizeInBytes - sizeof(Header);
        static ChunkMetaInfo info{m};
        new(_memory) Header{info};
    }

    Chunk(const ChunkMetaInfo & info) :
        _memory{std::malloc(kChunkSizeInBytes)}
    {            
        new(_memory) Header{info};
    }

    ~Chunk() {
        std::free(_memory);
    }

    const Header & header() const noexcept {
        return *start_lifetime_as_impl<Header>(_memory);
    }

    uint32_t capacity() const noexcept {
        return start_lifetime_as_impl<Header>(_memory)->info.capacity;
    }

    uint32_t offset_of(TypeId id) const noexcept {
        return start_lifetime_as_impl<Header>(_memory)->info.offsets[id];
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

private:
    void * _memory = nullptr;
};

}