#pragma once
// A small persistent thread pool for the think phase (World::set_threads).
// One process-wide pool; threads are started once and reused every tick.
// parallel_for runs fn(i) for every i in [0, n), each exactly once, spread
// over up to `threads` threads including the caller, and returns when all
// are done. Which thread runs which i never affects the result as long as
// each fn(i) only writes to its own slots.

#include <cstddef>
#include <functional>

namespace veldt {

void parallel_for_impl(int threads, size_t n, const std::function<void(size_t, size_t)>& range);

template <class Fn>
void parallel_for(int threads, size_t n, Fn&& fn) {
    if (threads <= 1 || n < 2) {
        for (size_t i = 0; i < n; ++i) fn(i);
        return;
    }
    parallel_for_impl(threads, n, [&](size_t a, size_t b) {
        for (size_t i = a; i < b; ++i) fn(i);
    });
}

// Threads the machine offers (at least 1).
int hardware_threads();

}  // namespace veldt
