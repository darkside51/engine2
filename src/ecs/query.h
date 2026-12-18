#pragma once

#include "mask.h"
#include "types.h"
#include "stl/vector.h"

#include <cstdint>
#include <utility>

namespace engine::ecs {
    
class Archetype;

struct Query {
    Mask required;
    Mask excluded;
    stl::vector<Archetype*> matched;
    uint32_t scanned = 0u;
};

class Queries {
    // or use unordered_map?
    inline static uint32_t nextQuerySlot() noexcept { static uint32_t n = 0u; return n++; }
    template <typename... Ts> inline static const uint32_t kQuerySlot = nextQuerySlot();
    // or use unordered_map?

public:
    template <typename... Ts>
    std::pair<Query &, bool> get_or_create() { 
        // be careful: emplace_back can invalidate other references!
        // must be called only from World::query!
        const uint32_t qSlot = kQuerySlot<Ts...>;
        if (qSlot >= _queries.size()) {
            return {_queries.emplace_back(), true};
        }

        return {_queries[qSlot], false};
    }

private:
    stl::vector<Query> _queries;
};

}