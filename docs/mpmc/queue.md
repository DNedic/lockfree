# Queue

## When to use the Queue
The Queue is the simplest data structure in the library, and it should be used when single element operations are dominant. It has the simplest API and lowest overhead per operation.

## How to use
Shown here is an example of typical use:
* Initialization
```cpp
#include "lockfree.hpp"
// --snip--
lockfree::mpmc::Queue<uint32_t, 128U> queue_jobs;
```

* Producer threads
```cpp
Job job = connection.GetWorkItems();
bool write_success = queue_jobs.Push(job);
```

* Consumer threads/interrupts
```cpp
Job job;
bool read_success = queue_jobs.Pop(job);

if (read_success) {
    worker.ProcessJob(read);
}
```

There is also a `std::optional` API for the `Pop` method:
```c
auto job = queue_jobs.Pop();

if (job) {
    worker.ProcessJob(read);
}
```

## How it works
`mpmc::Queue<T, size>` uses two index queues to track elements, based on Ruslan Nikolaev's [Naive Circular Queue (NCQ) algorithm](https://doi.org/10.4230/LIPIcs.DISC.2019.28) (Section 4, Figure 5).

The **free queue** holds the indices of slots available for writing and the **ready queue** holds the indices of slots ready for reading. Initially, all indices are in the free queue.

`Push` takes an index from the free queue, writes the element to that slot and adds the index to the ready queue. `Pop` takes the first index from the ready queue and returns it to the free queue after copying the element out.

<p align="center">
    <img src="images/queue_operations.svg" width="100%" alt="Push writes to slot i before adding its index to the ready queue. Pop reads from slot j before returning its index to the free queue. Three other slots are free and three are ready.">
</p>

Unlike traditional implementations, the first producer to acquire a slot isn't necessarily the first to finish writing as the elements are read in the order in which their indices enter the ready queue.
Also, if a producer or a consumer dies, at worst a single slot is permanently lost, but queue operation can continue.

While an element is copied, neither queue contains its index and so no other thread can access that slot and there's always room to add the index to the other queue. The acquire and release operations on the index queues synchronize access to the slots.

### Index queues
Each [index queue](../../lockfree/mpmc/queue_impl.hpp) uses a circular array with a read and a write counter. When an index is removed, the read counter is advanced without clearing the entry. By the time the entry is read again, the same index may have been written to it a second time.

To distinguish the two writes, each pass through the array is assigned a **revolution** number. For either counter, `count % size` selects the entry and `count / size` gives the current revolution.

The revolution and index are stored in a single `std::atomic_size_t` as `revolution * size + index` so that both can be updated atomically. They are retrieved using `value / size` and `value % size`, respectively.

The stored revolution is compared with that of the write counter when adding an index and with that of the read counter when removing one.

<p align="center">
    <img src="images/queue_index_operations.svg" width="100%" alt="An entry from the previous revolution can be written to and indicates an empty queue to a reader. An entry from the current revolution can be read, while a writer helps advance the write counter and retries. For any other revolution, the counter is reloaded and the operation retried.">
</p>

If the compare-and-exchange (CAS) used to publish or claim an index fails, the operation is retried.

If a writer has updated the entry but hasn't advanced the write counter yet, a reader can advance it on the writer's behalf. Since the entry can be reused as soon as the read counter is advanced, the index is extracted from the reader's local copy.

Requiring `size` to be a power of 2 ensures that the counters wrap at the end of a revolution. During a single index queue operation, including time spent preempted, each counter must advance by less than half the range of `size_t`. Lock-free progress requires lock-free `std::atomic_size_t` operations.
