#pragma once
#include <deque>
#include <mutex>
#include <semaphore>

#include "event_log.hpp"
#include "input.hpp"

// Id of the message that tells a worker to stop
constexpr int kEndId = -1;

struct Job {
    Submission submission;
    double submit_ms = 0;
};

inline Job end_job() {
    Job job;
    job.submission.id = kEndId;
    return job;
}

// FIFO queue with fixed capacity
class BoundedQueue {
public:
    BoundedQueue(int capacity, EventLog& log);
    
    void push(const Job& job, int thread);
    Job pop(int thread);

private:
    EventLog& log_;
    std::counting_semaphore<> empty_;
    std::counting_semaphore<> full_;
    std::mutex mutex_;
    std::deque<Job> jobs_;
};
