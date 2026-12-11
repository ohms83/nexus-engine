#pragma once

#include "nexus/NxsDefine.h"
#include "mimalloc.h"

#include <set>

NXS_NAMESPACE
{
    template<typename T>
    class Set: public std::set<T, std::less<T>, mi_stl_allocator<T>>
    {
    public:
        using Base = std::set<T, std::less<T>, mi_stl_allocator<T>>;
        using Base::Base;

        Set() = default;
        Set(std::initializer_list<typename Base::value_type> init)
            : Base(init)
        {
        }
    };
};