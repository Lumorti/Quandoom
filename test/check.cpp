// Plays a circuit without a window, recording what happens so that two versions of the circuit can 
// be compared. Rather than having to walk through the level, the player is placed at various places 
// in each room and then given random inputs. To use this:
//    ./check <circuit> <output> [scenarios per room] [frames per scenario] [use cores]
// and compare the output files. The same seed is always used, so they should be identical, except 
// that partial circuits don't have some of the registers.
//
// For partial circuits the screen is drawn classically. For full circuits it's drawn both ways, 
// to check that they agree.
//
// By default each scenario runs on a single core. If the last argument is 1 then the scenarios are 
// instead run one at a time, each split between cores in the same way as the actual simulator.

#include "../src/simulator.h"
#include "../src/renderer.h"
#include <fstream>
#include <map>
#include <random>
#include <thread>
#include <atomic>
#include <mutex>

int main(int argc, char** argv) {
    if (argc < 3) {
        std::cout << "Usage: ./check <circuit> <output> [scenarios per room] [frames per scenario] [use cores]" << std::endl;
        return 1;
    }
    int perRoom = argc > 3 ? atoi(argv[3]) : 12;
    int numFrames = argc > 4 ? atoi(argv[4]) : 6;
    bool useCores = argc > 5 && atoi(argv[5]) == 1;
    Simulator sim;
    if (!sim.load(argv[1])) {
        return 1;
    }

    if (!useCores) {
        sim.numCores = 1;
    }

    if (sim.registers.empty()) {
        std::cout << "ERROR: No registers found in " << argv[1] << std::endl;
        return 1;
    }
    bool isFull = sim.type == "full";

    // Loading sprites isn't thread safe, so only one thing can be drawn at a time
    Renderer renderer(sim);
    std::mutex renderMutex;
    auto& registers = sim.registers;
    std::vector<int> isNamed(sim.totalQubits, 0);
    for (auto& [name, reg] : registers) {
        for (int i = reg.start; i < reg.end; i++) {
            isNamed[i] = 1;
        }
    }

    auto setReg = [&](std::vector<uint8_t>& state, const std::string& name, int val) {
        if (registers.count(name)) {
            sim.setRegister(state, name, val);
        }
    };

    // The bounds of each room, from levels.cpp
    std::vector<std::vector<int>> rooms = {
        {1189, 1735, 1000, 1658}, {480, 1188, 1000, 1640}, {1619, 1907, 1659, 1975},
        {1908, 2574, 1673, 2227}, {2575, 2985, 1616, 1865}, {2722, 3277, 1021, 1630},
        {2862, 2998, 774, 1020}, {2686, 3178, 343, 773}, {2833, 3013, 153, 342}
    };
    std::vector<std::string> inputs = {"inputLeft", "inputRight", "inputUp", "inputDown", "inputSpace", "inputAlt", "inputCtrl", "input1", "input2"};

    // Run all the scenarios, the last few being the intro, death and ending screens
    int numScenarios = rooms.size()*perRoom + 6;
    std::vector<std::string> results(numScenarios);
    std::vector<std::string> differences(numScenarios);
    std::atomic<int> nextScenario(0);
    std::atomic<long> totalGates(0), maxGates(0), numDirty(0), totalPixels(0), numDifferent(0);
    auto worker = [&]() {
        for (int s = nextScenario++; s < numScenarios; s = nextScenario++) {
            std::mt19937 rng(s);
            std::vector<uint8_t> state(sim.totalQubits, 0);
            int special = s - int(rooms.size())*perRoom;
            setReg(state, "postIntro", special < 0 || special > 1);
            if (special < 0) {
                auto& room = rooms[s / perRoom];
                setReg(state, "playerX", room[0] + int(rng() % (room[1] - room[0] + 1)));
                setReg(state, "playerY", room[2] + int(rng() % (room[3] - room[2] + 1)));
                setReg(state, "playerAngle", 1 + rng() % 360);
                setReg(state, "currentWeapon", rng() % 2);
                setReg(state, "health", 1 + rng() % 100);
                setReg(state, "armor", rng() % 100);
                setReg(state, "frameCounter", rng() % 100000);
            } else if (special == 2 || special == 3) {
                setReg(state, "health", 0x1FF - 5);
            } else if (special >= 4) {
                setReg(state, "elevatorPressed", 1);
                setReg(state, "playerX", 2900 + special);
            }
            std::string& result = results[s];
            for (int frame = 0; frame < numFrames; frame++) {

                // Run a frame with some random keys pressed
                for (auto& input : inputs) {
                    setReg(state, input, rng() % 3 == 0);
                }
                long gates = sim.runFrame(state, [&](){return rng() % 2;});
                totalGates += gates;
                long prevMax = maxGates;
                while (gates > prevMax && !maxGates.compare_exchange_weak(prevMax, gates)) {}

                // Record the registers
                result += "scenario " + std::to_string(s) + " frame " + std::to_string(frame);
                for (auto& [name, reg] : registers) {
                    long val = sim.getRegister(state, name);
                    if (val != 0) {
                        result += " " + name + "=" + std::to_string(val);
                    }
                }

                // The ancillas should all be zero
                int dirty = 0;
                for (int i = 0; i < sim.savedQubits; i++) {
                    dirty += state[i] && !isNamed[i];
                }
                numDirty += dirty;
                if (dirty > 0) {
                    result += " DIRTY=" + std::to_string(dirty);
                }

                // Record the screen. For a full circuit the last row is where garbage goes, so is
                // allowed to differ
                std::vector<uint8_t> screen;
                {
                    std::lock_guard<std::mutex> lock(renderMutex);
                    screen = renderer.draw(state);
                }
                int numPixels = screen.size() - sim.screenWidth;
                if (isFull) {
                    bool isSame = std::equal(screen.begin(), screen.begin() + numPixels, state.begin() + sim.nonScreenQubits);
                    if (!isSame) {
                        numDifferent++;
                        differences[s] += " " + std::to_string(frame);
                    }
                    screen.assign(state.begin() + sim.nonScreenQubits, state.end());
                }
                result += "\nscreen ";
                for (int i = 0; i+3 < numPixels; i += 4) {
                    result += "0123456789abcdef"[screen[i]*8 + screen[i+1]*4 + screen[i+2]*2 + screen[i+3]];
                    totalPixels += screen[i] + screen[i+1] + screen[i+2] + screen[i+3];
                }
                result += "\n";
            }
        }
    };
    std::vector<std::thread> threads;
    for (int i = 0; i < (useCores ? 1 : 8); i++) {
        threads.emplace_back(worker);
    }
    for (auto& thread : threads) {
        thread.join();
    }
    std::ofstream file(argv[2]);
    for (auto& result : results) {
        file << result;
    }
    std::cout << "Frames: " << numScenarios*numFrames << std::endl;
    std::cout << "Average gates per frame: " << totalGates / (numScenarios*numFrames) << std::endl;
    std::cout << "Max gates per frame: " << maxGates << std::endl;
    std::cout << "Average pixels on per frame: " << totalPixels / (numScenarios*numFrames) << std::endl;
    std::cout << "Ancilla qubits left non-zero: " << numDirty << std::endl;
    if (isFull) {
        std::cout << "Frames where the classical drawing is different: " << numDifferent << std::endl;
        for (int s = 0; s < numScenarios; s++) {
            if (differences[s] != "") {
                std::cout << "    scenario " << s << ", frames" << differences[s] << std::endl;
            }
        }
    }
    return 0;
}
