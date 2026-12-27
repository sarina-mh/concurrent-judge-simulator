#include <atomic>
#include <chrono>
#include <cstdlib>
#include <ctime>
#include <deque>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "../src/bounded_queue.hpp"

namespace {

using namespace std::chrono_literals;

int failures = 0;

void check(bool ok, const std::string& what) {
    if (!ok) {
        std::cerr << "FAIL: " << what << '\n';
        ++failures;
    }
}

Job job(int id) {
    Job j;
    j.submission.id = id;
    return j;
}

// A full queue blocks the producer and an empty one blocks the consumer,
// both without burning CPU. The sleeps only give the other thread time to run.
void check_blocking() {
    EventLog log;
    BoundedQueue queue(1, log);

    queue.push(job(7), 0);
    std::atomic<bool> pushed{false};
    std::jthread producer([&] {
        queue.push(job(3), 1);
        pushed = true;
    });
    const std::clock_t before = std::clock();
    std::this_thread::sleep_for(300ms);
    check(!pushed, "push must block while full");
    check(std::clock() - before < CLOCKS_PER_SEC / 10, "blocked producer is busy waiting");
    check(queue.pop(0).submission.id == 7, "first in, first out (7 before 3)");
    producer.join();
    check(queue.pop(0).submission.id == 3, "blocked job arrives");

    std::atomic<int> got{0};
    std::jthread consumer([&] { got = queue.pop(0).submission.id; });
    std::this_thread::sleep_for(100ms);
    check(got == 0, "pop must block while empty");
    queue.push(job(9), 0);
    consumer.join();
    check(got == 9, "blocked consumer wakes");
}

// Producers, consumers and end messages; then the event log is replayed.
void stress(int capacity, int producers, int consumers, int jobs) {
    const std::string name = "capacity " + std::to_string(capacity) + ", " +
                             std::to_string(producers) + "p/" + std::to_string(consumers) + "c";
    EventLog log;
    BoundedQueue queue(capacity, log);
    std::vector<std::atomic<int>> seen(jobs + 1);
    std::atomic<int> ends{0};
    {
        std::vector<std::jthread> workers;
        for (int w = 0; w < consumers; ++w) {
            workers.emplace_back([&, w] {
                while (true) {
                    const int id = queue.pop(w).submission.id;
                    if (id == kEndId) break;
                    ++seen[id];
                }
                ++ends;
            });
        }
        {
            std::vector<std::jthread> senders;
            for (int p = 0; p < producers; ++p) {
                senders.emplace_back([&, p] {
                    for (int id = p + 1; id <= jobs; id += producers) queue.push(job(id), p);
                });
            }
        }
        for (int w = 0; w < consumers; ++w) queue.push(end_job(), -1);
    }
    check(ends == consumers, name + ": every consumer stops");
    for (int id = 1; id <= jobs; ++id) check(seen[id] == 1, name + ": id " + std::to_string(id));

    log.write("build/queue_events.csv");
    std::ifstream in("build/queue_events.csv");
    std::string line;
    std::getline(in, line);
    std::deque<int> model;
    int rows = 0;
    while (std::getline(in, line)) {
        std::istringstream row(line);
        double time;
        std::string event;
        int id, thread, size;
        char comma;
        row >> time >> comma;
        std::getline(row, event, ',');
        row >> id >> comma >> thread >> comma >> size;
        ++rows;

        if (event == "enqueue") {
            model.push_back(id);
            if (id == kEndId) check(thread == -1, name + ": end message thread");
        } else {
            check(event == "dequeue" && !model.empty() && model.front() == id, name + ": FIFO " + line);
            if (!model.empty()) model.pop_front();
        }
        check(size == static_cast<int>(model.size()) && size <= capacity, name + ": size " + line);
        if (failures) return;
    }
    check(rows == 2 * (jobs + consumers), name + ": row count");
}

}

int main() {
    check_blocking();
    stress(1, 4, 8, 500);
    stress(4, 4, 8, 2000);
    stress(1, 1, 1, 200);
    stress(3, 8, 2, 1000);
    stress(100, 2, 2, 50);
    stress(1, 4, 8, 0);  // empty input: only end messages

    if (failures) return EXIT_FAILURE;
    std::cout << "queue tests passed\n";
}
