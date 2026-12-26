CXX      := g++
CXXFLAGS := -std=c++20 -O2 -Wall -Wextra -Wpedantic -pthread -MMD -MP
LDFLAGS  := -pthread

SRCS := $(wildcard src/*.cpp)
OBJS := $(SRCS:src/%.cpp=build/%.o)

.PHONY: all clean test

all: minijudge

minijudge: $(OBJS)
	$(CXX) $(LDFLAGS) $^ -o $@

build/%.o: src/%.cpp | build
	$(CXX) $(CXXFLAGS) -c $< -o $@

build:
	mkdir -p $@

TESTS := build/test_input build/test_event_log

test: $(TESTS)
	./build/test_input
	./build/test_event_log

build/test_input: tests/test_input.cpp build/input.o | build
	$(CXX) $(CXXFLAGS) $(filter %.cpp %.o,$^) -o $@

build/test_event_log: tests/test_event_log.cpp build/event_log.o | build
	$(CXX) $(CXXFLAGS) $(filter %.cpp %.o,$^) -o $@

clean:
	rm -rf build minijudge

-include $(wildcard build/*.d)
