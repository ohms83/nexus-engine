#pragma once

#include "nexus/NxsDefine.h"

NXS_NAMESPACE
{
    class Identifier
    {
    public:
        constexpr Identifier() = default;
        explicit constexpr Identifier(uint32_t value) : m_value(value) {}

        bool operator == (const Identifier& rhs) const = default;
        bool operator < (const Identifier& rhs) const { return m_value < rhs.m_value; }
        bool operator > (const Identifier& rhs) const { return m_value > rhs.m_value; }

        Identifier& operator = (uint32_t value) {
            m_value = value;
            return *this;
        }
        operator uint32_t() const { return m_value; }

        void Invalidate() {
            m_value = NXS_INVALID_ID;
        }
        bool IsValid() const {
            return m_value != NXS_INVALID_ID;
        }
        constexpr uint32_t Value() const { return m_value; }
    
    private:
        uint32_t m_value = NXS_INVALID_ID;
    };
}

namespace std
{
    template<>
    struct hash<nxs::Identifier>
    {
        size_t operator()(const nxs::Identifier& identifier) const noexcept
        {
            return std::hash<uint32_t>{}(identifier.Value());
        }
    };
}