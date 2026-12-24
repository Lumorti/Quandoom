#pragma once
#include <vector>
#include <string>
#include <cstdint>
#include <cstdio>

// The different types of thing that can appear in a circuit
enum GateType {
    GATE_X = 0,    // (multi-controlled) X on one or more targets
    GATE_H = 1,    // Hadamard on one or more targets
    GATE_CALL = 2, // (controlled) call to a subroutine, the target is the subroutine index
    GATE_TEXT = 3, // raw text (comments, debug output), the target is an index into the text table
    GATE_JUMP = 4, // simulator info: this core should skip ahead, the targets are {core, distance}
    GATE_WAIT = 5  // simulator info: all cores should sync here
};

// A read-only look at a single gate, invalidated if the circuit is modified
struct GateView {
    int type;
    int numControls;
    int numTargets;
    const int* controls;
    const int* targets;
};

// A list of gates, packed into a single block of integers rather than stored as text
class Circuit {
public:

    // Add a gate to the end
    void add(int type, const int* controls, int numControls, const int* targets, int numTargets);
    void add(int type, const std::vector<int>& controls, const std::vector<int>& targets);
    void add(const GateView& gate);

    // Add a line of raw text to the end
    void addText(const std::string& text);

    // Get a certain gate
    GateView get(size_t i) const;

    // Change a target of a gate in place
    void setTarget(size_t i, int targetInd, int newVal);

    // Move everything from a certain gate onwards into a new circuit
    Circuit splitFrom(size_t i);

    // The same gates, backwards
    void appendReversed(const Circuit& other);

    // Remove unneeded memory
    void shrink();

    size_t size() const {return starts.size();}

private:
    std::vector<int> data;
    std::vector<uint32_t> starts;
};

// Get the raw text of a text gate
const std::string& gateText(const GateView& gate);

// Combine and remove gates where possible, returning the number removed
size_t optimizeCircuit(Circuit& circuit);

// Write a circuit as text. In subroutines the qubits are written q1 rather than q[1]
void writeGates(FILE* file, const Circuit& circuit, bool inSubroutine);
