#pragma once

#include "archetype.h"
#include "chunk.h"
#include "command_list.h"
#include "entity_id_source.h"
#include "mask.h"
#include "types.h"
#include "query.h"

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

    ChunkPool() = default;
    ChunkPool(size_t poolCapacity, size_t poolsCount) : allocator{poolCapacity, poolsCount} {}

private:
    using ChunksAllocator = allocators::PoolAllocatorChain<kChunkSizeInBytes, kChunkMemoryAlign, false, false>;
    ChunksAllocator allocator{1024u, 16u}; // 16 pools fo 1024 chunks: 256Mb max (default)
};

}

class World {
public:
    struct EntityLocation {
        Archetype * archetype = nullptr;
        uint32_t index = 0u;
    };

    Entity createEntity();
    void destroyEntity(Entity e) noexcept;

    void begin_frame() noexcept;// at the begin of frame, on ecs thread
    void end_frame() noexcept; // at the end of frame, on ecs thread

    Archetype * archetype(const Mask & m) const noexcept {
        if (auto it = _archetypes.find(m); it != _archetypes.end()) {
            return it->second.get();
        }

        return nullptr;
    }

    Archetype * get_or_create_archetype(const Mask & m) noexcept {
        if (auto * type = archetype()) {
            return type;
        }

        auto [it, success] = _archetypes.emplace(m, std::make_unique<Archetype>(_chunkPool, m));
        assert(success);
        return _archetypeList.emplace_back(it->second.get());
    }

    template<typename...Args>
    Archetype * archetype() const noexcept {
        return archetype(Mask::from_types<Args...>());
    }

    template<typename...Args>
    Archetype * get_or_create_archetype() noexcept {
        return get_or_create_archetype(Mask::from_types<Args...>());
    }

    template<typename...Args>
    EntityLocation setComponents(Entity e) {
        auto & location = _entityStorage.entities[e.index];
        Mask m{};
        Archetype * archetype0 = location.archetype;
        if (archetype0 != nullptr) {
            m = archetype0->mask();
        }
        m.append<Args...>();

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

    template<typename... Args>
    EntityLocation setComponents(Entity e, Args &&... args) {
        auto & storage = _entityStorage.entities[e.index];
        const auto mask = storage.archetype != nullptr ? storage.archetype->mask() : Mask{};

        const auto & location = setComponents<std::remove_cvref_t<Args>...>(e);

        auto assign = [&](auto & c, auto && v) noexcept {
            using T = std::remove_cvref_t<decltype(v)>;
            if (mask.check<T>()) { // the component already existed: after migration, the slot is active -> we assign it
                c = std::forward<decltype(v)>(v);
            } else { // new component: raw slot -> construct from argument
                TypeRegistry::info<T>().move_construct(&c, &v);
            }
        };

        (assign(
            location.archetype->template component<std::remove_cvref_t<Args>>(location.index), 
            std::forward<Args>(args)
        ), ...);

        ((location.archetype->template mark_changed<std::remove_cvref_t<Args>>(location.index, _tick)),...);
        return location;
    }

    template<typename...Args>
    EntityLocation removeComponents(Entity e) {
        auto & location = _entityStorage.entities[e.index];
        
        Archetype * archetype0 = location.archetype;
        if (archetype0 == nullptr) {
            return location;
        }

        Mask m = archetype0->mask();
        m.substract<Args...>();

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

    template<typename T>
    const T & const_component(Entity e) const noexcept {
        auto & location = _entityStorage.entities[e.index];
        return location.archetype->component<T>(location.index);
    }

    template<typename T>
    T & component(Entity e) const noexcept {
        auto & location = _entityStorage.entities[e.index];
        return location.archetype->component<T>(location.index);
    }
    
    template<typename T>
    void mark_component_changed(Entity e) const noexcept {
        auto & location = _entityStorage.entities[e.index];
        return location.archetype->mark_changed(typeId<T>(), location.index, _tick);
    }

    template <typename... Include, typename... Exclude, typename F>
    void query(Without<Exclude...>, F && f) {
        auto && [q, isNew] = _queries.get_or_create<Include..., Exclude...>();
        if (isNew) {
            q.required = Mask::from_types<Include...>();
            q.excluded = Mask::from_types<Exclude...>();
        }

        for (size_t i = q.scanned; i < _archetypeList.size(); ++i) {
            Archetype * a = _archetypeList[i];
            if (a->mask().contains(q.required) && !a->mask().intersects(q.excluded)) {
                q.matched.push_back(a);
            }
        }
        q.scanned = _archetypeList.size();

        for (Archetype * a : q.matched) {
            a->template pass<Include...>(std::forward<F>(f));
        }
    }

    template <typename... Include, typename F>
    void query(F && f) { query<Include...>(Without<>{}, std::forward<F>(f)); }

    EntityIdSource & idSource() noexcept { return _idSource; }
    const EntityIdSource & idSource() const noexcept { return _idSource; }
    
    void identifyEntity(Entity e) noexcept;

    void apply(CommandList & list);

private:
    static constexpr uint32_t kErrorIndex = 0xff'ff'ff'ffu;

    struct EntityStorage {
        stl::vector<EntityLocation> entities;
        stl::vector<Entity> freed;
    };

    memory::ChunkPool _chunkPool;
    EntityStorage _entityStorage;
    EntityIdSource _idSource;

    stl::unordered_set<Archetype*> _pendingArchetypes;
    stl::unordered_set<uint32_t> _pendingDestroy;
 
    using ArchetypesMap = stl::unordered_map<Mask, std::unique_ptr<Archetype>, hash::Mask_hash, std::equal_to<>>;
    ArchetypesMap _archetypes;
    stl::vector<Archetype*> _archetypeList;

    Queries _queries;

    uint32_t _tick = 0u;
};

}