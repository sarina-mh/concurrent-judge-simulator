#include "scoreboard.hpp"

void Scoreboard::commit(Result result) {
    const double requested = log_.now_ms();
    std::lock_guard lock(mutex_);
    result.commit_wait_ms = log_.now_ms() - requested;

    const int id = result.submission.id;
    log_.record(Event::WriteEnter, -1, result.worker, 0, 1, 0);
    results_.push_back(result);
    ++completed_;
    accepted_ += result.submission.accepted;
    log_.record(Event::Commit, id, result.worker, result.submission.accepted);
    log_.record(Event::WriteExit, -1, result.worker, 0, 0, 0);
}
