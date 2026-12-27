#include "resources.hpp"

void SlotGate::acquire(int id, int worker) {
    free_.acquire();
    std::lock_guard lock(mutex_);
    log_.record(Event::SlotAcquire, id, worker, ++active_);
}

void SlotGate::release(int id, int worker) {
    {
        std::lock_guard lock(mutex_);
        log_.record(Event::SlotRelease, id, worker, --active_);
    }
    free_.release();
}

bool ResourceMonitor::fits(const Submission& s) const {
    return s.cpu <= total_.cpu - used_.cpu && s.mem <= total_.mem - used_.mem &&
           s.gpu <= total_.gpu - used_.gpu;
}

void ResourceMonitor::acquire(const Submission& s, int worker) {
    std::unique_lock lock(mutex_);
    // The predicate is checked again after every wake-up.
    freed_.wait(lock, [&] { return fits(s); });
    used_.cpu += s.cpu;
    used_.mem += s.mem;
    used_.gpu += s.gpu;
    log_.record(Event::ResourceAcquire, s.id, worker, used_.cpu, used_.mem, used_.gpu);
}

void ResourceMonitor::release(const Submission& s, int worker) {
    {
        std::lock_guard lock(mutex_);
        used_.cpu -= s.cpu;
        used_.mem -= s.mem;
        used_.gpu -= s.gpu;
        log_.record(Event::ResourceRelease, s.id, worker, used_.cpu, used_.mem, used_.gpu);
    }
    freed_.notify_all();
}
