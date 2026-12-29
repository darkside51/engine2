#pragma once

#include "commands.h"
#include "entity_id_source.h"
#include "meta.h"
#include "types.h"

#include "allocators/stack_allocator.h"
#include "stl/array.h"
#include "stl/vector.h"

#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <new>
#include <type_traits>
#include <utility>

namespace engine::ecs {

class CommandList {
    struct CommandsStack {
        inline static constexpr size_t kStackSize = 128u * 1024u; // 128Kb
        allocators::StackAllocator<kStackSize, false> stack{};
        uint32_t commandsCount = 0u;
    };

public:
    // forward iterator that walks all commands recorded in the list (across stacks)
    // commands are laid out with a fixed alignment, so the next one is always found
    // at align_up(cursor + size, kCommandAlignment).
    class const_iterator {
    public:
        using iterator_category = std::forward_iterator_tag;
        using value_type = Command;
        using difference_type = std::ptrdiff_t;
        using pointer = const Command *;
        using reference = const Command &;

        const_iterator() = default;

        reference operator*() const noexcept { return *reinterpret_cast<const Command *>(_cursor); }
        pointer operator->() const noexcept { return reinterpret_cast<const Command *>(_cursor); }

        const_iterator & operator++() noexcept {
            const auto * command = reinterpret_cast<const Command *>(_cursor);
            _cursor = align_ptr(_cursor + command->size, kCommandAlignment);
            if (--_remaining == 0u) {
                _skipToNextStack();
            }
            return *this;
        }

        const_iterator operator++(int) noexcept {
            const_iterator copy = *this;
            ++(*this);
            return copy;
        }

        bool operator==(const const_iterator & other) const noexcept {
            return _stackIndex == other._stackIndex && _cursor == other._cursor;
        }

        bool operator!=(const const_iterator & other) const noexcept { return !(*this == other); }

    private:
        friend class CommandList;

        const_iterator(const CommandList * list, size_t stackIndex, const std::byte * cursor, uint32_t remaining) noexcept
            : _list(list), _stackIndex(stackIndex), _cursor(cursor), _remaining(remaining) {}

        void _skipToNextStack() noexcept {
            for (size_t i = _stackIndex + 1u; i < _list->_commands.size(); ++i) {
                if (_list->_commands[i]->commandsCount > 0u) {
                    _stackIndex = i;
                    _cursor = _list->_commands[i]->stack.memory().data();
                    _remaining = _list->_commands[i]->commandsCount;
                    return;
                }
            }

            _stackIndex = _list->_commands.size();
            _cursor = nullptr;
            _remaining = 0u;
        }

        const CommandList * _list = nullptr;
        size_t _stackIndex = 0u;
        const std::byte * _cursor = nullptr;
        uint32_t _remaining = 0u;
    };

    CommandList(EntityIdSource & idSources) : _idSources(&idSources) {}
    ~CommandList();

    // destroys component objects stored in the setComponents payloads and resets
    // all stacks (the memory is reused). Call it after World::apply to release
    // resources held by non-trivially-destructible components
    void clear() noexcept;

    CommandList(const CommandList &) = delete;
    CommandList & operator=(const CommandList &) = delete;
    CommandList(CommandList &&) = delete;
    CommandList & operator=(CommandList &&) = delete;

    const_iterator begin() const noexcept {
        for (size_t i = 0u; i < _commands.size(); ++i) {
            if (_commands[i]->commandsCount > 0u) {
                return const_iterator(this, i, _commands[i]->stack.memory().data(), _commands[i]->commandsCount);
            }
        }
        return end();
    }

    const_iterator end() const noexcept {
        return const_iterator(this, _commands.size(), nullptr, 0u);
    }

    // allocates an id from the bound EntityIdSource and records a CreateEntityCommand
    // the returned entity can be used immediately in the following commands (e.g. setComponents)
    // the id source must be bound via the constructor
    Entity createEntity();
    void destroyEntity(Entity entity) noexcept;

    template <typename... Args>
    void setComponents(Entity e, Args &&... args) {
        constexpr size_t kCount = sizeof...(Args);
        if constexpr (kCount == 0u) {
            return;
        } else {
            constexpr bool kUnique = []() constexpr {
                constexpr TypeId ids[] = { typeId<std::remove_cvref_t<Args>>()... };
                for (size_t i = 0u; i < kCount; ++i) {
                    for (size_t j = i + 1u; j < kCount; ++j) {
                        if (ids[i] == ids[j]) {
                            return false;
                        }
                    }
                }
                return true;
            }();
            static_assert(kUnique, "duplicate component types in CommandList::setComponents");

            const Mask mask = Mask::from_types<std::remove_cvref_t<Args>...>();

            struct Item {
                TypeId id;
                const void * src;
            };
            stl::array<Item, kCount> items{
                Item{ typeId<std::remove_cvref_t<Args>>(), static_cast<const void *>(std::addressof(args)) }...
            };

            // keep the payload sorted by TypeId so World::apply can walk it in the
            // same order as it iterates the mask bits (ascending TypeId)
            for (size_t i = 1u; i < kCount; ++i) {
                const Item key = items[i];
                size_t j = i;
                while (j > 0u && items[j - 1u].id > key.id) {
                    items[j] = items[j - 1u];
                    --j;
                }
                items[j] = key;
            }

            size_t totalSize = sizeof(SetComponentsCommand);
            uint16_t payloadAlign = static_cast<uint16_t>(alignof(SetComponentsCommand));
            for (size_t i = 0u; i < kCount; ++i) {
                const auto & meta = TypeRegistry::info(items[i].id);
                totalSize = align_value(totalSize, meta.align);
                totalSize += meta.size;
                payloadAlign = meta.align > payloadAlign ? static_cast<uint16_t>(meta.align) : payloadAlign;
            }

            void * mem = allocate(totalSize, kCommandAlignment);
            auto * cmd = ::new (mem) SetComponentsCommand(e, mask, static_cast<uint32_t>(totalSize), payloadAlign);

            std::byte * dst = cmd->payload();
            for (size_t i = 0u; i < kCount; ++i) {
                const auto & meta = TypeRegistry::info(items[i].id);
                dst = align_ptr(dst, meta.align);
                meta.move_construct(dst, const_cast<void *>(items[i].src));
                dst += meta.size;
            }
        }
    }

    template <typename... Args>
    void removeComponents(Entity e) {
        const Mask mask = Mask::from_types<std::remove_cvref_t<Args>...>();
        if (mask.empty()) {
            return;
        }

        void * mem = allocate(sizeof(RemoveComponentsCommand), kCommandAlignment);
        ::new (mem) RemoveComponentsCommand(e, mask);
    }

    void destroyCommand(const Command & command) const noexcept;
    void clearCommands() noexcept;

private:
    CommandsStack & stackFor(size_t bytes);
    void * allocate(size_t bytes, size_t align);

    stl::vector<CommandsStack*> _commands{};
    EntityIdSource * _idSources = nullptr;
    Entity _block[EntityIdSource::kBlockSize];
    uint32_t _blockPos = 0u;
    uint32_t _blockLeft = 0u;
};

}
