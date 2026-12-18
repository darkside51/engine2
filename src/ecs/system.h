#pragma once

#include "mask.h"
#include "common/time.h"

namespace engine::ecs {

class World;

class System {
public:
    System(const Mask & reads, const Mask & writes) :
        _reads(reads),
        _writes(writes) 
    {}

    virtual ~System() = default;
    virtual void update(World & world, time::ExecutionTimePoint now, float dt) = 0;

    const Mask & reads() const noexcept { return _reads; }
    const Mask & writes() const noexcept { return _writes; }

private:
    Mask _reads = {};
    Mask _writes = {};
};

}