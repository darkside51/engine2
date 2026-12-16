#pragma once

#include "archetype.h"
#include "chunk.h"
#include "mask.h"
#include "types.h"

#include "allocators/pool_allocator_chain.h"
#include "stl/unordered_map.h"
#include "stl/vector.h"
#include "stl/unordered_set.h"

#include <memory>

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
    Entity createEntity();
    void destroyEntity(Entity e) noexcept;

    template<typename T, typename...Args>
    void addComponents(Entity e, Args &&... args) {
        auto & location = _entityStorage.entities[e.index];
        Mask m{};
        Archetype * archetype0 = location.archetype;
        if (archetype0 != nullptr) {
            m = archetype0->mask;
        }
        m.append<Args...>();

        Archetype * archetype1 = nullptr;
        if (auto it = _archetypes.find(m); it != _archetypes.end()) {
            archetype1 = it->second.get();
        } else {
            auto [it2, success] = _archetypes.emplace(m, std::make_unique<Archetype>());
            assert(success);
            archetype1 = it2->second.get();
        }

        if (archetype0 == archetype1) {
            return;
        }

        if (archetype0 != nullptr) {
            archetype0->mark_remove(location.index);
            _pendingArchetypes.insert(archetype0);
        }

        location.index = archetype1->add_entity(e);
        location.archetype = archetype1;
    }

    void flush() noexcept; // at the end of frame, on ecs thread

private:
    static constexpr uint32_t kErrorIndex = 0xff'ff'ff'ffu;

    struct EntityLocation {
        Archetype * archetype = nullptr;
        uint32_t index = 0u;
    };

    struct EntityStorage {
        stl::vector<EntityLocation> entities;
        stl::vector<Entity> free;
    };

    memory::ChunkPool _chunkPool;
    EntityStorage _entityStorage;

    stl::unordered_set<Archetype*> _pendingArchetypes;
    stl::unordered_set<uint32_t> _pendingDestroy;
 
    using ArchetypesMap = stl::unordered_map<Mask, std::unique_ptr<Archetype>, hash::Mask_hash, std::equal_to<>>;
    ArchetypesMap _archetypes;
};

}