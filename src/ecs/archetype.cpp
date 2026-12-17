#include "archetype.h"
#include "global.h"


namespace engine::ecs {

Archetype::~Archetype() {
    for (auto & c: _chunks) {
        _chunksPool.returnChunk(c);
    }
    _chunks.clear();
}

uint32_t Archetype::add_entity(Entity entity) {
    if (_typeInfo.capacity == 0u) {
        return 0xff'ff'ff'ffu;
    }

    auto const result = _entities.size();
    if (_chunks.empty() || _chunks.back().full()) {
        _chunks.emplace_back(_chunksPool.getChunk(_typeInfo));
    }
    _chunks.back().enlarge(); // ??
    _entities.push_back(entity);
    return result;
}

Archetype::RemoveOp Archetype::remove_entity(uint32_t idx) noexcept {
    if (_entities.empty() || idx >= _entities.size()) {
        return {};
    }

    const uint32_t last = _entities.size() - 1u;
    const auto dst = entity_place(idx);
    const auto src = entity_place(last);

    Archetype::RemoveOp result {
        .removed = _entities[idx]
    };

    if (idx != last) {
        _chunks[dst.chunkIdx].move_into(dst.idx, _chunks[src.chunkIdx], src.idx, false);
        _entities[idx] = _entities[last];

        result.updated = _entities[idx];
        result.idx = idx;
    }

    _chunks[src.chunkIdx].pop_back();
    _entities.pop_back();

    // clean up empty trailing chunks (invariant: only the last one can be empty)
    while (_chunks.size() > 1u && _chunks.back().empty()) {
        _chunksPool.returnChunk(_chunks.back());
        _chunks.pop_back();
    }
    return result;
}

}