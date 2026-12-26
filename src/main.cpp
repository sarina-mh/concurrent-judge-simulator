#include <exception>
#include <iostream>
#include <string_view>

#include "config.hpp"
#include "counter.hpp"
#include "input.hpp"

int main(int argc, char* argv[]) {
    try {
        if (argc == 2 && std::string_view(argv[1]) == "counter") {
            run_counter_demo();
            return 0;
        }
        const Config config = parse_args(argc, argv);
        load_workload(config.input);
        std::cerr << "error: judging is not implemented yet\n";
        return 1;
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << '\n';
        return 1;
    }
}
