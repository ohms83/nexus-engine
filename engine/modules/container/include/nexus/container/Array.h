#pragma once

#include "nexus/NxsDefine.h"
#include "mimalloc.h"

#include <algorithm>
#include <concepts>
#include <ranges>
#include <type_traits>
#include <vector>
#include <array>
#include <stdexcept>
#include <utility>

NXS_NAMESPACE
{
    template <typename T>
    class Array : public std::vector<T, mi_stl_allocator<T>>
    {
    public:
        using Base = std::vector<T, mi_stl_allocator<T>>;
        using Base::Base;

        Array() = default;
        Array(std::initializer_list<T> init)
            : Base(init, mi_stl_allocator<T>())
        {
        }
    };

    template <typename T, typename Range>
        requires std::ranges::input_range<Range> &&
                 (!std::same_as<std::remove_cvref_t<Range>, Array<T>>)
    bool operator==(const Array<T>& lhs, const Range& rhs)
    {
        return std::ranges::equal(lhs, rhs);
    }

    template <typename Range, typename T>
        requires std::ranges::input_range<Range> &&
                 (!std::same_as<std::remove_cvref_t<Range>, Array<T>>)
    bool operator==(const Range& lhs, const Array<T>& rhs)
    {
        return std::ranges::equal(lhs, rhs);
    }

    /**
     * Fixed-capacity circular buffer. Values are retained in insertion order;
     * pushing into a full buffer replaces its oldest value.
     *
     * Indexing addresses active values from oldest to newest. Top() and Pop()
     * address the newest value.
     */
    template<typename T, size_t _Size>
    class CircularArray
    {
        static_assert(_Size > 0, "CircularArray capacity must be greater than zero.");

    public:
        /**
         * Returns the active value at @p index, counted from the oldest value.
         * Throws std::out_of_range when @p index is not less than Size().
         */
        T& operator[](size_t index)
        {
            return At(index);
        }

        /** @copydoc operator[](size_t) */
        const T& operator[](size_t index) const
        {
            return At(index);
        }

        /** Adds a value, replacing the oldest value if the buffer is full. */
        MAYBE_UNUSED size_t Push(const T& value)
        {
            return Emplace(value);
        }

        /** Adds a value by moving it into the buffer. */
        MAYBE_UNUSED size_t Push(T&& value)
        {
            return Emplace(std::move(value));
        }

        /**
         * Constructs and adds a value, replacing the oldest value if full.
         * @return The number of active values after insertion.
         */
        template<typename... Args>
        MAYBE_UNUSED size_t Emplace(Args&&... args)
        {
            m_buffer[m_top] = T(std::forward<Args>(args)...);
            m_top = (m_top + 1) % _Size;
            if (m_num < _Size) ++m_num;
            return m_num;
        }

        /** Returns the oldest active value. */
        T& Front()
        {
            if (Empty()) throw std::out_of_range("CircularArray is empty.");
            return m_buffer[OldestIndex()];
        }

        /** @copydoc Front() */
        const T& Front() const
        {
            if (Empty()) throw std::out_of_range("CircularArray is empty.");
            return m_buffer[OldestIndex()];
        }

        /** Returns the newest active value. */
        T& Top()
        {
            if (Empty()) throw std::out_of_range("CircularArray is empty.");
            return m_buffer[PrevIndex(m_top)];
        }

        /** @copydoc Top() */
        const T& Top() const
        {
            if (Empty()) throw std::out_of_range("CircularArray is empty.");
            return m_buffer[PrevIndex(m_top)];
        }

        /** Returns the second-newest active value. */
        T& Prev()
        {
            if (m_num < 2) throw std::out_of_range("CircularArray has fewer than two values.");
            return m_buffer[PrevIndex(PrevIndex(m_top))];
        }

        /** @copydoc Prev() */
        const T& Prev() const
        {
            if (m_num < 2) throw std::out_of_range("CircularArray has fewer than two values.");
            return m_buffer[PrevIndex(PrevIndex(m_top))];
        }

        /**
         * Removes and returns the newest active value.
         * Throws std::out_of_range if the buffer is empty.
         */
        T Pop()
        {
            if (Empty()) throw std::out_of_range("CircularArray is empty.");
            m_top = PrevIndex(m_top);
            --m_num;
            return std::move(m_buffer[m_top]);
        }

        /**
         * Removes and returns the oldest active value.
         * Throws std::out_of_range if the buffer is empty.
         */
        T PopFront()
        {
            if (Empty()) throw std::out_of_range("CircularArray is empty.");
            T value = std::move(m_buffer[OldestIndex()]);
            --m_num;
            return value;
        }

        /** Returns whether the buffer contains no active values. */
        bool Empty() const
        {
            return m_num == 0;
        }

        /** Returns whether the buffer is at capacity. */
        bool Full() const
        {
            return m_num == _Size;
        }

        /** Removes all active values. */
        void Clear()
        {
            m_top = 0;
            m_num = 0;
        }

        /** Returns the number of active values. */
        size_t Size() const
        {
            return m_num;
        }

        /** Returns the fixed capacity of the buffer. */
        size_t Capacity() const
        {
            return _Size;
        }

        /**
         * Returns the active value at @p index, counted from the oldest value.
         * Throws std::out_of_range when @p index is not less than Size().
         */
        T& At(size_t index)
        {
            if (index >= m_num) throw std::out_of_range("CircularArray index is out of range.");
            return m_buffer[(OldestIndex() + index) % _Size];
        }

        /** @copydoc At(size_t) */
        const T& At(size_t index) const
        {
            if (index >= m_num) throw std::out_of_range("CircularArray index is out of range.");
            return m_buffer[(OldestIndex() + index) % _Size];
        }

        size_t PrevIndex(size_t index) const
        {
            auto prev = (index + _Size - 1) % _Size;
            return prev;
        }

    private:
        size_t OldestIndex() const
        {
            return (m_top + _Size - m_num) % _Size;
        }

        std::array<T, _Size> m_buffer{};
        size_t m_top = 0;
        size_t m_num = 0;
    };
}
