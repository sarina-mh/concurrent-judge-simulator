#pragma once
#include <mutex>
#include <vector>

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
    explicit Scoreboard(EventLog& log) : log_(log) {}

    // Adds the row and updates both counters as one step.
    void commit(Result result);

    const std::vector<Result>& results() const { return results_; }
    int completed() const { return completed_; }
    int accepted() const { return accepted_; }

private:
    EventLog& log_;
    std::mutex mutex_;
    std::vector<Result> results_;
    int completed_ = 0;
    int accepted_ = 0;
};
