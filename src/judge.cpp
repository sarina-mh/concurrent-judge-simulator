#include "judge.hpp"

#include <atomic>
#include <chrono>
#include <fstream>
#include <iomanip>
#include <stdexcept>
#include <thread>

#include "bounded_queue.hpp"
#include "resources.hpp"

namespace {

void produce(int producer, const Config& config, const std::vector<Submission>& submissions,
             BoundedQueue& queue, EventLog& log, std::atomic<int>& rejected) {
    const auto step = static_cast<std::size_t>(config.producers);
    for (auto i = static_cast<std::size_t>(producer); i < submissions.size(); i += step) {
        const Submission& s = submissions[i];
        if (!is_feasible(s, config)) {
            log.record(Event::Reject, s.id, producer);
            ++rejected;
            continue;
        }
        const Job job{s, log.now_ms()};
        log.record(Event::Submit, s.id, producer);
        queue.push(job, producer);
    }
}

void work(int worker, Mode mode, BoundedQueue& queue, SlotGate& slots, ResourceMonitor& resources,
          Scoreboard& board, EventLog& log) {
    while (true) {
        const Job job = queue.pop(worker);
        const Submission& s = job.submission;
        if (s.id == kEndId) return;

        const double dequeued = log.now_ms();
        log.record(Event::Request, s.id, worker, s.cpu, s.mem, s.gpu);

        if (mode == Mode::Slots) slots.acquire(s.id, worker);
        else resources.acquire(s, worker);

        const double started = log.now_ms();
        log.record(Event::RunStart, s.id, worker);
        std::this_thread::sleep_for(std::chrono::milliseconds(s.duration_ms));  // the judging
        const double ended = log.now_ms();
        log.record(Event::RunEnd, s.id, worker);

        if (mode == Mode::Slots) slots.release(s.id, worker);
        else resources.release(s, worker);

        Result result;
        result.submission = s;
        result.worker = worker;
        result.queue_ms = dequeued - job.submit_ms;
        result.resource_ms = started - dequeued;
        result.run_ms = ended - started;
        result.total_ms = ended - job.submit_ms;
        board.commit(result);
    }
}

}

RunReport run_judge(const Config& config, const std::vector<Submission>& submissions, EventLog& log) {
    BoundedQueue queue(config.queue, log);
    SlotGate slots(config.slots, log);
    ResourceMonitor resources({config.cpu, config.mem, config.gpu}, log);
    Scoreboard board(log);
    std::atomic<int> rejected{0};
    const double start = log.now_ms();

    std::vector<std::jthread> workers;
    for (int w = 0; w < config.workers; ++w) {
        workers.emplace_back(work, w, config.mode, std::ref(queue), std::ref(slots), std::ref(resources), std::ref(board), std::ref(log));
    }
    {
        std::vector<std::jthread> producers;
        for (int p = 0; p < config.producers; ++p) {
            producers.emplace_back(produce, p, std::cref(config), std::cref(submissions),
                                   std::ref(queue), std::ref(log), std::ref(rejected));
        }
    }  // all producers joined: no job can arrive after the end messages
    for (int w = 0; w < config.workers; ++w) queue.push(end_job(), -1);
    workers.clear();  // joins

    RunReport report;
    report.elapsed_ms = log.now_ms() - start;
    report.results = board.results();
    report.rejected = rejected;
    report.completed = board.completed();
    report.accepted = board.accepted();
    return report;
}

void write_results(const std::string& path, const std::vector<Result>& results) {
    std::ofstream out(path);
    if (!out) throw std::runtime_error("cannot create " + path);

    out << "id,user,accepted,cpu,mem,gpu,worker,queue_ms,resource_ms,run_ms,total_ms,commit_wait_ms\n"
        << std::fixed << std::setprecision(3);
    for (const Result& r : results) {
        const Submission& s = r.submission;
        out << s.id << ',' << s.user << ',' << s.accepted << ',' << s.cpu << ',' << s.mem << ','
            << s.gpu << ',' << r.worker << ',' << r.queue_ms << ',' << r.resource_ms << ','
            << r.run_ms << ',' << r.total_ms << ',' << r.commit_wait_ms << '\n';
    }
    out.flush();
    if (!out) throw std::runtime_error("error while writing " + path);
}
