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

test: build/test_input
	./build/test_input

build/test_input: tests/test_input.cpp build/input.o | build
	$(CXX) $(CXXFLAGS) $^ -o $@

clean:
	rm -rf build minijudge

-include $(OBJS:.o=.d)
