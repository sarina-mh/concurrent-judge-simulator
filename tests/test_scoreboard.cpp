#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "../src/scoreboard.hpp"

namespace {

using namespace std::chrono_literals;

int failures = 0;

void check(bool ok, const std::string& what) {
    if (!ok) {
        std::cerr << "FAIL: " << what << '\n';
        ++failures;
    }
}

Result result(int id, int worker) {
    Result r;
    r.submission.id = id;
    r.submission.accepted = id % 2;
    r.worker = worker;
    return r;
}

struct Row {
    std::string event;
    int thread, readers, writing, waiting;
};

// Reads back the table events (commit rows are skipped).
std::vector<Row> table_events(const EventLog& log) {
    log.write("build/board_events.csv");
    std::ifstream in("build/board_events.csv");
    std::vector<Row> rows;
    std::string line;
    std::getline(in, line);
    while (std::getline(in, line)) {
        std::istringstream text(line);
        std::string time, id;
        Row row;
        char comma;
        std::getline(text, time, ',');
        std::getline(text, row.event, ',');
        std::getline(text, id, ',');
        text >> row.thread >> comma >> row.readers >> comma >> row.writing >> comma >> row.waiting;
        if (row.event != "commit") rows.push_back(row);
    }
    return rows;
}

// Reader 0 is inside, then a writer arrives, then reader 1.
void arrival_order(Board policy, const std::vector<std::string>& want, const std::string& name) {
    EventLog log;
    Scoreboard board(policy, log);
    {
        std::jthread first([&] { board.read(0, 300ms); });
        std::this_thread::sleep_for(50ms);
        std::jthread writer([&] { board.commit(result(1, 0)); });
        std::this_thread::sleep_for(50ms);
        std::jthread second([&] { board.read(1, 0ms); });
    }
    std::vector<std::string> got;
    for (const Row& r : table_events(log)) got.push_back(r.event + " " + std::to_string(r.thread));
    if (policy == Board::Rw) {
        check(got == want, name);
    } else {
        // std::mutex gives no order between the two waiters; only exclusion is promised.
        check(got.size() == 6 && got[0] == want[0] && got[1] == want[1], name);
    }
}

void readers_share_only_in_rw(Board policy, int expected) {
    EventLog log;
    Scoreboard board(policy, log);
    {
        std::jthread a([&] { board.read(0, 100ms); });
        std::jthread b([&] { board.read(1, 100ms); });
    }
    int most = 0;
    for (const Row& r : table_events(log)) most = std::max(most, r.readers);
    check(most == expected, "readers inside together: " + std::to_string(most));
}

void stress(Board policy) {
    EventLog log;
    Scoreboard board(policy, log);
    std::atomic<int> bad{0};
    {
        std::vector<std::jthread> readers;
        for (int r = 0; r < 6; ++r) {
            readers.emplace_back([&, r](std::stop_token stop) {
                while (!stop.stop_requested()) {
                    if (!board.read(r, 0ms)) ++bad;
                    std::this_thread::sleep_for(100us);
                }
            });
        }
        std::vector<std::jthread> writers;
        for (int w = 0; w < 8; ++w) {
            writers.emplace_back([&, w] {
                for (int i = 0; i < 250; ++i) board.commit(result(w * 250 + i + 1, w));
            });
        }
        writers.clear();
    }
    check(bad == 0, "inconsistent snapshot");
    check(board.completed() == 2000 && board.accepted() == 1000 && board.results().size() == 2000,
          "counters");

    for (const Row& r : table_events(log)) {
        check(r.writing == 0 || (r.writing == 1 && r.readers == 0), "writer is not alone");
        if (policy == Board::Global) check(r.readers <= 1 && r.waiting == 0, "global exclusion");
        if (policy == Board::Rw && r.event == "read_enter") {
            check(r.waiting == 0, "reader passed a waiting writer");
        }
        if (failures) return;
    }
}

}

int main() {
    arrival_order(Board::Rw,
                  {"read_enter 0", "write_wait 0", "read_exit 0", "write_enter 0", "write_exit 0",
                   "read_enter 1", "read_exit 1"},
                  "rw: a waiting writer goes before a new reader");
    arrival_order(Board::Global, {"read_enter 0", "read_exit 0"}, "global: everyone waits for the reader");
    readers_share_only_in_rw(Board::Rw, 2);
    readers_share_only_in_rw(Board::Global, 1);
    stress(Board::Global);
    stress(Board::Rw);

    if (failures) return EXIT_FAILURE;
    std::cout << "scoreboard tests passed\n";
}
