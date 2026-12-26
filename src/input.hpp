#pragma once
#include <string>
#include <vector>

#include "config.hpp"

struct Submission {
    int id = 0;
    int user = 0;
    int cpu = 0;
    int mem = 0;
    int gpu = 0;
    int duration_ms = 0;
    int accepted = 0;
};

// Throws std::runtime_error on a missing file, bad header, bad value or duplicate id.
std::vector<Submission> load_workload(const std::string& path);

// False if any single resource need exceeds the total capacity.
bool is_feasible(const Submission& s, const Config& c);
