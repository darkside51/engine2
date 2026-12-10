#pragma once

#include "chunk.h"
#include "mask.h"
#include "types.h"

#include "stl/array.h"
#include "stl/vector.h"

#include <cstdint>
#include <ranges>

namespace engine::ecs {

class Archetype {
public:
    struct EntityPlace {
        uint32_t chunkIdx = 0u; // index of chunk
        uint32_t idx = 0u;  // index of object
    };

    Archetype(Mask mask) : _mask(mask), _typeInfo(mask) {}
    ~Archetype() {
        for (auto * c: _chunks) {
            ChunkBlocksPool::freeChunk(c);
        }
        _chunks.clear();
    }

    const Mask & mask() const noexcept { return _mask; }

    stl::span<Entity> entities() noexcept { return _entities; }
    stl::span<const Entity> entities() const noexcept { return _entities; }

    size_t entities_count() const noexcept { return _entities.size(); }

    void * component(TypeId id, uint32_t idx) noexcept {
        const auto chunkIdx = idx / _typeInfo.capacity;
        const auto entityIdx = idx % _typeInfo.capacity;
        return _chunks[chunkIdx]->get_object_ptr(entityIdx, id);
    }

    template<typename T, typename F>
    void pass(F && f) noexcept {
        auto items_view = _chunks 
            | std::views::transform([](memory::Chunk * c) { return c->objects_array_of<T>(); }) // Chunk* -> span<T>
            | std::views::join; // merge all spans to one

        for (T & item : items_view) {
            f(item);
        }
    }

    uint32_t chunks_count() const noexcept {
        return _chunks.size();
    }

    template<typename T>
    stl::span<T> objects_array_of(uint32_t chunkIdx) noexcept {
        return _chunks[chunkIdx]->objects_array_of<T>();
    }

    template<typename T>
    stl::span<const T> objects_array_of(uint32_t chunkIdx) const noexcept {
        return _chunks[chunkIdx]->objects_array_of<T>();
    }

    uint32_t add_entity(Entity entity) {
        auto const result = _entities.size();
        if (result >= _typeInfo.capacity) {
            _chunks.emplace_back(memory::ChunkBlocksPool::getChunk(_typeInfo));
        }
        _entities.push_back(entity);
        return result;
    }

    bool remove_entity(uint32_t idx) noexcept {
        const uint32_t last = _entities.size() - 1u;
        const bool moved = idx != last;
        const auto place = entity_place(idx);
        auto * chunk = _chunks[place.chunkIdx];
        chunk->erase(place.idx);
        // do not remove chunks now, need use migrate process

        if (moved) {
            _entities[idx] = _entities[last];
        }

        _entities.pop_back();
        return moved;
    }

    EntityPlace entity_place(uint32_t idx) const noexcept {
        assert(_typeInfo.capacity > 0u);
        return {
            .chunkIdx = idx / _typeInfo.capacity,
            .idx = idx % _typeInfo.capacity
        };
    }

private:
    Mask _mask;
    memory::Chunk::TypeInfo _typeInfo;
    stl::vector<memory::Chunk*> _chunks;
    stl::vector<Entity> _entities;
};

}