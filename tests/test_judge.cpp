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
    const std::string name = workload + " q=" + std::to_string(c.queue) +
                             " w=" + std::to_string(c.workers) + " gpu=" + std::to_string(c.gpu);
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

    // Each judged id must go through these events in order; a rejected one only "reject".
    log.write("build/judge_events.csv");
    std::ifstream in("build/judge_events.csv");
    std::map<int, std::string> history;
    std::string line;
    std::getline(in, line);
    while (std::getline(in, line)) {
        std::istringstream row(line);
        std::string time, event, id, thread, size;
        std::getline(row, time, ',');
        std::getline(row, event, ',');
        std::getline(row, id, ',');
        std::getline(row, thread, ',');
        std::getline(row, size, ',');
        if (event == "enqueue" || event == "dequeue") {
            check(std::stoi(size) <= c.queue, name + ": queue over capacity");
        }
        if (std::stoi(id) != -1) history[std::stoi(id)] += event + " ";
    }
    for (const auto& s : input) {
        const std::string want = is_feasible(s, c)
            ? "submit enqueue dequeue request run_start run_end commit "
            : "reject ";
        // enqueue is logged by the queue after submit, so the order is fixed.
        check(history[s.id] == want, name + ": id " + std::to_string(s.id) + " got " + history[s.id]);
    }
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

    if (failures) return EXIT_FAILURE;
    std::cout << "judge tests passed\n";
}
