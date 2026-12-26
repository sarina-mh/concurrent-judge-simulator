#include "counter.hpp"

#include <atomic>
#include <barrier>
#include <iostream>
#include <mutex>
#include <thread>

namespace {

constexpr int kIterations = 1000;

template <class Body>
void run_two_threads(Body body) {
    std::jthread first(body);
    std::jthread second(body);
}

int broken() {
    std::atomic<int> counter{0};
    std::barrier sync(2);
    run_two_threads([&] {
        for (int i = 0; i < kIterations; ++i) {
            const int seen = counter.load();
            sync.arrive_and_wait();  // both threads have read the same value
            counter.store(seen + 1);
            sync.arrive_and_wait();  // both have written before the next read
        }
    });
    return counter.load();
}

int fixed() {
    int counter = 0;
    std::mutex m;
    run_two_threads([&] {
        for (int i = 0; i < kIterations; ++i) {
            std::lock_guard lock(m);
            ++counter;
        }
    });
    return counter;
}

int fetch_add() {
    std::atomic<int> counter{0};
    run_two_threads([&] {
        for (int i = 0; i < kIterations; ++i) counter.fetch_add(1);
    });
    return counter.load();
}

}

void run_counter_demo() {
    const int b = broken();
    const int f = fixed();
    const int a = fetch_add();
    std::cout << "Expected=" << 2 * kIterations << " Broken=" << b << " Fixed=" << f
              << " FetchAdd=" << a << '\n';
}
