#include <atomic>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#include "../src/resources.hpp"

namespace {

using namespace std::chrono_literals;

int failures = 0;

void check(bool ok, const std::string& what) {
    if (!ok) {
        std::cerr << "FAIL: " << what << '\n';
        ++failures;
    }
}

Submission need(int id, int cpu, int mem, int gpu) {
    Submission s;
    s.id = id;
    s.cpu = cpu;
    s.mem = mem;
    s.gpu = gpu;
    return s;
}

// Gives another thread time to run or to block.
void settle() { std::this_thread::sleep_for(100ms); }

void slots_limit() {
    EventLog log;
    SlotGate gate(2, log);
    gate.acquire(1, 0);
    gate.acquire(2, 1);
    std::atomic<bool> third{false};
    std::jthread waiter([&] {
        gate.acquire(3, 2);
        third = true;
        gate.release(3, 2);
    });
    settle();
    check(!third, "third slot must wait");
    gate.release(1, 0);
    waiter.join();
    check(third, "third slot after a release");
    gate.release(2, 1);
}

// A waiter for CPU must not keep memory or GPU for itself.
void all_or_nothing() {
    EventLog log;
    ResourceMonitor monitor({8, 16, 2}, log);
    monitor.acquire(need(1, 6, 1, 0), 0);

    std::atomic<bool> got{false};
    std::jthread waiter([&] {
        monitor.acquire(need(2, 3, 15, 2), 1);
        got = true;
        monitor.release(need(2, 3, 15, 2), 1);
    });
    settle();
    check(!got, "3 CPUs do not fit in 2");
    monitor.acquire(need(3, 2, 15, 2), 2);  // would hang if the waiter held anything
    monitor.release(need(3, 2, 15, 2), 2);
    settle();
    check(!got, "still short of CPU");
    monitor.release(need(1, 6, 1, 0), 0);
    waiter.join();
    check(got, "waiter runs after the release");
}

// Only one of two waiters fits after a release. It must be woken, whichever it is.
void wakes_the_one_that_fits(bool big_first) {
    EventLog log;
    ResourceMonitor monitor({4, 4, 1}, log);
    monitor.acquire(need(1, 2, 1, 0), 0);
    monitor.acquire(need(2, 2, 1, 0), 0);

    std::atomic<bool> big{false}, small{false};
    auto take = [&](int id, int cpu, std::atomic<bool>& flag) {
        monitor.acquire(need(id, cpu, 1, 0), 1);
        flag = true;
        monitor.release(need(id, cpu, 1, 0), 1);
    };
    std::jthread first([&] { big_first ? take(3, 4, big) : take(4, 1, small); });
    settle();
    std::jthread second([&] { big_first ? take(4, 1, small) : take(3, 4, big); });
    settle();

    monitor.release(need(1, 2, 1, 0), 0);
    settle();
    check(small && !big, "the small request starts");
    monitor.release(need(2, 2, 1, 0), 0);
    first.join();
    second.join();
    check(big, "the big request starts later");
}

void stress() {
    EventLog log;
    ResourceMonitor monitor({8, 16, 2}, log);
    std::atomic<int> cpu{0}, mem{0}, gpu{0};
    std::vector<std::jthread> threads;
    for (int t = 0; t < 8; ++t) {
        threads.emplace_back([&, t] {
            for (int i = 0; i < 500; ++i) {
                const Submission s = need(i + 1, 1 + (t + i) % 8, 1 + (t * 3 + i) % 16, (t + i) % 3);
                monitor.acquire(s, t);
                check((cpu += s.cpu) <= 8 && (mem += s.mem) <= 16 && (gpu += s.gpu) <= 2, "over capacity");
                cpu -= s.cpu;
                mem -= s.mem;
                gpu -= s.gpu;
                monitor.release(s, t);
            }
        });
    }
}

}

int main() {
    slots_limit();
    all_or_nothing();
    wakes_the_one_that_fits(true);
    wakes_the_one_that_fits(false);
    stress();

    if (failures) return EXIT_FAILURE;
    std::cout << "resource tests passed\n";
}
