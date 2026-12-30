/**************************************************************
 * @file queue.hpp
 * @brief A queue implementation written in standard c++11
 * suitable for both low-end microcontrollers all the way
 * to HPC machines. Lock-free for all scenarios.
 **************************************************************/

/**************************************************************
 * Copyright (c) 2023-2026 Djordje Nedic
 *
 * Permission is hereby granted, free of charge, to any person
 * obtaining a copy of this software and associated
 * documentation files (the "Software"), to deal in the Software
 * without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense,
 * and/or sell copies of the Software, and to permit persons to
 * whom the Software is furnished to do so, subject to the
 * following conditions:
 *
 * The above copyright notice and this permission notice shall
 * be included in all copies or substantial portions of the
 * Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY
 * KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE
 * WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR
 * PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
 * COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR
 * OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE
 * SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 *
 * This file is part of lockfree
 *
 * Author:          Djordje Nedic <nedic.djordje2@gmail.com>
 * Version:         v3.0.2
 **************************************************************/

/************************** INCLUDE ***************************/
#ifndef LOCKFREE_MPMC_QUEUE_HPP
#define LOCKFREE_MPMC_QUEUE_HPP

#if !defined(LOCKFREE_CACHE_COHERENT) || !defined(LOCKFREE_CACHELINE_LENGTH)
#error                                                                         \
    "lockfree requires LOCKFREE_CACHE_COHERENT and LOCKFREE_CACHELINE_LENGTH to be defined; use the CMake build or define them manually"
#endif

#include <atomic>
#include <cstddef>
#include <type_traits>

#if __cplusplus >= 201703L || (defined(_MSVC_LANG) && _MSVC_LANG >= 201703L)
#include <optional>
#endif

namespace lockfree {
namespace mpmc {
/*************************** TYPES ****************************/

template <typename T, size_t size> class Queue {
    static_assert(std::is_trivial<T>::value, "The type T must be trivial");
    static_assert(size > 2, "Buffer size must be bigger than 2");
    static_assert((size & (size - 1)) == 0, "Buffer size must be a power of 2");

    /********************** PUBLIC METHODS ************************/
  public:
    Queue();

    /**
     * @brief Adds an element into the queue.
     * @param[in] element
     * @retval Operation success
     */
    bool Push(const T &element);

    /**
     * @brief Removes an element from the queue.
     * @param[out] element
     * @retval Operation success
     */
    bool Pop(T &element);

#if __cplusplus >= 201703L || (defined(_MSVC_LANG) && _MSVC_LANG >= 201703L)
    /**
     * @brief Removes an element from the queue.
     * @retval Either the element or nothing
     */
    std::optional<T> Pop();
#endif

    /*********************** PRIVATE TYPES ************************/
  private:
    /* Each slot stores revolution_count * size + index in one atomic
     * value. Division by size gives the revolution, modulo gives the index. */
    class IndexQueue {
      public:
        enum class Initial { Full, Empty };
        explicit IndexQueue(Initial initial);
        void Push(size_t index);
        bool Pop(size_t &index);

      private:
        std::atomic_size_t _data[size];
        std::atomic_size_t _r_count; /**< Read monotonic counter */
#if LOCKFREE_CACHE_COHERENT
        unsigned char _read_padding[LOCKFREE_CACHELINE_LENGTH];
#endif
        std::atomic_size_t _w_count; /**< Write monotonic counter */
#if LOCKFREE_CACHE_COHERENT
        unsigned char _write_padding[LOCKFREE_CACHELINE_LENGTH];
#endif
    };

    /********************** PRIVATE MEMBERS ***********************/
  private:
    T _data[size]; /**< Data array */
    /* Each index is free, held by a push or pop, or ready to read. */
    IndexQueue _free_indices;
    IndexQueue _ready_indices;
};

} /* namespace mpmc */
} /* namespace lockfree */

/************************** INCLUDE ***************************/

/* Include the implementation */
#include "queue_impl.hpp"

#endif /* LOCKFREE_MPMC_QUEUE_HPP */
