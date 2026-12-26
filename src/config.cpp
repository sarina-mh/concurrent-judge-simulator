#include "config.hpp"

#include <charconv>
#include <stdexcept>
#include <string_view>

namespace {

int parse_int(std::string_view name, std::string_view text, int min) {
    int value = 0;
    const char* end = text.data() + text.size();
    const auto [ptr, ec] = std::from_chars(text.data(), end, value);
    if (ec != std::errc{} || ptr != end || value < min) {
        throw std::invalid_argument(std::string(name) + " needs an integer >= " + std::to_string(min) + ", got '" + std::string(text) + "'");
    }
    return value;
}

}

Config parse_args(int argc, char* argv[]) {
    Config c;
    for (int i = 1; i < argc; i += 2) {
        const std::string_view name = argv[i];
        if (i + 1 >= argc) {
            throw std::invalid_argument("missing value for " + std::string(name));
        }
        const std::string_view value = argv[i + 1];

        if (name == "--input") c.input = value;
        else if (name == "--out") c.out = value;
        else if (name == "--mode") {
            if (value == "slots") c.mode = Mode::Slots;
            else if (value == "multi") c.mode = Mode::Multi;
            else throw std::invalid_argument("--mode must be slots or multi");
        } else if (name == "--board") {
            if (value == "global") c.board = Board::Global;
            else if (value == "rw") c.board = Board::Rw;
            else throw std::invalid_argument("--board must be global or rw");
        }
        else if (name == "--producers") c.producers = parse_int(name, value, 1);
        else if (name == "--workers") c.workers = parse_int(name, value, 1);
        else if (name == "--queue") c.queue = parse_int(name, value, 1);
        else if (name == "--slots") c.slots = parse_int(name, value, 1);
        else if (name == "--readers") c.readers = parse_int(name, value, 0);
        else if (name == "--read-ms") c.read_ms = parse_int(name, value, 0);
        else if (name == "--cpu") c.cpu = parse_int(name, value, 1);
        else if (name == "--mem") c.mem = parse_int(name, value, 1);
        else if (name == "--gpu") c.gpu = parse_int(name, value, 0);
        else throw std::invalid_argument("unknown option " + std::string(name));
    }
    return c;
}
