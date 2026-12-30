#include <barrier>
#include <cstdint>
#include <math.h>
#include <thread>

#include <catch2/catch_test_macros.hpp>

#include "lockfree.hpp"

TEST_CASE("mpmc::Queue - Write to empty and read back",
          "[mpmc_q_write_empty]") {
    lockfree::mpmc::Queue<int16_t, 32> queue;

    bool const push_success = queue.Push(-1024);
    REQUIRE(push_success);

    int16_t read = 0;
    bool const pop_success = queue.Pop(read);
    REQUIRE(read == -1024);
    REQUIRE(pop_success);
}

TEST_CASE("mpmc::Queue - Read empty", "[mpmc_q_read_empty]") {
    lockfree::mpmc::Queue<uint8_t, 16> queue;

    uint8_t read = 42;
    bool const pop_success = queue.Pop(read);
    REQUIRE(!pop_success);
    REQUIRE(read == 42);
}

TEST_CASE("mpmc::Queue - Write full", "[mpmc_q_write_full]") {
    lockfree::mpmc::Queue<uint8_t, 4> queue;

    for (uint8_t i = 0; i < 4; ++i) {
        REQUIRE(queue.Push(i));
    }
    REQUIRE_FALSE(queue.Push(6U));
    for (uint8_t i = 0; i < 4; ++i) {
        REQUIRE(queue.Pop() == i);
    }
    REQUIRE_FALSE(queue.Pop());
}

TEST_CASE("mpmc::Queue - Write multiple to empty and read back",
          "[mpmc_q_write_empty_multiple]") {
    lockfree::mpmc::Queue<float, 32> queue;

    bool push_success = queue.Push(2.7183F);
    REQUIRE(push_success);

    push_success = queue.Push(-1.0F);
    REQUIRE(push_success);

    push_success = queue.Push(3.1416F);
    REQUIRE(push_success);

    push_success = queue.Push(10.0F);
    REQUIRE(push_success);

    float read = NAN;
    bool const pop_success = queue.Pop(read);
    REQUIRE(read == 2.7183F);
    REQUIRE(pop_success);
}

TEST_CASE("mpmc::Queue - Write with overflow and read back from start",
          "[mpmc_q_write_overflow]") {
    lockfree::mpmc::Queue<int32_t, 4> queue;

    bool push_success = queue.Push(-1024);
    push_success = queue.Push(111);
    push_success = queue.Push(654);

    int32_t read = 0;
    bool pop_success = queue.Pop(read);
    pop_success = queue.Pop(read);
    pop_success = queue.Pop(read);

    push_success = queue.Push(5);
    push_success = queue.Push(1000);
    REQUIRE(push_success);

    pop_success = queue.Pop(read);
    pop_success = queue.Pop(read);
    REQUIRE(read == 1000);
}

TEST_CASE("mpmc::Queue - Optional API", "[mpmc_q_optional_api]") {
    lockfree::mpmc::Queue<uint64_t, 32> queue;

    REQUIRE(!queue.Pop());
    queue.Push(-1024);

    REQUIRE(queue.Pop() == -1024);
}

TEST_CASE("mpmc::Queue - Concurrent fill and drain", "[mpmc_q_multithread]") {
    lockfree::mpmc::Queue<int, 4> queue;
    std::barrier phase(2);
    size_t written[2] = {};
    size_t read[2] = {};

    // Both producers must stop before either starts consuming, and vice versa.
    auto transfer = [&](size_t id) {
        for (size_t i = 0; i < TEST_MT_TRANSFER_CNT; ++i) {
            while (queue.Push(42)) {
                ++written[id];
            }
            phase.arrive_and_wait();

            while (queue.Pop()) {
                ++read[id];
            }
            phase.arrive_and_wait();
        }
    };

    std::thread first(transfer, 0);
    std::thread second(transfer, 1);
    first.join();
    second.join();
    REQUIRE(written[0] + written[1] == 4U * TEST_MT_TRANSFER_CNT);
    REQUIRE(read[0] + read[1] == 4U * TEST_MT_TRANSFER_CNT);
}

TEST_CASE("mpmc::Queue - Multithreaded read/write", "[mpmc_q_multithread]") {
    struct Element {
        size_t sequence;
        size_t producer;
    };
    lockfree::mpmc::Queue<Element, 4> queue;
    REQUIRE(queue.Push({0, 0}));
    REQUIRE(queue.Push({0, 1}));

    // Each round starts with two elements and two free slots. Both pushes
    // and both pops must succeed, regardless of their ordering.
    std::barrier round(2);
    bool success[2] = {true, true};
    Element read[2] = {};
    auto transfer = [&](size_t id) {
        for (size_t i = 0; i < TEST_MT_TRANSFER_CNT; ++i) {
            const bool push_success = queue.Push({i + 1, id});
            const bool pop_success = queue.Pop(read[id]);
            round.arrive_and_wait();

            // Both reads must come from the previous round, one per producer.
            if (!push_success || !pop_success || read[id].sequence != i ||
                read[0].producer == read[1].producer) {
                success[id] = false;
            }
            round.arrive_and_wait();
        }
    };

    std::thread first(transfer, 0);
    std::thread second(transfer, 1);
    first.join();
    second.join();
    REQUIRE(success[0]);
    REQUIRE(success[1]);
    REQUIRE(queue.Pop(read[0]));
    REQUIRE(queue.Pop(read[1]));
    REQUIRE(read[0].sequence == TEST_MT_TRANSFER_CNT);
    REQUIRE(read[1].sequence == TEST_MT_TRANSFER_CNT);
    REQUIRE(read[0].producer != read[1].producer);
    REQUIRE_FALSE(queue.Pop());
}
