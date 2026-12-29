#include "command_list.h"

#include <cassert>

namespace engine::ecs {

CommandList::~CommandList() {
    clear();

    for (CommandsStack * stack : _commands) {
        delete stack;
    }
    _commands.clear();
}

Entity CommandList::createEntity() {
    if (_blockLeft == 0u) {
        _idSources->refill(_block, EntityIdSource::kBlockSize);
        _blockPos = 0u;
        _blockLeft = EntityIdSource::kBlockSize;
    }
    --_blockLeft;
    const Entity entity = _block[_blockPos++];

    void * mem = allocate(sizeof(CreateEntityCommand), kCommandAlignment);
    ::new (mem) CreateEntityCommand(entity);
    return entity;
}

void CommandList::destroyEntity(Entity entity) noexcept {
    void * mem = allocate(sizeof(DestroyEntityCommand), kCommandAlignment);
    ::new (mem) DestroyEntityCommand(entity);
}

void CommandList::clear() noexcept {
    // destroy component objects that live in the setComponents payloads
    for (const Command & command : *this) {
        destroyCommand(command);
    }

    // reset stacks so their memory can be reused
    clearCommands();
}

void CommandList::clearCommands() noexcept {
    for (CommandsStack * stack : _commands) {
        stack->stack->clear();
        stack->commandsCount = 0u;
    }
}

void CommandList::destroyCommand(const Command & command) const noexcept {
    if (command.type != CommandType::eSetComponents) {
        return;
    }

    const auto & setCommand = static_cast<const SetComponentsCommand &>(command);
    const std::byte * src = setCommand.payload();
    for (TypeId id = 0u; id < kMaxComponents; ++id) {
        if (!setCommand.mask.check(id)) {
            continue;
        }

        const auto & meta = TypeRegistry::info(id);
        src = align_ptr(src, meta.align);
        if (!meta.trivially_destructible) {
            meta.destroy(const_cast<std::byte *>(src));
        }
        src += meta.size;
    }
}

CommandList::CommandsStack & CommandList::stackFor(size_t bytes) {
    if (_commands.empty() || _commands.back()->stack->freeBytesCount() < bytes) {
        _commands.push_back(new CommandsStack());
    }
    return *_commands.back();
}

void * CommandList::allocate(size_t bytes, size_t align) {
    // allocAligned can additionally consume up to align - 1 bytes for padding
    CommandsStack & stack = stackFor(bytes + align);
    ++stack.commandsCount;
    return stack.stack->allocAligned(bytes, align);
}

}
