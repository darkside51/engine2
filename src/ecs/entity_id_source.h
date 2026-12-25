#pragma once

#include "types.h"
#include "stl/vector.h"

#include <atomic>
#include <cstdint>
#include <mutex>

namespace engine::ecs {

class EntityIdSource {
public:
    static constexpr uint32_t kBlockSize = 64u;

    void refill(Entity * out, uint32_t n) noexcept {
        uint32_t got = 0u;
        {
            std::lock_guard lk{_mutex};
            while (got < n && !_free.empty()) { // reuse generation already inc
                out[got++] = _free.back();
                _free.pop_back();
            }
        }

        if (got < n) { // new
            const uint32_t need = n - got;
            const uint32_t base = _nextIndex.fetch_add(need, std::memory_order_relaxed);
            for (uint32_t i = 0u; i < need; ++i) out[got + i] = Entity{ base + i, 0u };
        }
    }

    Entity alloc_one() noexcept {
        {
            std::lock_guard lk{_mutex};
            if (!_free.empty()) { auto e = _free.back(); _free.pop_back(); return e; }
        }

        return Entity{ _nextIndex.fetch_add(1u, std::memory_order_relaxed), 0u };
    }

    void recycle(Entity freed) noexcept { // freed.generation already inc
        std::lock_guard lk{_mutex};
        _free.push_back(freed);
    }

    Entity alloc_one_no_lock() noexcept {
        if (!_free.empty()) { auto e = _free.back(); _free.pop_back(); return e; }
        return Entity{ _nextIndex.fetch_add(1u, std::memory_order_relaxed), 0u };
    }

    void recycle_batch_no_lock(const Entity * e, size_t n) noexcept { // must be called from world::flush only!
        _free.insert(_free.end(), e, e + n);
    }

private:
    std::atomic<uint32_t> _nextIndex{0u};
    stl::vector<Entity> _free; // generation +1
    std::mutex _mutex;
};
}