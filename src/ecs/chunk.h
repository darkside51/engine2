#pragma once

#include "mask.h"
#include "meta.h"
#include "common/align.h"

#include <cstddef>
#include <cstdlib>
#include <limits>

namespace engine::ecs::memory {

class Chunk {
    static constexpr size_t kChunkSizeInBytes = 16u * 1024u; // 16kb

    struct Header {
        uint32_t lastIndex = std::numeric_limits<uint32_t>::max();
        // нужны offsets до каждого массива компонент, относительно _memory, хранить где - то снаружи, чтоб не копировать во все чанки, тут можно держать ссылку
    };

public:
    Chunk(const Mask & m) {            
        _memory = std::malloc(kChunkSizeInBytes);
        // kChunkSizeInBytes - sizeof(Header);
        size_t totalStride = 0u;
        for (uint16_t i = 0u; i < kMaxComponents; ++i) {
            if (m.check(i)) {
                const auto & meta = TypeRegistry::info(i);
                totalStride += stride(meta.size, meta.align);
            }
        }

        _capacity = (kChunkSizeInBytes - stride<Header>()) / totalStride;
        while (true) {
            size_t offset = 0u;
            for (uint16_t i = 0u; i < kMaxComponents; ++i) {
                if (m.check(i)) {
                    const auto & meta = TypeRegistry::info(i);
                    offset = (offset + meta.align - 1u) / meta.align * meta.align;
                    offset += meta.size * _capacity;
                }
            }

            if (offset <= kChunkSizeInBytes) {
                break;
            }
            --_capacity;
        }

        Header & h = *reinterpret_cast<Header*>(_memory);
        h.lastIndex = _capacity;
    }

    ~Chunk() {
        std::free(_memory);
        _capacity = 0u;
    }

    const Header & header() const noexcept {
        return *reinterpret_cast<Header*>(_memory);
    }

    uint32_t capacity() const noexcept {
        return _capacity;
    }

private:
    void * _memory = nullptr;
    uint32_t _capacity = 0u;
};

}