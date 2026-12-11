#pragma once

#include "nexus/NxsDefine.h"
#include "nexus/container/HashMap.h"

#include "sigslot/signal.hpp"
#include <functional>

NXS_NAMESPACE
{
    /**
     * @brief A generic, type-safe publish-subscribe message bus keyed by @p TKey.
     *
     * Maps event keys of type @p TKey to `sigslot::signal<Args...>` instances, allowing decoupled
     * components to subscribe listeners and dispatch notifications with strongly-typed payloads.
     *
     * Each `(TKey, Args...)` specialization also provides a global singleton accessor via
     * `Instance()`, while still permitting standalone `MessageBus` instances where scoped lifetimes
     * are preferred.
     *
     * @tparam TKey Key type used to identify distinct event channels (e.g., `std::string_view`, enums, IDs).
     *              When using non-owning key types such as `std::string_view`, ensure key storage outlives the bus
     *              (or call `Clear()` before backing strings are destroyed).
     * @tparam Args Payload argument types forwarded to registered listeners when an event is dispatched.
     */
    template <typename TKey, typename... Args>
    class MessageBus
    {
    public:
        //! Signal type storing and invoking listeners for a single event key.
        using Event = sigslot::signal<Args...>;

        //! Callable type representing a subscribed event listener.
        using Listener = std::function<void(Args...)>;

        /**
         * @brief Constructs an empty MessageBus.
         */
        MessageBus() = default;

        /**
         * @brief Destroys the MessageBus and clears all registered event channels.
         */
        ~MessageBus()
        {
            // Non-owning keys must be explicitly cleared before destroying the map:
            // https://www.reddit.com/r/cpp_questions/comments/12ei0sj/how_does_stdunorderedmapclear_work_when_keys_do/
            Clear();
        }

        MessageBus(const MessageBus&) = delete;
        MessageBus& operator=(const MessageBus&) = delete;

        /**
         * @brief Returns the global singleton instance for this `(TKey, Args...)` specialization.
         * @return Reference to the static MessageBus instance.
         */
        static MessageBus<TKey, Args...>& Instance()
        {
            static MessageBus<TKey, Args...> instance;
            return instance;
        }

        /**
         * @brief Retrieves the signal associated with @p key, creating an empty channel if absent.
         * @param key Event key identifying the channel.
         * @return Reference to the `Event` signal for direct connection or inspection.
         */
        NODISCARD Event& GetEvent(const TKey& key)
        {
            return m_events[key];
        }

        /**
         * @brief Subscribes a listener callback to the event channel identified by @p key.
         * @param key Event key to subscribe to.
         * @param listener Callback invoked whenever @p key is dispatched.
         * @return A `sigslot::connection` handle that can be used to disconnect or scope the subscription.
         */
        NODISCARD sigslot::connection Register(const TKey& key, Listener listener)
        {
            return m_events[key].connect(std::move(listener));
        }

        /**
         * @brief Dispatches an event for @p key, invoking all connected listeners with @p args.
         *
         * Does nothing if no listeners/channel have been registered for @p key.
         *
         * @param key Event key identifying the channel to notify.
         * @param args Payload arguments passed to each connected listener.
         */
        void Dispatch(const TKey& key, Args... args)
        {
            if (auto it = m_events.find(key); it != m_events.end())
            {
                it->second(args...);
            }
        }

        /**
         * @brief Disconnects and removes all event channels and listeners from the bus.
         */
        void Clear()
        {
            m_events.clear();
        }

    private:
        //! Lookup table mapping event keys to their respective sigslot signals.
        HashMap<TKey, Event> m_events;
    };
}