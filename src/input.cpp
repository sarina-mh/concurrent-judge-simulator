#include "input.hpp"

#include <charconv>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <unordered_set>

namespace {

constexpr std::string_view kHeader = "id,user,cpu,mem,gpu,duration_ms,accepted";

// Reads one line and drops the '\r' of a CRLF ending.
bool read_line(std::istream& in, std::string& line) {
    if (!std::getline(in, line)) return false;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    return true;
}

std::vector<std::string_view> split(std::string_view line) {
    std::vector<std::string_view> fields;
    while (true) {
        const auto comma = line.find(',');
        fields.push_back(line.substr(0, comma));
        if (comma == std::string_view::npos) return fields;
        line.remove_prefix(comma + 1);
    }
}

int parse_field(std::string_view text, int min, int max, const char* column,
                const std::string& where) {
    int value = 0;
    const char* end = text.data() + text.size();
    const auto [ptr, ec] = std::from_chars(text.data(), end, value);
    if (ec != std::errc{} || ptr != end || value < min || value > max) {
        throw std::runtime_error(where + ": bad " + column + " '" + std::string(text) + "'");
    }
    return value;
}

}

std::vector<Submission> load_workload(const std::string& path) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("cannot open " + path);

    std::string line;
    if (!read_line(in, line) || line != kHeader) {
        throw std::runtime_error(path + ": bad header");
    }

    constexpr int kMax = std::numeric_limits<int>::max();
    std::vector<Submission> jobs;
    std::unordered_set<int> ids;

    for (int number = 2; read_line(in, line); ++number) {
        const std::string where = path + ":" + std::to_string(number);
        const auto f = split(line);
        if (f.size() != 7) throw std::runtime_error(where + ": expected 7 fields");

        Submission s;
        s.id = parse_field(f[0], 1, kMax, "id", where);
        s.user = parse_field(f[1], 1, kMax, "user", where);
        s.cpu = parse_field(f[2], 0, kMax, "cpu", where);
        s.mem = parse_field(f[3], 0, kMax, "mem", where);
        s.gpu = parse_field(f[4], 0, kMax, "gpu", where);
        s.duration_ms = parse_field(f[5], 0, kMax, "duration_ms", where);
        s.accepted = parse_field(f[6], 0, 1, "accepted", where);

        if (!ids.insert(s.id).second) {
            throw std::runtime_error(where + ": duplicate id " + std::to_string(s.id));
        }
        jobs.push_back(s);
    }
    if (in.bad()) throw std::runtime_error("error while reading " + path);
    return jobs;
}

bool is_feasible(const Submission& s, const Config& c) {
    return s.cpu <= c.cpu && s.mem <= c.mem && s.gpu <= c.gpu;
}
