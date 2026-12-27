#pragma once
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <vector>

#include "config.hpp"
#include "event_log.hpp"
#include "input.hpp"

// One row of results.csv
struct Result {
    Submission submission;
    int worker = 0;
    double queue_ms = 0;
    double resource_ms = 0;
    double run_ms = 0;
    double total_ms = 0;
    double commit_wait_ms = 0;
};

class Scoreboard {
public:
    Scoreboard(Board policy, EventLog& log) : policy_(policy), log_(log) {}

    // Adds the row and updates both counters as one step.
    void commit(Result result);

    bool read(int reader, std::chrono::milliseconds hold);

    // Call these only after all writer threads have been joined.
    const std::vector<Result>& results() const { return results_; }
    int completed() const { return completed_; }
    int accepted() const { return accepted_; }

private:
    std::unique_lock<std::mutex> begin_write(int worker);
    void end_write(std::unique_lock<std::mutex> lock, int worker);
    std::unique_lock<std::mutex> begin_read(int reader);
    void end_read(std::unique_lock<std::mutex> lock, int reader);

    void record(Event event, int thread);

    const Board policy_;
    EventLog& log_;

    std::mutex mutex_;
    std::condition_variable can_read_;
    std::condition_variable can_write_;
    int readers_ = 0;
    bool writing_ = false;
    int waiting_writers_ = 0;

    std::vector<Result> results_;
    int completed_ = 0;
    int accepted_ = 0;
};
