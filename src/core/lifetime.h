#pragma once

#include <cstring>
#include <memory>
#include <new>
#include <type_traits>

namespace engine {

#if defined(__GNUC__) || defined(__clang__)
    #define MAY_ALIAS __attribute__((may_alias))
#else
    #define MAY_ALIAS
#endif

template<typename T>
using alias_type [[gnu::may_alias]] = T;

template<typename T>
struct MAY_ALIAS TypeWrapper {
    T value;
    operator T&() noexcept { return value; }
    operator const T&() const noexcept { return value; }
    T* operator->() noexcept { return &value; }
};

//typedef uint16_t MAY_ALIAS alias_uint16_t;

// alias example
// uint32_t x = 0x12345678;    
// Without `may_alias`, this would cause UB when compiled with `-O2`.
// alias_uint16_t* ptr = reinterpret_cast<alias_uint16_t*>(&x);
// ptr[0] = 0xFFFF;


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

}