#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <string>

#include "../src/judge.hpp"

namespace {

int failures = 0;

void check(bool ok, const std::string& what) {
    if (!ok) {
        std::cerr << "FAIL: " << what << '\n';
        ++failures;
    }
}

// Runs one workload and checks the results and the event log against the input.
void run(const std::string& workload, const Config& c) {
    const std::string name = workload + (c.mode == Mode::Slots ? " slots" : " multi") +
                             (c.board == Board::Rw ? " rw" : " global") + " q=" + std::to_string(c.queue) + " w=" + std::to_string(c.workers) + " gpu=" + std::to_string(c.gpu);
    const auto input = load_workload("workloads/" + workload + ".csv");
    EventLog log;
    const RunReport report = run_judge(c, input, log);

    std::set<int> expected;
    int accepted = 0;
    for (const auto& s : input) {
        if (is_feasible(s, c)) {
            expected.insert(s.id);
            accepted += s.accepted;
        }
    }
    std::multiset<int> judged;
    for (const auto& r : report.results) {
        judged.insert(r.submission.id);
        check(r.queue_ms >= 0 && r.resource_ms >= 0 && r.commit_wait_ms >= 0, name + ": negative time");
        check(r.run_ms >= r.submission.duration_ms, name + ": judged too quickly");
        check(r.total_ms >= r.run_ms, name + ": total");
    }
    check(judged == std::multiset<int>(expected.begin(), expected.end()), name + ": each job once");
    check(report.completed == static_cast<int>(report.results.size()), name + ": completed");
    check(report.accepted == accepted, name + ": accepted");
    check(report.completed + report.rejected == static_cast<int>(input.size()), name + ": total jobs");

    check(report.bad_reads == 0, name + ": inconsistent read");
    check(report.full_elapsed_ms >= report.elapsed_ms, name + ": elapsed times");

    write_summary("build/summary.csv", c, input.size(), report);
    std::ifstream summary("build/summary.csv");
    std::string header, row_text;
    std::getline(summary, header);
    std::getline(summary, row_text);
    check(std::count(header.begin(), header.end(), ',') == 19 &&
              std::count(row_text.begin(), row_text.end(), ',') == 19,
          name + ": summary columns");

    // Each judged id must go through these events in order; a rejected one only "reject".
    log.write("build/judge_events.csv");
    std::ifstream in("build/judge_events.csv");
    std::map<int, std::string> history;
    std::string line;
    std::getline(in, line);
    std::map<int, Submission> by_id;
    for (const auto& s : input) by_id[s.id] = s;
    int active = 0, cpu = 0, mem = 0, gpu = 0;
    while (std::getline(in, line)) {
        std::istringstream row(line);
        std::string time, event, id, thread, size, b, c_value;
        std::getline(row, time, ',');
        std::getline(row, event, ',');
        std::getline(row, id, ',');
        std::getline(row, thread, ',');
        std::getline(row, size, ',');
        std::getline(row, b, ',');
        std::getline(row, c_value, ',');
        if (event == "slot_acquire" || event == "slot_release") {
            active += event == "slot_acquire" ? 1 : -1;
            check(std::stoi(size) == active && active >= 0 && active <= c.slots, name + ": slots " + line);
        }
        if (event == "resource_acquire" || event == "resource_release") {
            const int sign = event == "resource_acquire" ? 1 : -1;
            const Submission& s = by_id[std::stoi(id)];
            cpu += sign * s.cpu;
            mem += sign * s.mem;
            gpu += sign * s.gpu;
            check(std::stoi(size) == cpu && std::stoi(b) == mem && std::stoi(c_value) == gpu,
                  name + ": usage " + line);
            check(cpu >= 0 && cpu <= c.cpu && mem >= 0 && mem <= c.mem && gpu >= 0 && gpu <= c.gpu,
                  name + ": over capacity " + line);
        }
        if (event == "enqueue" || event == "dequeue") {
            check(std::stoi(size) <= c.queue, name + ": queue over capacity");
        }
        if (std::stoi(id) != -1) history[std::stoi(id)] += event + " ";
    }
    for (const auto& s : input) {
        const std::string want = is_feasible(s, c)
            ? (c.mode == Mode::Slots
                   ? "submit enqueue dequeue request slot_acquire run_start run_end slot_release commit "
                   : "submit enqueue dequeue request resource_acquire run_start run_end resource_release commit ")
            : "reject ";
        // enqueue is logged by the queue after submit, so the order is fixed.
        check(history[s.id] == want, name + ": id " + std::to_string(s.id) + " got " + history[s.id]);
    }
    check(active == 0 && cpu == 0 && mem == 0 && gpu == 0, name + ": everything released");
}

}

int main() {
    Config c;
    for (const char* w : {"empty", "invalid", "mixed", "gpu_busy", "light", "burst"}) run(w, c);

    Config tiny;
    tiny.queue = 1;
    run("burst", tiny);
    run("empty", tiny);

    Config no_gpu;
    no_gpu.gpu = 0;
    run("invalid", no_gpu);
    run("gpu_busy", no_gpu);  // everything rejected

    Config lopsided;
    lopsided.producers = 16;
    lopsided.workers = 1;
    run("mixed", lopsided);

    Config slots;
    slots.mode = Mode::Slots;
    for (const char* w : {"empty", "invalid", "mixed", "light"}) run(w, slots);
    slots.queue = 1;
    run("burst", slots);
    slots.slots = 1;
    run("gpu_busy", slots);

    // Every mode and board combination, with busy readers.
    for (Mode mode : {Mode::Slots, Mode::Multi}) {
        for (Board board : {Board::Global, Board::Rw}) {
            Config combo;
            combo.mode = mode;
            combo.board = board;
            combo.readers = 6;
            combo.read_ms = 5;
            run("mixed", combo);
            run("empty", combo);
            combo.read_ms = 0;
            run("burst", combo);
            combo.readers = 0;
            run("mixed", combo);
        }
    }

    if (failures) return EXIT_FAILURE;
    std::cout << "judge tests passed\n";
}
