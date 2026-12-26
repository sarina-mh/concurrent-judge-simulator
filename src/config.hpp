#pragma once
#include <string>

enum class Mode { Slots, Multi };
enum class Board { Global, Rw };

struct Config {
    std::string input = "workloads/mixed.csv";
    std::string out = "runs/demo";
    Mode mode = Mode::Multi;
    Board board = Board::Rw;
    int producers = 4;
    int workers = 8;
    int queue = 4;
    int slots = 3;
    int readers = 3;
    int read_ms = 3;
    int cpu = 8;
    int mem = 16;
    int gpu = 2;
};

// Throws std::invalid_argument on unknown options or bad values.
Config parse_args(int argc, char* argv[]);
