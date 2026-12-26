#include <cstdlib>
#include <fstream>
#include <iostream>
#include <mutex>
#include <sstream>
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

}

int main() {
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
