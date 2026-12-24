CXX=g++
FLAGS=-Wall -O3 -fmax-errors=3 -march=native -pipe
SDL := $(shell sdl2-config --cflags)
LIBS=$(SDL)
OPENMP=-fopenmp
HEADERS=$(wildcard src/*.h)

# Everything shared between the two versions, only the settings in globals.cpp differ
FILES=$(filter-out src/main.cpp src/gen.cpp src/globals.cpp src/renderer.cpp, $(wildcard src/*.cpp))
ASOBJS=$(FILES:.cpp=.o)

all: full partial

# For the version in which the circuit also draws the screen
full: gen_full run_full

# For the version in which the circuit only does the game logic, with the screen drawn classically
partial: gen_partial run_partial

gen_%: src/gen.o src/globals_%.o $(ASOBJS)
	$(CXX) $(FLAGS) -o $@ $^

run_full: src/main.cpp src/simulator.h
	$(CXX) $(FLAGS) -o $@ src/main.cpp $(LIBS) -lSDL2 $(OPENMP)

run_partial: src/main.cpp src/renderer.o src/globals_partial.o $(ASOBJS)
	$(CXX) $(FLAGS) -DPARTIAL -o $@ $^ $(LIBS) -lSDL2 $(OPENMP)

src/globals_full.o: src/globals.cpp $(HEADERS)
	$(CXX) $(FLAGS) -c $< -o $@

src/globals_partial.o: src/globals.cpp $(HEADERS)
	$(CXX) $(FLAGS) -DPARTIAL -c $< -o $@

src/renderer.o: src/renderer.cpp $(HEADERS)
	$(CXX) $(FLAGS) -c $< -o $@ $(OPENMP)

%.o: %.cpp $(HEADERS)
	$(CXX) $(FLAGS) -c $< -o $@

# macOS-specific target, using clang and the Homebrew version of OpenMP
macos:
	$(MAKE) all CXX=clang++ FLAGS="-Wall -O3 -march=native -pipe -std=c++17" OPENMP="-Xpreprocessor -fopenmp -I/opt/homebrew/opt/libomp/include -L/opt/homebrew/opt/libomp/lib -lomp"

# To test the arithmetic, and to play a circuit without a window so that versions can be compared
unit: test/unit.cpp src/globals_full.o $(ASOBJS)
	$(CXX) $(FLAGS) -o $@ $^

check: test/check.cpp src/renderer.o src/globals_partial.o $(ASOBJS)
	$(CXX) $(FLAGS) -o $@ $^ $(OPENMP) -pthread

clean:
	rm -f src/*.o gen_full gen_partial run_full run_partial unit check quandoom_full.qasm quandoom_partial.qasm

.PHONY: all full partial macos clean
.SECONDARY:
