#pragma once

#include "types.h"

#include <cstdint>

namespace engine::ecs {
    enum class CommandType : uint8_t {
        eUndefined = 0u,
        eCreateEntity = 1u,
        eDestroyEntity = 2u,
        eSetComponents = 3u,
        eRemoveComponents = 4u,
    };

    struct alignas(8) Command {
        uint16_t size = 0u;
        uint16_t align = 0u;
        CommandType type = CommandType::eUndefined;
        Command(CommandType type, uint16_t size, uint16_t align) : type(type), size(size), align(align) {}
    };

    struct CreateEntityCommand final : Command {
        Entity entity;
        CreateEntityCommand(const Entity & e) : 
            Command(CommandType::eCreateEntity, sizeof(CreateEntityCommand), alignof(CreateEntityCommand)), 
            entity(e) {}
    };

    struct DestroyEntityCommand final : Command {
        Entity entity;
        DestroyEntityCommand(const Entity & e) : 
            Command(CommandType::eDestroyEntity, sizeof(DestroyEntityCommand), alignof(DestroyEntityCommand)), 
            entity(e) {}
    };

}