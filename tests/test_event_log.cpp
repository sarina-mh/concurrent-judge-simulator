#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "../src/event_log.hpp"

namespace {

int failures = 0;

void check(bool ok, const std::string& what) {
    if (!ok) {
        std::cerr << "FAIL: " << what << '\n';
        ++failures;
    }
}

std::vector<std::string> lines_of(const std::string& path) {
    std::ifstream in(path);
    std::vector<std::string> lines;
    for (std::string line; std::getline(in, line);) lines.push_back(line);
    return lines;
}

// Every event is written under its spec name, with all columns in place.
void check_names_and_columns() {
    const char* names[] = {"submit", "reject", "enqueue", "dequeue", "request", "slot_acquire",
                           "slot_release", "resource_acquire", "resource_release", "run_start",
                           "run_end", "write_wait", "read_enter", "read_exit", "write_enter",
                           "write_exit", "commit"};
    EventLog log;
    for (int i = 0; i <= static_cast<int>(Event::Commit); ++i) {
        log.record(static_cast<Event>(i), -1, -1, 1, 2, 3);
    }
    log.write("build/names.csv");

    const auto lines = lines_of("build/names.csv");
    check(lines.size() == std::size(names) + 1, "one row per event");
    for (std::size_t i = 1; i < lines.size() && i <= std::size(names); ++i) {
        const std::string tail = std::string(",") + names[i - 1] + ",-1,-1,1,2,3";
        check(lines[i].ends_with(tail), "row '" + lines[i] + "' should end with " + tail);
    }
}

void check_empty_and_bad_path() {
    EventLog log;
    log.write("build/none.csv");
    check(lines_of("build/none.csv").size() == 1, "empty log has only the header");

    bool threw = false;
    try {
        log.write("build/no/such/dir/events.csv");
    } catch (const std::runtime_error&) {
        threw = true;
    }
    check(threw, "unwritable path throws");
}

}

int main() {
    check_names_and_columns();
    check_empty_and_bad_path();

    constexpr int kThreads = 8;
    constexpr int kEach = 1000;
    const std::string path = "build/events.csv";

    EventLog log;
    std::mutex component;
    int size = 0;
    {
        std::vector<std::jthread> threads;
        for (int t = 0; t < kThreads; ++t) {
            threads.emplace_back([&, t] {
                for (int i = 0; i < kEach; ++i) {
                    std::lock_guard lock(component);
                    log.record(Event::Enqueue, i + 1, t, ++size);
                }
            });
        }
    }
    log.write(path);

    std::ifstream in(path);
    std::string line;
    std::getline(in, line);
    check(line == "time_ms,event,id,thread,a,b,c", "header");

    double previous = 0;
    int rows = 0;
    std::vector<int> next_id(kThreads, 1);
    while (std::getline(in, line)) {
        std::istringstream row(line);
        double time;
        std::string event;
        int id, thread, a, b, c;
        char comma;
        row >> time >> comma;
        std::getline(row, event, ',');
        row >> id >> comma >> thread >> comma >> a >> comma >> b >> comma >> c;
        ++rows;

        if (!row || thread < 0 || thread >= kThreads) {
            check(false, "malformed row: " + line);
            break;
        }
        check(time >= previous, "time went backwards at row " + std::to_string(rows));
        check(event == "enqueue", "event name");
        check(a == rows, "state order differs from log order");
        check(id == next_id[thread]++, "per-thread order");
        previous = time;
        if (failures) break;
    }
    check(rows == kThreads * kEach, "row count");

    if (failures) return EXIT_FAILURE;
    std::cout << "event log tests passed\n";
}
