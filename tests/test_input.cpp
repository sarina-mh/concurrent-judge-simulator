#include <cstdlib>
#include <fstream>
#include <iostream>
#include <stdexcept>

#include "../src/input.hpp"

namespace {

int failures = 0;

void check(bool ok, const std::string& what) {
    if (!ok) {
        std::cerr << "FAIL: " << what << '\n';
        ++failures;
    }
}

bool loads(const std::string& text) {
    const std::string path = "build/case.csv";
    std::ofstream(path, std::ios::binary) << text;
    try {
        load_workload(path);
        return true;
    } catch (const std::runtime_error&) {
        return false;
    }
}

std::vector<int> rejected(const Config& c) {
    std::vector<int> ids;
    for (const auto& s : load_workload("workloads/invalid.csv")) {
        if (!is_feasible(s, c)) ids.push_back(s.id);
    }
    return ids;
}

}

int main() {
    const std::string h = "id,user,cpu,mem,gpu,duration_ms,accepted\n";

    check(loads(h), "header only");
    check(loads(h + "1,2,0,0,0,0,0\n"), "zero needs and duration");
    check(loads(h + "1,2,1,1,0,5,1"), "no final newline");
    check(loads("id,user,cpu,mem,gpu,duration_ms,accepted\r\n1,2,1,1,0,5,1\r\n"), "CRLF");

    check(!loads(""), "empty file");
    check(!loads("id,user\n"), "bad header");
    for (const char* row : {"1,2,1,1,0,5", "1,2,1,1,0,5,1,9", "1,2,1,1,0,5,", "0,2,1,1,0,5,1",
                            "1,0,1,1,0,5,1", "1,2,-1,1,0,5,1", "1,2,1,1,0,-5,1", "1,2,1,1,0,5,2",
                            "1,2,a,1,0,5,1", "1,2,1.5,1,0,5,1", "\"1\",2,1,1,0,5,1",
                            "1, 2,1,1,0,5,1", "99999999999,2,1,1,0,5,1", ""}) {
        check(!loads(h + row + "\n"), std::string("row '") + row + "'");
    }
    check(!loads(h + "1,2,1,1,0,5,1\n1,3,1,1,0,5,1\n"), "duplicate id");
    check(loads(h + "1,2,1,1,0,5,1\n2,2,1,1,0,5,1\n"), "repeated user");

    Config c;
    check(rejected(c) == std::vector<int>{1, 2, 3}, "default capacity rejects 1,2,3");
    c.gpu = 0;
    check(rejected(c) == std::vector<int>{1, 2, 3, 5}, "gpu 0 rejects 1,2,3,5");

    for (const char* name : {"burst", "empty", "gpu_busy", "invalid", "light", "mixed"}) {
        try {
            load_workload(std::string("workloads/") + name + ".csv");
        } catch (const std::exception& e) {
            check(false, e.what());
        }
    }

    if (failures) return EXIT_FAILURE;
    std::cout << "input tests passed\n";
}
