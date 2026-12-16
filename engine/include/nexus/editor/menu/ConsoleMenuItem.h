#pragma once

#include "WidgetMenuItem.h"
#include "nexus/editor/widget/ConsoleWidget.h"

NXS_NAMESPACE
{
    class ConsoleMenuItem : public WidgetMenuItem
    {
    public:
        NXS_INHERIT(WidgetMenuItem);

        ConsoleMenuItem(
            uint32_t group,
            const std::string& name,
            const std::string& desc,
            const std::string& shortcut,
            Ref<ConsoleWidget> widget,
            IWidgetOwner& owner,
            class LogDispatcher& logger);
    };
}