#pragma once
#include <chrono>
#include <mutex>
#include <string>
#include <vector>

enum class Event {
    Submit, Reject, Enqueue, Dequeue, Request,
    SlotAcquire, SlotRelease, ResourceAcquire, ResourceRelease,
    RunStart, RunEnd, WriteWait, ReadEnter, ReadExit,
    WriteEnter, WriteExit, Commit
};

class EventLog {
public:
    // Milliseconds since construction, from a monotonic clock.
    double now_ms() const;

    void record(Event event, int id, int thread, int a = 0, int b = 0, int c = 0);

    // Writes events.csv to path. Throws std::runtime_error on failure.
    void write(const std::string& path) const;

private:
    struct Entry {
        double time_ms;
        Event event;
        int id, thread, a, b, c;
    };

    const std::chrono::steady_clock::time_point start_ = std::chrono::steady_clock::now();
    mutable std::mutex mutex_;
    std::vector<Entry> entries_;
};
