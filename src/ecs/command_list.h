#pragma once

#include "types.h"
#include "allocators/stack_allocator.h"
#include "stl/vector.h"

namespace engine::ecs {

class CommandList {
public:
    Entity createEntity();

private:
    struct CommandsStack {
        inline static constexpr size_t kStackSize = 128u * 1024u; // 128Kb
        allocators::StackAllocator<kStackSize, false> stack{};
        uint32_t commandsCount = 0u;
    };
    
    stl::vector<CommandsStack*> _commands{};
};

}