#pragma once

#include "nexus/NxsDefine.h"
#include "mimalloc.h"

#include <unordered_set>

NXS_NAMESPACE
{
    template<typename T>
    class HashSet : public std::unordered_set<T, std::hash<T>, std::equal_to<T>, mi_stl_allocator<T>>
    {
    public:
        using Base = std::unordered_set<T, std::hash<T>, std::equal_to<T>, mi_stl_allocator<T>>;
        using Base::Base;

        HashSet() = default;
        HashSet(std::initializer_list<typename Base::value_type> init)
            : Base(init)
        {
        }
    };
};