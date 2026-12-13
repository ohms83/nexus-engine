#pragma once

#include "nexus/NxsDefine.h"

#include <concepts>
#include <type_traits>

NXS_NAMESPACE
{
    template<std::unsigned_integral T>
        requires (!std::same_as<std::remove_cv_t<T>, bool>)
    class TIdentifier
    {
    public:
        constexpr TIdentifier() = default;
        explicit constexpr TIdentifier(T value) : m_value(value) {}

        bool operator == (const TIdentifier& rhs) const = default;
        bool operator < (const TIdentifier& rhs) const { return m_value < rhs.m_value; }
        bool operator > (const TIdentifier& rhs) const { return m_value > rhs.m_value; }

        TIdentifier& operator = (T value) {
            m_value = value;
            return *this;
        }
        operator T() const { return m_value; }

        void Invalidate() {
            m_value = NXS_INVALID_ID;
        }
        bool IsValid() const {
            return m_value != NXS_INVALID_ID;
        }
        constexpr T Value() const { return m_value; }
    
    private:
        T m_value = NXS_INVALID_ID;
    };

    using Identifier = TIdentifier<uint32_t>;
    using Identifier64 = TIdentifier<uint64_t>;
}

namespace std
{
    template<std::unsigned_integral T>
        requires (!std::same_as<std::remove_cv_t<T>, bool>)
    struct hash<nxs::TIdentifier<T>>
    {
        size_t operator()(const nxs::TIdentifier<T>& identifier) const noexcept
        {
            return std::hash<T>{}(identifier.Value());
        }
    };
}