#include "bounded_queue.hpp"

BoundedQueue::BoundedQueue(int capacity, EventLog& log)
    : log_(log), empty_(capacity), full_(0) {}

void BoundedQueue::push(const Job& job, int thread) {
    empty_.acquire();
    {
        std::lock_guard lock(mutex_);
        jobs_.push_back(job);
        log_.record(Event::Enqueue, job.submission.id, thread, static_cast<int>(jobs_.size()));
    }
    full_.release();
}

Job BoundedQueue::pop(int thread) {
    full_.acquire();
    Job job;
    {
        std::lock_guard lock(mutex_);
        job = jobs_.front();
        jobs_.pop_front();
        log_.record(Event::Dequeue, job.submission.id, thread, static_cast<int>(jobs_.size()));
    }
    empty_.release();
    return job;
}
