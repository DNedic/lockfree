/**************************************************************
 * @file queue_impl.hpp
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
 * Version:         v3.0.1
 **************************************************************/

namespace lockfree {
namespace mpmc {
/********************** PUBLIC METHODS ************************/

template <typename T, size_t size>
Queue<T, size>::Queue()
    : _free_indices(IndexQueue::Initial::Full),
      _ready_indices(IndexQueue::Initial::Empty) {}

template <typename T, size_t size> bool Queue<T, size>::Push(const T &element) {
    size_t index;
    if (!_free_indices.Pop(index)) {
        return false;
    }

    _data[index] = element;
    _ready_indices.Push(index);
    return true;
}

template <typename T, size_t size> bool Queue<T, size>::Pop(T &element) {
    size_t index;
    if (!_ready_indices.Pop(index)) {
        return false;
    }

    element = _data[index];
    _free_indices.Push(index);
    return true;
}

/********************* std::optional API **********************/
#if __cplusplus >= 201703L || (defined(_MSVC_LANG) && _MSVC_LANG >= 201703L)
template <typename T, size_t size> std::optional<T> Queue<T, size>::Pop() {
    T element;
    bool result = Pop(element);

    if (result) {
        return element;
    } else {
        return {};
    }
}
#endif

/********************** PRIVATE METHODS ***********************/

template <typename T, size_t size>
Queue<T, size>::IndexQueue::IndexQueue(Initial initial)
    : _r_count(initial == Initial::Full ? 0U : size), _w_count(size) {
    /* Both queues start with indices 0..size-1. The empty queue has
     * already read them all. */
    for (size_t i = 0; i < size; ++i) {
        std::atomic_init(&_data[i], i);
    }
}

template <typename T, size_t size>
void Queue<T, size>::IndexQueue::Push(const size_t index) {
    /* Owning an index guarantees space in the destination queue. */
    while (true) {
        size_t w_count = _w_count.load(std::memory_order_acquire);
        std::atomic_size_t &slot = _data[w_count % size];
        size_t value = slot.load(std::memory_order_acquire);
        const size_t revolution_count = w_count / size;
        const size_t slot_revolution = value / size;

        if (slot_revolution == revolution_count) {
            /* Another producer published here but hasn't advanced yet. */
            _w_count.compare_exchange_strong(w_count, w_count + 1U,
                                             std::memory_order_acq_rel);
            continue;
        }

        /* Step back one revolution before dividing so the count wraps
         * over the full range of size_t. */
        const size_t previous_count = w_count - size;
        if (slot_revolution != previous_count / size) {
            continue; /* Stale write counter */
        }

        /* Publish the index and its revolution in one operation. */
        const size_t next = revolution_count * size + index;
        if (slot.compare_exchange_strong(value, next,
                                         std::memory_order_acq_rel)) {
            /* Another thread may have already advanced the write count. */
            _w_count.compare_exchange_strong(w_count, w_count + 1U,
                                             std::memory_order_acq_rel);
            return;
        }
    }
}

template <typename T, size_t size>
bool Queue<T, size>::IndexQueue::Pop(size_t &index) {
    while (true) {
        size_t r_count = _r_count.load(std::memory_order_acquire);
        const size_t value =
            _data[r_count % size].load(std::memory_order_acquire);
        const size_t slot_revolution = value / size;

        /* Let the read count wrap before dividing by size. */
        const size_t previous_count = r_count - size;
        if (slot_revolution == previous_count / size) {
            return false; /* Nothing published this revolution. */
        }
        if (slot_revolution != r_count / size) {
            continue; /* Stale read counter */
        }

        /* Finish a paused push before advancing the read counter. */
        size_t w_count = _w_count.load(std::memory_order_acquire);
        if (w_count == r_count) {
            _w_count.compare_exchange_strong(w_count, w_count + 1U,
                                             std::memory_order_acq_rel);
        }

        /* Update the read counter. */
        if (_r_count.compare_exchange_strong(r_count, r_count + 1U,
                                             std::memory_order_acq_rel)) {
            /* The slot can already be reused. Read from our local copy. */
            index = value % size;
            return true;
        }
    }
}

} /* namespace mpmc */
} /* namespace lockfree */
