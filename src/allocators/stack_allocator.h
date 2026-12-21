#pragma once

#include "core/system.h"
#include "stl/array.h"
#include "stl/span.h"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <new>
#include <utility>

namespace allocators {
    constexpr auto kStackMemoryAlign = std::max(kCachelineSize, static_cast<uint32_t>(alignof(std::max_align_t)));

    template<size_t sizeInBytes, bool top_down = true>
    class StackAllocatorImpl final {
    public:
        explicit StackAllocatorImpl(engine::stl::span<std::byte> memory) : _memory(memory) { clear(); }

        StackAllocatorImpl(StackAllocatorImpl &&allocator) = delete;
        StackAllocatorImpl(const StackAllocatorImpl &allocator) = delete;
        StackAllocatorImpl & operator=(StackAllocatorImpl &&allocator) = delete;
        StackAllocatorImpl & operator=(const StackAllocatorImpl &allocator) = delete;

        // low-level allocation, packed tightly without alignment
        // use allocAligned/create if an aligned pointer is required
        void * alloc(size_t bytes) noexcept {
            if constexpr (top_down) {
                assert(_head >= bytes);
                _head -= bytes;
                return &_memory[_head];
            } else {
                void *result = &_memory[_head];
                _head += bytes;
                assert(_head <= _memory.size());
                return result;
            }
        }

        // allocates 'bytes' bytes such that the START of the block is aligned to 'align'
        // the alignment is applied to the stack pointer itself (_head), ensuring that
        // all subsequent allocations remain aligned; the underlying buffer can have
        // any initial alignment, as we work with absolute addresses
        void *allocAligned(size_t bytes, size_t align) noexcept {
            assert(isPow2(align));
            const uintptr_t base = reinterpret_cast<uintptr_t>(_memory.data());

            if constexpr (top_down) {
                assert(bytes <= _head);
                // upper boundary of the free area
                const uintptr_t top = base + _head;
                // round the START of the block down: this ensures the block will fit,
                // and its first byte will be a multiple of align
                const uintptr_t start = alignedDown(top - bytes, align);
                assert(start >= base && start + bytes <= top);
                _head = static_cast<size_t>(start - base);
                return reinterpret_cast<void *>(start);
            } else {
                // bottom boundary of the free area
                const uintptr_t bottom = base + _head;
                // round the beginning of the block up to the nearest aligned address
                const uintptr_t start = alignedUp(bottom, align);
                assert(start + bytes <= base + _memory.size());
                _head = static_cast<size_t>(start - base) + bytes;
                return reinterpret_cast<void *>(start);
            }
        }

        // creates an object of type T with an alignment appropriate for its type (alignof(T)).
        template <typename T, typename...Args>
        T * create(Args &&... args) {
            void * mem = allocAligned(sizeof(T), alignof(T));
            return ::new(mem) T(std::forward<Args>(args)...);
        }

        // creates an object of type T with an explicitly specified alignment (>= alignof(T)).
        template <typename T, typename...Args>
        T * createAligned(size_t align, Args&&... args) {
            void * mem = allocAligned(sizeof(T), align);
            return ::new(mem) T(std::forward<Args>(args)...);
        }

        template <typename T>
        inline void destroy(T * ptr) const noexcept {
            assert(ptr >= reinterpret_cast<T*>(&_memory[0u]) && ptr <= reinterpret_cast<T*>(&_memory[_memory.size() - 1u]));
            ptr->~T();
        }

        inline void free(size_t marker) noexcept {
            if constexpr (top_down) {
                assert(marker <= _memory.size());
            }
            _head = marker;
        }

        inline void clear() noexcept {
            if constexpr (top_down) {
                _head = _memory.size();
            } else {
                _head = 0u;
            }
        }

        inline bool empty() const noexcept {
            if constexpr (top_down) {
                return _head == _memory.size();
            } else {
                return _head == 0u;
            }
        }

        [[nodiscard]] inline size_t head() const noexcept { return _head; }

        [[nodiscard]] inline size_t freeBytesCount() const noexcept {
            if constexpr (top_down) {
                return _head;
            } else {
                return _memory.size() - _head;
            }
        }

        inline void * extractPointer(void * mptr, size_t align) const noexcept {
            assert(isPow2(align));
            return reinterpret_cast<void*>(alignedUp(reinterpret_cast<uintptr_t>(mptr), align));
        }

    private:
        [[nodiscard]] static constexpr bool isPow2(size_t value) noexcept {
            return value != 0u && (value & (value - 1u)) == 0u;
        }

        [[nodiscard]] static inline uintptr_t alignedUp(uintptr_t ptr, size_t align) noexcept {
            return (ptr + static_cast<uintptr_t>(align - 1u)) & ~static_cast<uintptr_t>(align - 1u);
        }

        [[nodiscard]] static inline uintptr_t alignedDown(uintptr_t ptr, size_t align) noexcept {
            return ptr & ~static_cast<uintptr_t>(align - 1u);
        }

        engine::stl::span<std::byte> _memory;
        size_t _head = 0u;
    };

    template<size_t sizeInBytes, bool top_down = true>
    class StackAllocator final {
        using type = StackAllocatorImpl<sizeInBytes, top_down>;
    public:
        StackAllocator() : _stack(_memory) {}
        inline type & stack() noexcept { return _stack; }
        inline type * operator->() noexcept { return &_stack; }

        inline engine::stl::span<const std::byte> memory() const noexcept { return _memory; }
        inline engine::stl::span<std::byte> memory() noexcept { return _memory; }

    private:
        alignas(kStackMemoryAlign) engine::stl::array<std::byte, sizeInBytes> _memory;
        type _stack;
    };

    template<size_t sizeInBytes>
    class DualStackAllocator final {
        using top_stack_type = StackAllocatorImpl<sizeInBytes / 2u, true>;
        using bottom_stack_type = StackAllocatorImpl<sizeInBytes - sizeInBytes / 2u, false>;
    public:
        DualStackAllocator() : _topStack(engine::stl::span<std::byte>{_memory.begin() + sizeInBytes / 2u, _memory.end()}),
                               _bottomStack(_memory) {}

        inline top_stack_type & top() noexcept { return _topStack; }
        inline bottom_stack_type & bottom() noexcept { return _bottomStack; }

    private:
        alignas(kStackMemoryAlign) engine::stl::array<std::byte, sizeInBytes> _memory;
        top_stack_type _topStack;
        bottom_stack_type _bottomStack;
    };

    template<size_t sizeInBytes, bool top_down = true>
    class StackScope {
        using type = StackAllocatorImpl<sizeInBytes, top_down>;
    public:
        explicit StackScope(type & stack) : _stack(stack), _marker(stack.head()) {}
        ~StackScope() { _stack.free(_marker); }

        StackScope(StackScope && allocator) = delete;
        StackScope(const StackScope & allocator) = delete;
        StackScope & operator=(StackScope && allocator) = delete;
        StackScope & operator=(const StackScope & allocator) = delete;

    private:
        size_t _marker;
        type & _stack;
    };
}