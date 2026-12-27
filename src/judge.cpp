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

void watch(std::stop_token stop, int reader, const Config& config, Scoreboard& board,
           std::atomic<int>& reads, std::atomic<int>& bad_reads) {
    const std::chrono::milliseconds hold(config.read_ms);
    while (!stop.stop_requested()) {
        if (!board.read(reader, hold)) ++bad_reads;
        ++reads;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));  // pause between requests
    }
}

}

RunReport run_judge(const Config& config, const std::vector<Submission>& submissions, EventLog& log) {
    BoundedQueue queue(config.queue, log);
    SlotGate slots(config.slots, log);
    ResourceMonitor resources({config.cpu, config.mem, config.gpu}, log);
    Scoreboard board(config.board, log);
    std::atomic<int> rejected{0}, reads{0}, bad_reads{0};
    const double start = log.now_ms();

    std::vector<std::jthread> readers;
    for (int r = 0; r < config.readers; ++r) {
        readers.emplace_back(watch, r, std::cref(config), std::ref(board), std::ref(reads),
                             std::ref(bad_reads));
    }
    std::vector<std::jthread> workers;
    for (int w = 0; w < config.workers; ++w) {
        workers.emplace_back(work, w, config.mode, std::ref(queue), std::ref(slots),
                             std::ref(resources), std::ref(board), std::ref(log));
    }
    {
        std::vector<std::jthread> producers;
        for (int p = 0; p < config.producers; ++p) {
            producers.emplace_back(produce, p, std::cref(config), std::cref(submissions),
                                   std::ref(queue), std::ref(log), std::ref(rejected));
        }
    }  // all producers joined: no job can arrive after the end messages
    for (int w = 0; w < config.workers; ++w) queue.push(end_job(), -1);
    workers.clear();

    RunReport report;
    report.elapsed_ms = log.now_ms() - start;

    for (auto& reader : readers) reader.request_stop();
    readers.clear();
    report.full_elapsed_ms = log.now_ms() - start;
    report.reads = reads;
    report.bad_reads = bad_reads;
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

void write_summary(const std::string& path, const Config& config, std::size_t input_count,
                   const RunReport& report) {
    std::ofstream out(path);
    if (!out) throw std::runtime_error("cannot create " + path);

    double queue_ms = 0, resource_ms = 0, commit_wait_ms = 0;
    for (const Result& r : report.results) {
        queue_ms += r.queue_ms;
        resource_ms += r.resource_ms;
        commit_wait_ms += r.commit_wait_ms;
    }
    const bool any = report.completed > 0;
    const double count = any ? report.completed : 1;
    const double throughput = any ? 1000.0 * report.completed / report.elapsed_ms : 0;

    out << "input,rejected,completed,accepted,bad_reads,reads,elapsed_ms,full_elapsed_ms,throughput,"
           "mean_queue_ms,mean_resource_ms,mean_commit_wait_ms,workers,queue,slots,cpu,mem,gpu,mode,board\n"
        << std::fixed << std::setprecision(3);
    out << input_count << ',' << report.rejected << ',' << report.completed << ',' << report.accepted << ','
        << report.bad_reads << ',' << report.reads << ',' << report.elapsed_ms << ','
        << report.full_elapsed_ms << ',' << throughput << ',' << queue_ms / count << ','
        << resource_ms / count << ',' << commit_wait_ms / count << ',' << config.workers << ','
        << config.queue << ',' << config.slots << ',' << config.cpu << ',' << config.mem << ','
        << config.gpu << ',' << (config.mode == Mode::Slots ? "slots" : "multi") << ','
        << (config.board == Board::Global ? "global" : "rw") << '\n';
    out.flush();
    if (!out) throw std::runtime_error("error while writing " + path);
}
