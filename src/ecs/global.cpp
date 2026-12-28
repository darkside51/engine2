#include "global.h"
#include "chunk.h"

namespace engine::ecs {
namespace memory {
    Chunk ChunkPool::getChunk(const Chunk::TypeInfo & info) noexcept {
        return {allocator.alloc(), info}; // create chunk and return
    }

    void ChunkPool::returnChunk(Chunk & chunk) noexcept {
        void * mem = chunk.memory();
        chunk.release();
        allocator.free(mem); // return memory to pool
    }
}

Entity World::createEntity() {
    // if (!_entityStorage.free.empty()) {
    //     const auto [idx, gen] = _entityStorage.free.back();
    //     _entityStorage.free.pop_back();
    //     _entityStorage.entities[idx] = {};
    //     return {
    //         idx,
    //         gen + 1u
    //     };
    // }

    // _entityStorage.entities.emplace_back(nullptr, 0u);
    // return {
    //     static_cast<uint32_t>(_entityStorage.entities.size() - 1u),
    //     0u
    // };

    Entity e = _idSource.alloc_one(); //alloc_one_no_lock??
    identifyEntity(e);
    return e;
}

void World::destroyEntity(Entity e) noexcept {
    // auto & location = _entityStorage.entities[e.index];
    // if (Archetype * archetype = location.archetype) {
    //     archetype->mark_remove(location.index);
    //     _pendingArchetypes.insert(archetype);
    //     _pendingDestroy.insert(e.index);
    // } else {
    //     _entityStorage.free.emplace_back(e); // without archetype
    // }

    _idSource.recycle(Entity{ e.index, e.generation + 1u }); // recycle_batch_no_lock??
}


void World::identifyEntity(Entity e) noexcept {
    if (e.index >= _entityStorage.entities.size()) {
        _entityStorage.entities.resize(e.index + 1u); // +1u?
    }

    _entityStorage.entities[e.index] = {}; // EntityLocation
}

void World::begin_frame() noexcept {
    ++_tick;
}

void World::end_frame() noexcept {
    // flush:
    for (Archetype * archetype : _pendingArchetypes) {
        archetype->flush_removals([this](const Archetype::RemoveOp & op) noexcept {
            if (op.updated.index != kErrorIndex) {
                _entityStorage.entities[op.updated.index].index = op.idx; // swap-last moved index
            }
            if (op.removed.index != kErrorIndex && _pendingDestroy.erase(op.removed.index) > 0u) {
                _entityStorage.entities[op.removed.index] = {}; // on destroyEntity
                _entityStorage.freed.emplace_back(Entity{ op.removed.index, op.removed.generation + 1u });
            }
        });
    }

    _pendingArchetypes.clear();

    {
        // a non-blocking approach can be used,
        // since at this stage we are already awaiting the completion of tasks from the worker threads
        _idSource.recycle_batch_no_lock(_entityStorage.freed.data(), _entityStorage.freed.size());
        _entityStorage.freed.clear();
    }

    //
}

void World::apply(CommandList & list) {

}

}