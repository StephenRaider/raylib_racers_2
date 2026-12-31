#pragma once
// Loading work spread over the processor's cores. What it runs must not touch OpenGL or anything another index writes;
// then the result does not depend on how many threads there are.
#include <algorithm>
#include <atomic>
#include <functional>
#include <thread>
#include <vector>

// Called now and then on the calling thread while it works, for a loading screen (nothing by default).
inline std::function<void()> parallelIdle;
inline std::thread::id parallelIdleThread;

// f(i) for every i in [0, n), in any order. Returns when all are done; the caller works too.
template <class F>
void parallelFor(int n, const F& f) {
    const int threads = std::min({n, (int)std::max(1u, std::thread::hardware_concurrency()), 16});
    std::atomic<int> next{0};
    auto work = [&] {
        for (int i; (i = next.fetch_add(1)) < n;) f(i);
    };
    std::vector<std::thread> pool;
    for (int k = 1; k < threads; ++k) pool.emplace_back(work);
    if (parallelIdle && std::this_thread::get_id() == parallelIdleThread) {
        for (int i; (i = next.fetch_add(1)) < n;) f(i), parallelIdle();
    } else work();
    for (std::thread& t : pool) t.join();
}
