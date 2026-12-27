#pragma once
#include <string>
#include <vector>

#include "config.hpp"
#include "event_log.hpp"
#include "input.hpp"
#include "scoreboard.hpp"

struct RunReport {
    std::vector<Result> results;
    int rejected = 0;
    int completed = 0;
    int accepted = 0;
    int reads = 0;
    int bad_reads = 0;
    double elapsed_ms = 0;
    double full_elapsed_ms = 0;
};

// Runs producers and workers over the submissions and returns when all have stopped
RunReport run_judge(const Config& config, const std::vector<Submission>& submissions, EventLog& log);

void write_results(const std::string& path, const std::vector<Result>& results);

void write_summary(const std::string& path, const Config& config, std::size_t input_count, const RunReport& report);
