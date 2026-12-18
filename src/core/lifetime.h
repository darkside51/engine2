#pragma once

#include <cstring>
#include <memory>
#include <new>
#include <type_traits>

namespace engine {

template<typename T>
T* start_lifetime_as_impl(void* p) noexcept {
#if defined(__cpp_lib_start_lifetime_as) && __cpp_lib_start_lifetime_as >= 202207L
    return std::start_lifetime_as<T>(p);
#else
    static_assert(std::is_trivially_copyable_v<T>, "T must be trivially copyable");
    // Copying a single element onto itself implicitly creates an object in raw memory (P0593R6)
    return std::launder(reinterpret_cast<T*>(std::memmove(p, p, sizeof(T))));
#endif
}

template<typename T>
const T* start_lifetime_as_impl(const void* p) noexcept {
#if defined(__cpp_lib_start_lifetime_as) && __cpp_lib_start_lifetime_as >= 202207L
    return std::start_lifetime_as<T>(p);
#else
    static_assert(std::is_trivially_copyable_v<T>, "T must be trivially copyable");
    // You cannot call memmove on a const buffer; however, in C++20/23,
    // you can use placement new over raw memory—provided it does not result in undefined behavior (UB)—
    // or remove the const qualifier, but only if the original buffer was not declared as const. 
    // As a safe fallback for reading, std::bit_cast or memcpy are often used;
    // but if you specifically need a pointer to the existing bytes:
    return std::launder(reinterpret_cast<const T*>(p));
#endif
}

template<typename T>
T* start_lifetime_as_array_impl(void * p, size_t n) noexcept {
#if defined(__cpp_lib_start_lifetime_as) && __cpp_lib_start_lifetime_as >= 202207L
    // use C++23
    return std::start_lifetime_as_array<T>(p, n);
#else
    // fallback for C++17 / C++20 and compillers without support P2590R2
    static_assert(std::is_trivially_copyable_v<T>, "T must be trivially copyable");
    if (n == 0) {
        return reinterpret_cast<T*>(p);
    }
    return std::launder(reinterpret_cast<T*>(std::memmove(p, p, sizeof(T) * n)));
#endif
}

// const view: the memory is const-qualified, so we cannot (and must not) start a
// new object's lifetime here. Either the objects already exist (see
// Chunk::objects_array_of) or the bytes are only observed; just re-bind the
// pointer to the const-qualified element type.
template<typename T>
const T* start_lifetime_as_array_impl(const void * p, size_t) noexcept {
    return std::launder(reinterpret_cast<const T*>(p));
}

}