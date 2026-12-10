#pragma once

#include "nexus/NxsDefine.h"

#include "sigslot/signal.hpp"

NXS_NAMESPACE
{
    template <typename... T>
    class NXS_API MessageBus
    {
    public:
        static MessageBus<T...>& Instance()
        {
            static MessageBus<T...> instance;
            return instance;
        }

        sigslot::signal<T...> eventDispatcher;
    };
}