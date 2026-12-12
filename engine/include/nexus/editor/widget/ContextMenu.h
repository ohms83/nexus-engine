#pragma once

#include "nexus/NxsDefine.h"
#include "nexus/container/Array.h"
#include "nexus/serialize/VariantData.h"

#include <functional>
#include <string>

NXS_NAMESPACE
{
    class ContextMenu
    {
    public:
        struct Item
        {
            using Handler = std::function<void(const std::string&, VariantData& data)>;

            std::string name;
            Handler handler;
            Array<Item> children;
        };

        explicit ContextMenu(const char* name);
        void Open();
        void Close();
        void Update();

        VariantData data;
        Array<Item> items;

        std::function<void(ContextMenu&)> onOpen;
        std::function<void(ContextMenu&)> onClose;
    private:
        enum class State
        {
            None,
            ToOpen,
            Open,
        };
        State m_state = State::None;
        std::string m_name;
    };
}
