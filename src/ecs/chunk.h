#pragma once

#include "mask.h"
#include "common/align.h"

#include <cstddef>
#include <cstdlib>

namespace engine::ecs::memory {

class Chunk {
    static constexpr size_t kChunkSizeInBytes = 16u * 1024u; // 16kb

    struct Header {};

public:
    Chunk(const Mask & m) {            
        _memory = std::malloc(kChunkSizeInBytes);
        // kChunkSizeInBytes - sizeof(Header);
    }

    ~Chunk() {
        std::free(_memory);
    }

private:
    void * _memory = nullptr;
    uint32_t _capacity;
};

}