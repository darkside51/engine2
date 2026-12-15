#pragma once

#include "chunk.h"

#include "allocators/pool_allocator_chain.h"

namespace engine::ecs {
    
namespace memory {

class Chunk;
class ChunkPool {
public:
    Chunk getChunk(const Chunk::TypeInfo & info) noexcept;
    void returnChunk(Chunk & chunk) noexcept;

private:
    using ChunksAllocator = allocators::PoolAllocatorChain<kChunkSizeInBytes, alignof(std::max_align_t), false, false>;
    ChunksAllocator allocator{1024u, 16u}; // 16 pools fo 1024 chunks: 256Mb max
};

}

class World {
public:

private:

};

}