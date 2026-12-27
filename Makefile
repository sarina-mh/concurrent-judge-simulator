CXX      := g++
CXXFLAGS := -std=c++20 -O2 -Wall -Wextra -Wpedantic -pthread -MMD -MP
LDFLAGS  := -pthread

SRCS := $(wildcard src/*.cpp)
OBJS := $(SRCS:src/%.cpp=build/%.o)

.PHONY: all clean test tsan experiments

all: minijudge

minijudge: $(OBJS)
	$(CXX) $(LDFLAGS) $^ -o $@

build/%.o: src/%.cpp | build
	$(CXX) $(CXXFLAGS) -c $< -o $@

build:
	mkdir -p $@

TESTS := build/test_input build/test_event_log build/test_queue build/test_judge build/test_resources build/test_scoreboard
JUDGE := judge resources scoreboard bounded_queue event_log input

test: $(TESTS)
	./build/test_input
	timeout 60 ./build/test_event_log
	timeout 60 ./build/test_queue
	timeout 60 ./build/test_judge
	timeout 60 ./build/test_resources
	timeout 60 ./build/test_scoreboard

build/test_input: tests/test_input.cpp build/input.o | build
	$(CXX) $(CXXFLAGS) $(filter %.cpp %.o,$^) -o $@

build/test_event_log: tests/test_event_log.cpp build/event_log.o | build
	$(CXX) $(CXXFLAGS) $(filter %.cpp %.o,$^) -o $@

build/test_queue: tests/test_queue.cpp build/bounded_queue.o build/event_log.o | build
	$(CXX) $(CXXFLAGS) $(filter %.cpp %.o,$^) -o $@

build/test_judge: tests/test_judge.cpp $(JUDGE:%=build/%.o) | build
	$(CXX) $(CXXFLAGS) $(filter %.cpp %.o,$^) -o $@

build/test_resources: tests/test_resources.cpp build/resources.o build/event_log.o | build
	$(CXX) $(CXXFLAGS) $(filter %.cpp %.o,$^) -o $@

build/test_scoreboard: tests/test_scoreboard.cpp build/scoreboard.o build/event_log.o | build
	$(CXX) $(CXXFLAGS) $(filter %.cpp %.o,$^) -o $@

tsan: | build
	$(CXX) $(CXXFLAGS) -g -fsanitize=thread tests/test_event_log.cpp src/event_log.cpp -o build/tsan_event_log
	timeout 120 ./build/tsan_event_log
	$(CXX) $(CXXFLAGS) -g -fsanitize=thread tests/test_queue.cpp src/bounded_queue.cpp src/event_log.cpp -o build/tsan_queue
	timeout 120 ./build/tsan_queue
	$(CXX) $(CXXFLAGS) -g -fsanitize=thread tests/test_judge.cpp $(JUDGE:%=src/%.cpp) -o build/tsan_judge
	timeout 120 ./build/tsan_judge
	$(CXX) $(CXXFLAGS) -g -fsanitize=thread tests/test_resources.cpp src/resources.cpp src/event_log.cpp -o build/tsan_resources
	timeout 120 ./build/tsan_resources
	$(CXX) $(CXXFLAGS) -g -fsanitize=thread tests/test_scoreboard.cpp src/scoreboard.cpp src/event_log.cpp -o build/tsan_scoreboard
	timeout 120 ./build/tsan_scoreboard

experiments: minijudge
	python3 tools/experiments.py

clean:
	rm -rf build minijudge

-include $(wildcard build/*.d)
