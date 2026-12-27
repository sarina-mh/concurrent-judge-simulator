#include "scoreboard.hpp"

#include <thread>

void Scoreboard::record(Event event, int thread) {
    log_.record(event, -1, thread, readers_, writing_, waiting_writers_);
}

std::unique_lock<std::mutex> Scoreboard::begin_write(int worker) {
    std::unique_lock lock(mutex_);
    if (policy_ == Board::Rw) {
        ++waiting_writers_;
        record(Event::WriteWait, worker);
        can_write_.wait(lock, [&] { return !writing_ && readers_ == 0; });
        --waiting_writers_;
    }
    writing_ = true;
    record(Event::WriteEnter, worker);
    if (policy_ == Board::Rw) lock.unlock();
    return lock;
}

void Scoreboard::end_write(std::unique_lock<std::mutex> lock, int worker) {
    if (!lock.owns_lock()) lock.lock();
    writing_ = false;
    record(Event::WriteExit, worker);
    if (policy_ == Board::Rw) {
        if (waiting_writers_ > 0) can_write_.notify_one();
        else can_read_.notify_all();
    }
}

std::unique_lock<std::mutex> Scoreboard::begin_read(int reader) {
    std::unique_lock lock(mutex_);
    if (policy_ == Board::Rw) {
        can_read_.wait(lock, [&] { return !writing_ && waiting_writers_ == 0; });
    }
    ++readers_;
    record(Event::ReadEnter, reader);
    if (policy_ == Board::Rw) lock.unlock();
    return lock;
}

void Scoreboard::end_read(std::unique_lock<std::mutex> lock, int reader) {
    if (!lock.owns_lock()) lock.lock();
    --readers_;
    record(Event::ReadExit, reader);
    if (policy_ == Board::Rw && readers_ == 0) can_write_.notify_one();
}

void Scoreboard::commit(Result result) {
    const double requested = log_.now_ms();
    auto lock = begin_write(result.worker);
    result.commit_wait_ms = log_.now_ms() - requested;

    results_.push_back(result);
    ++completed_;
    accepted_ += result.submission.accepted;
    log_.record(Event::Commit, result.submission.id, result.worker, result.submission.accepted);

    end_write(std::move(lock), result.worker);
}

bool Scoreboard::read(int reader, std::chrono::milliseconds hold) {
    auto lock = begin_read(reader);

    int accepted_rows = 0;
    for (const Result& r : results_) accepted_rows += r.submission.accepted;
    const bool consistent =
        static_cast<int>(results_.size()) == completed_ && accepted_rows == accepted_;
    std::this_thread::sleep_for(hold);

    end_read(std::move(lock), reader);
    return consistent;
}
