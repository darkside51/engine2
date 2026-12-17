#pragma once

#include "chunk.h"
#include "mask.h"
#include "types.h"

#include "stl/algorithm.h"
#include "stl/array.h"
#include "stl/vector.h"

#include <cstdint>
#include <ranges>

namespace engine::ecs {

namespace memory {
    class ChunkPool;
}

class Archetype {
    struct TypeDescriptor {
        uint32_t offset = 0u; // offset in chunk
        uint32_t stride = 0u; // align_value(size, align)
    };

public:
    struct EntityPlace {
        uint32_t chunkIdx = 0u; // index of chunk
        uint32_t idx = 0u;  // index of object
    };

    struct RemoveOp {
        Entity removed{};
        Entity updated{};
        uint32_t idx = 0xff'ff'ff'ffu;// == idx
        // bool destroyed = false; // use it?
        
        bool moved() const noexcept { return idx != 0xff'ff'ff'ffu; }
    };

    Archetype(memory::ChunkPool & chunksPool, Mask mask) : _mask(mask), _typeInfo(mask), _chunksPool(chunksPool) {}
    ~Archetype();

    const Mask & mask() const noexcept { return _mask; }

    stl::span<Entity> entities() noexcept { return _entities; }
    stl::span<const Entity> entities() const noexcept { return _entities; }

    size_t entities_count() const noexcept { return _entities.size(); }

    void * component(TypeId id, uint32_t idx) noexcept {
        const auto chunkIdx = idx / _typeInfo.capacity;
        const auto entityIdx = idx % _typeInfo.capacity;
        return _chunks[chunkIdx].get_object_ptr(entityIdx, id);
    }

    void mark_changed(TypeId id, uint32_t idx, uint32_t tick) noexcept {
        const auto chunkIdx = idx / _typeInfo.capacity;
        const auto entityIdx = idx % _typeInfo.capacity;
        return _chunks[chunkIdx].mark_changed(entityIdx, id, tick);
    }

    template<typename T>
    T & component(uint32_t idx) noexcept {
        return *static_cast<T*>(component(typeId<T>(), idx));
    }

    template<typename T>
    const T & component(uint32_t idx) const noexcept {
        return *static_cast<const T*>(component(typeId<T>(), idx));
    }

    template<typename T>
    void mark_changed(uint32_t idx, uint32_t tick) noexcept {
        mark_changed(typeId<T>(), idx, tick);
    }

    template <typename... Ts, typename F>
    void pass(F && f) noexcept {
        for (auto & chunk : _chunks) {
            [n = chunk.count(), &f](auto... spans) noexcept {
                for (uint32_t i = 0u; i < n; ++i) {
                    f(spans[i]...);
                }
            }(chunk.template array_of<Ts>()...);
        }
    }

    uint32_t chunks_count() const noexcept {
        return _chunks.size();
    }

    template<typename T>
    stl::span<T> objects_array_of(uint32_t chunkIdx) noexcept {
        return _chunks[chunkIdx].objects_array_of<T>();
    }

    template<typename T>
    stl::span<const T> objects_array_of(uint32_t chunkIdx) const noexcept {
        return _chunks[chunkIdx].objects_array_of<T>();
    }

    uint32_t add_entity(Entity entity);
    RemoveOp remove_entity(uint32_t idx) noexcept;

    EntityPlace entity_place(uint32_t idx) const noexcept {
        assert(_typeInfo.capacity > 0u);
        return {
            .chunkIdx = idx / _typeInfo.capacity,
            .idx = idx % _typeInfo.capacity
        };
    }

    memory::Chunk & chunkAt(uint32_t i) noexcept {
        return _chunks[i];
    }

    const memory::Chunk & chunkAt(uint32_t i) const noexcept {
        return _chunks[i];
    }

    void mark_remove(uint32_t idx) noexcept {
        _pendingToRemove.push_back(idx);
    }

    template<typename F>
    void flush_removals(F && on_removed) noexcept {
        if (_pendingToRemove.empty()) {
            return;
        }

        stl::sort(_pendingToRemove.begin(), _pendingToRemove.end(), std::greater<uint32_t>{});
        _pendingToRemove.erase(stl::unique(_pendingToRemove.begin(), _pendingToRemove.end()), _pendingToRemove.end());

        for (uint32_t idx : _pendingToRemove) {
            if (idx < _entities.size()) {
                on_removed(remove_entity(idx));
            }
        }
        _pendingToRemove.clear();
    }

private:
    Mask _mask;
    memory::Chunk::TypeInfo _typeInfo;
    stl::vector<memory::Chunk> _chunks;
    stl::vector<Entity> _entities;
    stl::vector<uint32_t> _pendingToRemove; // _entities indices
    memory::ChunkPool & _chunksPool;
};

}