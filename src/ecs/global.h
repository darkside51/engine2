#pragma once

#include "archetype.h"
#include "chunk.h"
#include "types.h"

#include "allocators/pool_allocator_chain.h"
#include "stl/vector.h"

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
    Entity createEntity() {
        return {};
    }

    void destroyEntity(Entity e) noexcept {

    }

    template<typename T, typename...Args>
    void addComponent(Entity e, Args &&... args) {

    }

    void flush() noexcept { // at the end of frame, on ecs thread

    }

private:
    struct EntityLocation {
        Archetype * archetype = nullptr;
        uint32_t index = 0u;
    };

    union EntityHolder {
        EntityLocation location;
        uint32_t next = 0xff'ff'ff'ffu;
    };

    struct EntityStorage {
        stl::vector<EntityLocation> entities;
    };

    memory::ChunkPool _chunkPool;
    EntityStorage _entityStorage;
    stl::vector<Entity> _pendingToRemove;
};

}