#pragma once
#include <vector>
#include <string>
#include <map>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <iostream>
#include <omp.h> // sudo apt-get install libomp-dev

// The core of the simulator, separate from any graphics so that it can also be used for testing.
// Since everything other than the initial random qubits is classical, each qubit is just a byte.
class Simulator {
public:

    // Info from the first line of the circuit file
    int totalQubits = 0;
    int savedQubits = 0;
    int nonScreenQubits = 0;
    int screenWidth = 0;
    int screenHeight = 0;
    int numCores = 1;

    // Whether the circuit draws the screen ("full") or just does the game logic ("partial"). Anything 
    // without a type is from before there were two, so is full
    std::string type = "full";

    // Where each register is and how to get its value, which is base + scale*(qubits ^ offset)
    struct Register {
        int start;
        int end;
        int offset;
        int base = 0;
        int scale = 1;
    };
    std::map<std::string, Register> registers;

    Simulator() {}
    ~Simulator() {free(code);}
    Simulator(const Simulator&) = delete;
    Simulator& operator=(const Simulator&) = delete;

    // Load a circuit file, returning false if something went wrong
    bool load(const std::string& filename) {
        FILE* file = fopen(filename.c_str(), "r");
        if (file == NULL) {
            std::cout << "ERROR: Could not open " << filename << std::endl;
            return false;
        }
        std::vector<char> buffer(1 << 20);
        setvbuf(file, buffer.data(), _IOFBF, buffer.size());
        std::vector<char> lineBuffer(1 << 16);
        std::vector<int> numbers;
        std::vector<int32_t> mainCode;
        bool inFunction = false;
        size_t numRandom = 0;
        functionStarts.assign(1, SIZE_MAX);

        // Main is stored separately at first so that everything ends up in one block
        auto addInt = [&](int32_t val) {
            if (inFunction) {
                pushCode(val);
            } else {
                mainCode.push_back(val);
            }
        };
        auto addGate = [&](int op, int numControls, int firstNumber) {
            addInt(op | (numControls << 3));
            addInt(int(numbers.size()) - firstNumber - numControls);
            for (size_t i = firstNumber; i < numbers.size(); i++) {
                addInt(numbers[i]);
            }
        };

        while (readLine(file, lineBuffer)) {
            const char* line = lineBuffer.data();

            // Count the controls, then extract all of the numbers
            int numControls = 0;
            const char* c = line;
            while (strncmp(c, "ctrl @ ", 7) == 0) {
                numControls++;
                c += 7;
            }
            char gate = c[0];
            char gate2 = gate ? c[1] : 0;
            numbers.clear();
            while (*c) {
                if (*c >= '0' && *c <= '9') {
                    int num = 0;
                    while (*c >= '0' && *c <= '9') {
                        num = num*10 + (*c - '0');
                        c++;
                    }
                    numbers.push_back(num);
                } else {
                    c++;
                }
            }

            // Function definitions
            if (gate == 'g' && numbers.size() > 0) {
                if (numbers[0] >= int(functionStarts.size())) {
                    functionStarts.resize(numbers[0]+1, SIZE_MAX);
                }
                functionStarts[numbers[0]] = codeSize;
                inFunction = true;
            } else if (gate == '}') {
                addInt(OP_END);
                inFunction = false;

            // Actual gates
            } else if (gate == 'x' && int(numbers.size()) > numControls) {
                addGate(OP_X, numControls, 0);
            } else if (gate == 'h') {
                numRandom += numbers.size();
                addGate(OP_H, 0, 0);
            } else if (gate == 'G' && int(numbers.size()) > numControls) {
                int func = numbers[0];
                numbers.erase(numbers.begin());
                numbers.push_back(func);
                addGate(OP_CALL, numControls, 0);

            // The type of circuit and where the registers are. Names can contain numbers, so need to
            // be handled differently
            } else if (gate == '#' && (gate2 == 'm' || gate2 == 'r')) {
                char name[64];
                Register reg;
                if (gate2 == 'm' && sscanf(line, "#m %63s", name) == 1) {
                    type = name;
                } else if (gate2 == 'r' && sscanf(line, "#r %63s start[%d] end[%d] offset[%d] base[%d] scale[%d]", name, &reg.start, &reg.end, &reg.offset, &reg.base, &reg.scale) >= 4) {
                    registers[name] = reg;
                }

            // Extra info for the simulator, ignoring any other comments
            } else if (gate == '#' && gate2 == 'q' && numbers.size() >= 6) {
                totalQubits = numbers[0];
                savedQubits = numbers[1];
                nonScreenQubits = numbers[2];
                screenWidth = numbers[3];
                screenHeight = numbers[4];
                numCores = numbers[5];
            } else if (gate == '#' && gate2 == 'w') {
                numbers.clear();
                addGate(OP_WAIT, 0, 0);
            } else if (gate == '#' && gate2 == 'j' && numbers.size() == 2) {
                addGate(OP_JUMP, 0, 0);
            } else if (gate == '#' && gate2 == 'o') {
                addGate(OP_OUTPUT, 0, 0);
            }

        }
        randomBits.resize(numRandom);
        bool failed = ferror(file);
        fclose(file);
        functionStarts[0] = codeSize;
        for (int32_t val : mainCode) {
            pushCode(val);
        }
        pushCode(OP_END);
        if (failed || totalQubits == 0) {
            std::cout << "ERROR: Could not read a circuit from " << filename << std::endl;
            return false;
        }

        // Calls to missing (i.e. empty) functions do nothing, and jumps are turned into offsets
        for (size_t i = 0; i < codeSize;) {
            int op = code[i] & 7;
            if (op == OP_END) {
                i++;
                continue;
            }
            size_t next = nextGate(i);
            if (op == OP_CALL) {
                int func = code[next-1];
                if (func >= int(functionStarts.size()) || functionStarts[func] == SIZE_MAX) {
                    code[next-1] = -1;
                }
            } else if (op == OP_JUMP) {
                size_t jumpTo = next;
                for (int j = 0; j < code[i+3] && (code[jumpTo] & 7) != OP_END; j++) {
                    jumpTo = nextGate(jumpTo);
                }
                code[i+3] = jumpTo - i;
            }
            i = next;
        }
        return true;
    }

    // Check that the circuit is the right type for this simulator, outputting an error if not
    bool checkType(const std::string& expectedType) const {
        if (type != expectedType) {
            std::cout << "ERROR: This is a " << type << " circuit, but this is the " << expectedType << " simulator. Use ./run_" << type << " instead" << std::endl;
            return false;
        }
        return true;
    }

    // Get or set the value of a register, as an unsigned number
    int getRegister(const std::vector<uint8_t>& state, const std::string& name) const {
        const Register& reg = findRegister(name);
        int val = 0;
        for (int i = reg.start; i < reg.end; i++) {
            val = 2*val + state[i];
        }
        return reg.base + reg.scale*int(val ^ (reg.offset & ((int64_t(1) << (reg.end - reg.start)) - 1)));
    }
    void setRegister(std::vector<uint8_t>& state, const std::string& name, int val) const {
        const Register& reg = findRegister(name);
        val = ((val - reg.base) / reg.scale) ^ reg.offset;
        for (int i = reg.start; i < reg.end; i++) {
            state[i] = (int64_t(val) >> (reg.end-1-i)) & 1;
        }
    }

    // Run a whole frame using all of the cores, updating the state. Each core has its own copy of the
    // state and does its own section of any parallel blocks. The only things they do differently are
    // the pixels that they flip, so afterwards the pixels are combined and the rest is the same for
    // all of them. Returns the total number of gates performed.
    template <typename Random>
    int64_t runFrame(std::vector<uint8_t>& state, Random random) {

        // The non-saved qubits always start at zero
        std::fill(state.begin() + savedQubits, state.end(), 0);
        if (numCores <= 1) {
            return run(state.data(), 0, [](){}, random);
        }

        // Every core needs to see the same random values
        for (auto& bit : randomBits) {
            bit = random();
        }

        // Nothing is shared until the end, so there's no need to actually wait at the barriers
        int64_t totalGates = 0;
        coreStates.resize(numCores);
        #pragma omp parallel num_threads(numCores) reduction(+:totalGates)
        {
            int thread = omp_get_thread_num();
            std::vector<uint8_t>& localState = coreStates[thread];
            localState = state;
            size_t nextRandom = 0;
            totalGates += run(localState.data(), thread+1, [](){}, [&](){
                return randomBits[nextRandom++ % randomBits.size()];
            });
        }

        // Combine everything
        std::copy(coreStates[0].begin(), coreStates[0].end(), state.begin());
        for (int core = 1; core < numCores; core++) {
            const uint8_t* coreState = coreStates[core].data();
            for (int i = nonScreenQubits; i < totalQubits; i++) {
                state[i] ^= coreState[i];
            }
        }
        return totalGates;

    }

    // Run the circuit. If thread is zero then do everything, otherwise only do the sections for
    // that core (starting from 1), calling the given functions when needing to sync or randomise.
    // Returns the number of gates performed (including any whose controls weren't satisfied)
    template <typename Wait, typename Random>
    int64_t run(uint8_t* state, int thread, Wait wait, Random random) const {
        int64_t numGates = 0;
        const int32_t* pos = code + functionStarts[0];
        std::vector<const int32_t*> callStack;
        while (true) {
            int32_t header = pos[0];
            int op = header & 7;

            // Most things are X gates
            if (op == OP_X) {
                numGates++;
                const int32_t* targets = pos + 2 + (header >> 3);
                const int32_t* next = targets + pos[1];
                if (allOn(state, pos + 2, targets)) {
                    for (const int32_t* target = targets; target < next; target++) {
                        state[*target] ^= 1;
                    }
                }
                pos = next;

            // The end of a function
            } else if (op == OP_END) {
                if (callStack.empty()) {
                    return numGates;
                }
                pos = callStack.back();
                callStack.pop_back();

            // Calling a function
            } else if (op == OP_CALL) {
                numGates++;
                const int32_t* target = pos + 2 + (header >> 3);
                bool shouldCall = *target >= 0 && allOn(state, pos + 2, target);
                pos = target + 1;
                if (shouldCall) {
                    callStack.push_back(pos);
                    pos = code + functionStarts[*target];
                }

            // The initial randomness
            } else if (op == OP_H) {
                numGates++;
                for (int i = 0; i < pos[1]; i++) {
                    state[pos[2+i]] = random();
                }
                pos += 2 + pos[1];

            // Splitting up the work between threads
            } else if (op == OP_JUMP) {
                pos += (thread == pos[2]) ? pos[3] : 4;
            } else if (op == OP_WAIT) {
                wait();
                pos += 2;

            // Debug output
            } else {
                if (thread <= 1) {
                    printDebug(state, pos + 2, pos[1]);
                }
                pos += 2 + pos[1];
            }
        }
    }

private:

    // The first int of each gate is the type and the number of controls, the second is the
    // number of targets, then the controls, then the targets
    static const int OP_X = 0;
    static const int OP_H = 1;
    static const int OP_CALL = 2;
    static const int OP_JUMP = 3;
    static const int OP_WAIT = 4;
    static const int OP_OUTPUT = 5;
    static const int OP_END = 6;

    int32_t* code = NULL;
    size_t codeSize = 0;
    size_t codeCapacity = 0;
    std::vector<size_t> functionStarts;
    std::vector<std::vector<uint8_t>> coreStates;
    std::vector<uint8_t> randomBits;

    // Read a line of any length, returning false at the end of the file. This is instead of getline,
    // which doesn't exist on Windows
    static bool readLine(FILE* file, std::vector<char>& line) {
        size_t length = 0;
        while (fgets(line.data() + length, int(line.size() - length), file) != NULL) {
            length += strlen(line.data() + length);
            if (length + 1 < line.size() || line[length-1] == '\n') {
                return true;
            }
            line.resize(2*line.size());
        }
        return length > 0;
    }

    // Find a register, since without it there's nothing sensible to do
    const Register& findRegister(const std::string& name) const {
        auto loc = registers.find(name);
        if (loc == registers.end()) {
            std::cout << "ERROR: The circuit has no register called " << name << std::endl;
            exit(1);
        }
        return loc->second;
    }

    // Whether all of the controls are satisfied
    static inline bool allOn(const uint8_t* state, const int32_t* start, const int32_t* end) {
        for (const int32_t* control = start; control < end; control++) {
            if (!state[*control]) {
                return false;
            }
        }
        return true;
    }

    // The location of the gate after this one
    size_t nextGate(size_t i) const {
        return i + 2 + (code[i] >> 3) + code[i+1];
    }

    // Add to the code. This can be huge, so uses realloc to avoid needing twice the memory
    void pushCode(int32_t val) {
        if (codeSize == codeCapacity) {
            codeCapacity = std::max(size_t(1 << 20), codeCapacity + codeCapacity/2);
            code = (int32_t*)realloc(code, codeCapacity*sizeof(int32_t));
            if (code == NULL) {
                std::cout << "ERROR: Not enough memory to load the circuit" << std::endl;
                exit(1);
            }
        }
        code[codeSize++] = val;
    }

    // Print text followed by a register: {mode, textLength, text..., qubits...}
    static void printDebug(const uint8_t* state, const int32_t* vals, int numVals) {
        int mode = vals[0];
        int regStart = 2 + vals[1];
        std::string text(vals + 2, vals + regStart);
        std::string binary = "";
        int64_t asInt = 0;
        bool anyOn = false;
        for (int i = regStart; i < numVals; i++) {
            int bit = state[vals[i]];
            binary += char('0' + bit);
            asInt = 2*asInt + ((mode == 3 && i == regStart) ? -bit : bit);
            anyOn = anyOn || bit;
        }
        if (regStart >= numVals) {
            std::cout << text << std::endl;
        } else if (mode == 1 || mode == 3) {
            std::cout << text << asInt << std::endl;
        } else if (mode == 2 || anyOn) {
            std::cout << text << binary << std::endl;
        }
    }

};
