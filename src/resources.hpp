#pragma once
#include <condition_variable>
#include <mutex>
#include <semaphore>

#include "event_log.hpp"
#include "input.hpp"

class SlotGate {
public:
    SlotGate(int slots, EventLog& log) : log_(log), free_(slots) {}

    void acquire(int id, int worker);
    void release(int id, int worker);

private:
    EventLog& log_;
    std::counting_semaphore<> free_;
    std::mutex mutex_;
    int active_ = 0;
};

struct Resources {
    int cpu = 0;
    int mem = 0;
    int gpu = 0;
};

// Multi mode: a monitor that hands out CPU, memory and GPU all at once.
// A waiting worker holds nothing.
class ResourceMonitor {
public:
    ResourceMonitor(Resources total, EventLog& log) : log_(log), total_(total) {}

    void acquire(const Submission& s, int worker);
    void release(const Submission& s, int worker);

private:
    bool fits(const Submission& s) const;

    EventLog& log_;
    const Resources total_;
    std::mutex mutex_;
    std::condition_variable freed_;
    Resources used_;
};
