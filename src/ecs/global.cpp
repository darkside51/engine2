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

World::EntityLocation World::setComponentsMask(Entity e, const Mask & addMask) {
    auto & location = _entityStorage.entities[e.index];

    Mask m = location.archetype != nullptr ? location.archetype->mask() : Mask{};
    m.append(addMask);

    Archetype * archetype0 = location.archetype;
    Archetype * archetype1 = get_or_create_archetype(m);

    if (archetype0 == archetype1) {
        return location;
    }

    auto const dtsIndex = archetype1->add_entity(e);

    if (archetype0 != nullptr) {
        const auto place0 = archetype0->entity_place(location.index);
        const auto place1 = archetype1->entity_place(dtsIndex);
        archetype1->chunkAt(place1.chunkIdx).move_into(place1.idx, archetype0->chunkAt(place0.chunkIdx), place0.idx, true);

        archetype0->mark_remove(location.index);
        _pendingArchetypes.insert(archetype0);
    }

    location.index = dtsIndex;
    location.archetype = archetype1;
    return location;
}

World::EntityLocation World::removeComponentsMask(Entity e, const Mask & removeMask) {
    auto & location = _entityStorage.entities[e.index];

    Archetype * archetype0 = location.archetype;
    if (archetype0 == nullptr) {
        return location;
    }

    Mask m = archetype0->mask();
    m.substract(removeMask);

    if (m.empty()) {
        archetype0->mark_remove(location.index);
        _pendingArchetypes.insert(archetype0);

        location = {}; // archetype = nullptr, index = 0u
        return location;
    }

    Archetype * archetype1 = get_or_create_archetype(m);

    if (archetype0 == archetype1) {
        return location;
    }

    auto const dtsIndex = archetype1->add_entity(e);

    const auto place0 = archetype0->entity_place(location.index);
    const auto place1 = archetype1->entity_place(dtsIndex);
    archetype1->chunkAt(place1.chunkIdx).move_into(place1.idx, archetype0->chunkAt(place0.chunkIdx), place0.idx, true);

    archetype0->mark_remove(location.index);
    _pendingArchetypes.insert(archetype0);

    location.index = dtsIndex;
    location.archetype = archetype1;
    return location;
}

void World::applySetComponents(const SetComponentsCommand & command) {
    auto & storage = _entityStorage.entities[command.entity.index];
    const Mask existedMask = storage.archetype != nullptr ? storage.archetype->mask() : Mask{};

    // migrate the entity to the archetype that includes the new components first
    const EntityLocation location = setComponentsMask(command.entity, command.mask);

    // then write the payload: existing components are assigned over, new ones are move-constructed
    const std::byte * src = command.payload();
    for (TypeId id = 0u; id < kMaxComponents; ++id) {
        if (!command.mask.check(id)) {
            continue;
        }

        const auto & meta = TypeRegistry::info(id);
        src = align_ptr(src, meta.align);

        void * dst = location.archetype->component(id, location.index);
        if (existedMask.check(id)) {
            meta.move_replace(dst, const_cast<std::byte *>(src));
        } else {
            meta.move_construct(dst, const_cast<std::byte *>(src));
        }

        location.archetype->mark_changed(id, location.index, _tick);
        src += meta.size;
    }
}

void World::apply(CommandList & list) {
    for (const Command & command : list) {
        switch (command.type) {
            case CommandType::eCreateEntity: {
                const auto & c = static_cast<const CreateEntityCommand &>(command);
                identifyEntity(c.entity);
                break;
            }
            case CommandType::eDestroyEntity: {
                const auto & c = static_cast<const DestroyEntityCommand &>(command);
                const auto entity = c.entity;
                _idSource.recycle_no_lock(Entity{ entity.index, entity.generation + 1u });
                break;
            }
            case CommandType::eSetComponents: {
                applySetComponents(static_cast<const SetComponentsCommand &>(command));
                break;
            }
            case CommandType::eRemoveComponents: {
                const auto & c = static_cast<const RemoveComponentsCommand &>(command);
                removeComponentsMask(c.entity, c.mask);
                break;
            }
            case CommandType::eUndefined:
            default:
                break;
        }

        list.destroyCommand(command);
    }

    list.clearCommands();
}

}