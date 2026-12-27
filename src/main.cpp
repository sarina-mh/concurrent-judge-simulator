#include <exception>
#include <filesystem>
#include <iostream>
#include <string_view>

#include "config.hpp"
#include "counter.hpp"
#include "input.hpp"
#include "judge.hpp"

int main(int argc, char* argv[]) {
    try {
        if (argc == 2 && std::string_view(argv[1]) == "counter") {
            run_counter_demo();
            return 0;
        }
        const Config config = parse_args(argc, argv);
        const auto submissions = load_workload(config.input);
        std::filesystem::create_directories(config.out);

        std::cerr << "warning: --mode limits are not enforced yet\n";
        if (config.board == Board::Rw) std::cerr << "warning: --board rw is not implemented yet, using global\n";

        EventLog log;
        const RunReport report = run_judge(config, submissions, log);
        log.write(config.out + "/events.csv");
        write_results(config.out + "/results.csv", report.results);

        std::cout << "input=" << submissions.size() << " rejected=" << report.rejected
                  << " completed=" << report.completed << " accepted=" << report.accepted
                  << " elapsed_ms=" << report.elapsed_ms << '\n';
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << '\n';
        return 1;
    }
}
