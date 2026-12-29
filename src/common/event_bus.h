#pragma once

#include "type_id.h"
#include "stl/vector.h"

#include <cassert>
#include <type_traits>

namespace engine::common {

    struct IEventObserver {};

    template <typename T>
    class EventObserverImpl : public IEventObserver {
        using type = std::remove_cvref_t<T>;

    public:
        virtual void onEvent(const type & evt) = 0;
        virtual void onEvent(type && evt) = 0;
    };

    class Bus {
    public:
        Bus() : _observers{128u} {}

        template <typename T>
        void registerObserver(EventObserverImpl<T> & observer) {
            const auto typeIdx = typeIndex<T>();
            if (typeIdx >= _observers.size()) [[unlikely]] {
                _observers.resize(typeIdx + 1u);
            }
            _observers[typeIdx].emplace_back(&observer);
        }

        template <typename T>
        void unregisterObserver(EventObserverImpl<T> & observer) noexcept {
            const auto typeIdx = typeIndex<T>();
            if (typeIdx >= _observers.size()) [[unlikely]] {
                return;
            }

            std::erase(_observers[typeIdx], &observer);
        }

        template <typename T>
        void sendEvent(T && event) noexcept {
            const auto typeIdx = typeIndex<T>();
            if (typeIdx >= _observers.size()) [[unlikely]] {
                return;
            }

            using type = std::remove_cvref_t<T>;
            for (auto * observer : _observers[typeIdx]) {
                static_cast<EventObserverImpl<type>&>(*observer).onEvent(std::forward<T>(event));
            }
        }

    private:
        template <typename T>
        size_t typeIndex() const noexcept {
            using type = std::remove_cvref_t<T>;
            return rtti::UniqueTypeId<IEventObserver>::typeId<type>();
        }

        stl::vector<stl::vector<IEventObserver*>> _observers;
    };

}