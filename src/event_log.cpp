#include "event_log.hpp"

#include <fstream>
#include <iomanip>
#include <stdexcept>

namespace {

const char* name_of(Event event) {
    switch (event) {
        case Event::Submit: return "submit";
        case Event::Reject: return "reject";
        case Event::Enqueue: return "enqueue";
        case Event::Dequeue: return "dequeue";
        case Event::Request: return "request";
        case Event::SlotAcquire: return "slot_acquire";
        case Event::SlotRelease: return "slot_release";
        case Event::ResourceAcquire: return "resource_acquire";
        case Event::ResourceRelease: return "resource_release";
        case Event::RunStart: return "run_start";
        case Event::RunEnd: return "run_end";
        case Event::WriteWait: return "write_wait";
        case Event::ReadEnter: return "read_enter";
        case Event::ReadExit: return "read_exit";
        case Event::WriteEnter: return "write_enter";
        case Event::WriteExit: return "write_exit";
        case Event::Commit: return "commit";
    }
    return "unknown";
}

}

double EventLog::now_ms() const {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start_).count();
}

void EventLog::record(Event event, int id, int thread, int a, int b, int c) {
    std::lock_guard lock(mutex_);
    // The time is taken inside the lock, so times never decrease down the file.
    entries_.push_back({now_ms(), event, id, thread, a, b, c});
}

void EventLog::write(const std::string& path) const {
    std::ofstream out(path);
    if (!out) throw std::runtime_error("cannot create " + path);

    out << "time_ms,event,id,thread,a,b,c\n" << std::fixed << std::setprecision(3);
    {
        std::lock_guard lock(mutex_);
        for (const Entry& e : entries_) {
            out << e.time_ms << ',' << name_of(e.event) << ',' << e.id << ',' << e.thread << ','
                << e.a << ',' << e.b << ',' << e.c << '\n';
        }
    }
    out.flush();
    if (!out) throw std::runtime_error("error while writing " + path);
}
