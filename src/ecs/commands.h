#pragma once

#include "common/align.h"
#include "mask.h"
#include "types.h"

#include <cstddef>
#include <cstdint>

namespace engine::ecs {
    enum class CommandType : uint8_t {
        eUndefined = 0u,
        eCreateEntity = 1u,
        eDestroyEntity = 2u,
        eSetComponents = 3u,
        eRemoveComponents = 4u,
    };

    // every command is placed in the command buffer aligned to this value
    // a single fixed alignment makes the buffer linearly walkable in
    // world::apply: the next command always starts at align_up(prev + size)
    inline constexpr size_t kCommandAlignment = alignof(std::max_align_t);

    struct alignas(8) Command {
        uint16_t size = 0u;  // total size of the command, payload included
        uint16_t align = 0u; // alignment required by the payload
        CommandType type = CommandType::eUndefined;
        Command(CommandType type, uint16_t size, uint16_t align) : type(type), size(size), align(align) {}
    };

    struct CreateEntityCommand final : Command {
        Entity entity;
        CreateEntityCommand(const Entity & e) : 
            Command(CommandType::eCreateEntity, static_cast<uint16_t>(sizeof(CreateEntityCommand)), static_cast<uint16_t>(alignof(CreateEntityCommand))), 
            entity(e) {}
    };

    struct DestroyEntityCommand final : Command {
        Entity entity;
        DestroyEntityCommand(const Entity & e) : 
            Command(CommandType::eDestroyEntity, static_cast<uint16_t>(sizeof(DestroyEntityCommand)), static_cast<uint16_t>(alignof(DestroyEntityCommand))), 
            entity(e) {}
    };

    // SetComponentsCommand: a header followed by a packed component payload
    // the payload is laid out in ascending TypeId order (the same order in which
    // world::apply walks the mask bits); each value is aligned to its own alignof
    struct SetComponentsCommand final : Command {
        Entity entity;
        Mask mask; // components being set

        SetComponentsCommand(const Entity & e, const Mask & m, uint16_t totalSize, uint16_t payloadAlign) :
            Command(CommandType::eSetComponents, totalSize, payloadAlign),
            entity(e), mask(m) {}

        std::byte * payload() noexcept { return reinterpret_cast<std::byte *>(this) + sizeof(SetComponentsCommand); }
        const std::byte * payload() const noexcept { return reinterpret_cast<const std::byte *>(this) + sizeof(SetComponentsCommand); }
    };

    struct RemoveComponentsCommand final : Command {
        Entity entity;
        Mask mask; // components being removed

        RemoveComponentsCommand(const Entity & e, const Mask & m) :
            Command(CommandType::eRemoveComponents, static_cast<uint16_t>(sizeof(RemoveComponentsCommand)), static_cast<uint16_t>(alignof(RemoveComponentsCommand))),
            entity(e), mask(m) {}
    };

}
