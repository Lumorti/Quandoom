#include "circuit.h"
#include <algorithm>

// The table of raw text, since it's rare enough to not need packing
static std::vector<std::string> textTable;

// The first integer of each gate contains both the type and the number of controls
static const int typeBits = 3;

// ------------------------------------------
//              CIRCUIT STORAGE
// ------------------------------------------

// Add a gate to the end
void Circuit::add(int type, const int* controls, int numControls, const int* targets, int numTargets) {
    if (data.size() + numControls + numTargets + 1 > UINT32_MAX) {
        printf("ERROR: Circuit too large\n");
        exit(1);
    }
    starts.push_back(data.size());
    data.push_back(type | (numControls << typeBits));
    data.insert(data.end(), controls, controls + numControls);
    data.insert(data.end(), targets, targets + numTargets);
}
void Circuit::add(int type, const std::vector<int>& controls, const std::vector<int>& targets) {
    add(type, controls.data(), controls.size(), targets.data(), targets.size());
}
void Circuit::add(const GateView& gate) {
    add(gate.type, gate.controls, gate.numControls, gate.targets, gate.numTargets);
}

// Add a line of raw text to the end
void Circuit::addText(const std::string& text) {
    textTable.push_back(text);
    add(GATE_TEXT, {}, {int(textTable.size())-1});
}

// Get a certain gate
GateView Circuit::get(size_t i) const {
    size_t start = starts[i];
    size_t end = (i+1 < starts.size()) ? starts[i+1] : data.size();
    GateView gate;
    gate.type = data[start] & ((1 << typeBits) - 1);
    gate.numControls = data[start] >> typeBits;
    gate.numTargets = int(end - start) - 1 - gate.numControls;
    gate.controls = data.data() + start + 1;
    gate.targets = gate.controls + gate.numControls;
    return gate;
}

// Change a target of a gate in place
void Circuit::setTarget(size_t i, int targetInd, int newVal) {
    data[starts[i] + 1 + (data[starts[i]] >> typeBits) + targetInd] = newVal;
}

// Move everything from a certain gate onwards into a new circuit
Circuit Circuit::splitFrom(size_t i) {
    Circuit newCircuit;
    if (i >= starts.size()) {
        return newCircuit;
    }
    uint32_t dataStart = starts[i];
    newCircuit.data.assign(data.begin() + dataStart, data.end());
    newCircuit.starts.assign(starts.begin() + i, starts.end());
    for (auto& start : newCircuit.starts) {
        start -= dataStart;
    }
    data.resize(dataStart);
    starts.resize(i);
    return newCircuit;
}

// The same gates, backwards
void Circuit::appendReversed(const Circuit& other) {
    data.reserve(data.size() + other.data.size());
    starts.reserve(starts.size() + other.starts.size());
    for (size_t i = other.size(); i-- > 0;) {
        add(other.get(i));
    }
}

// Remove unneeded memory
void Circuit::shrink() {
    data.shrink_to_fit();
    starts.shrink_to_fit();
}

// Get the raw text of a text gate
const std::string& gateText(const GateView& gate) {
    return textTable[gate.targets[0]];
}

// ------------------------------------------
//               OPTIMISATION
// ------------------------------------------

// Whether two sorted lists have anything in common
static bool overlaps(const int* a, int numA, const int* b, int numB) {
    if (numA > numB) {
        std::swap(a, b);
        std::swap(numA, numB);
    }
    if (numA == 0 || a[numA-1] < b[0] || b[numB-1] < a[0]) {
        return false;
    }
    for (int i = 0; i < numA; i++) {
        if (std::binary_search(b, b + numB, a[i])) {
            return true;
        }
    }
    return false;
}

// Combine and remove gates where possible, returning the number removed.
// For each gate, look back through the gates that it commutes with until we find one with 
// the same controls, in which case the targets can be combined (with repeats cancelling)
size_t optimizeCircuit(Circuit& circuit) {
    const int maxLookBack = 64;

    // A gate still being worked on, as an index into the pool of qubits
    struct WorkingGate {
        size_t oldInd;
        size_t start;
        int type;
        int numControls;
        int numTargets;
    };
    std::vector<int> pool;
    std::vector<WorkingGate> gates;
    std::vector<int> merged;
    for (size_t i = 0; i < circuit.size(); i++) {
        GateView view = circuit.get(i);
        WorkingGate gate = {i, pool.size(), view.type, view.numControls, view.numTargets};
        pool.insert(pool.end(), view.controls, view.controls + view.numControls + view.numTargets);
        if (gate.type != GATE_X) {
            gates.push_back(gate);
            continue;
        }

        // Sort the qubits, removing repeated controls and cancelling repeated targets
        auto controlStart = pool.begin() + gate.start;
        std::sort(controlStart, controlStart + gate.numControls);
        gate.numControls = std::unique(controlStart, controlStart + gate.numControls) - controlStart;
        merged.assign(view.targets, view.targets + view.numTargets);
        std::sort(merged.begin(), merged.end());
        pool.resize(gate.start + gate.numControls);
        for (size_t j = 0; j < merged.size(); j++) {
            if (j+1 < merged.size() && merged[j] == merged[j+1]) {
                j++;
            } else {
                pool.push_back(merged[j]);
            }
        }
        gate.numTargets = pool.size() - gate.start - gate.numControls;
        if (gate.numTargets == 0) {
            pool.resize(gate.start);
            continue;
        }

        // Look back for something to combine with
        bool combined = false;
        for (int back = 1; back <= maxLookBack && back <= int(gates.size()); back++) {
            WorkingGate& other = gates[gates.size() - back];
            if (other.type != GATE_X) {
                break;
            }
            const int* thisControls = pool.data() + gate.start;
            const int* thisTargets = thisControls + gate.numControls;
            const int* otherControls = pool.data() + other.start;
            const int* otherTargets = otherControls + other.numControls;
            if (gate.numControls == other.numControls && std::equal(thisControls, thisTargets, otherControls)) {
                merged.assign(otherControls, otherTargets);
                std::set_symmetric_difference(thisTargets, thisTargets + gate.numTargets, otherTargets, otherTargets + other.numTargets, std::back_inserter(merged));
                pool.resize(gate.start);
                if (int(merged.size()) == other.numControls) {
                    gates.erase(gates.end() - back);
                } else {
                    other.numTargets = merged.size() - other.numControls;
                    other.start = pool.size();
                    pool.insert(pool.end(), merged.begin(), merged.end());
                }
                combined = true;
                break;
            }
            if (overlaps(thisTargets, gate.numTargets, otherControls, other.numControls) || overlaps(otherTargets, other.numTargets, thisControls, gate.numControls)) {
                break;
            }
        }
        if (!combined) {
            gates.push_back(gate);
        }
    }

    // Jumps are relative, so need to be updated. These always go to just after another jump or to
    // a wait, neither of which are ever moved, so we just need to count the gates left before that
    auto newIndex = [&](size_t oldInd) {
        return std::lower_bound(gates.begin(), gates.end(), oldInd, [](const WorkingGate& gate, size_t ind) {
            return gate.oldInd < ind;
        }) - gates.begin();
    };

    // Turn it back into a circuit
    size_t numRemoved = circuit.size() - gates.size();
    Circuit newCircuit;
    for (size_t i = 0; i < gates.size(); i++) {
        const int* qubits = pool.data() + gates[i].start;
        if (gates[i].type == GATE_JUMP) {
            int jumpInfo[2] = {qubits[0], int(newIndex(gates[i].oldInd + qubits[1] + 1) - i - 1)};
            newCircuit.add(GATE_JUMP, nullptr, 0, jumpInfo, 2);
        } else {
            newCircuit.add(gates[i].type, qubits, gates[i].numControls, qubits + gates[i].numControls, gates[i].numTargets);
        }
    }
    circuit = std::move(newCircuit);
    return numRemoved;

}

// ------------------------------------------
//                 OUTPUT
// ------------------------------------------

// Write a circuit as text. In subroutines the qubits are written q1 rather than q[1]
void writeGates(FILE* file, const Circuit& circuit, bool inSubroutine) {
    std::string line;
    auto addQubit = [&](int qubit) {
        line += inSubroutine ? " q" : " q[";
        line += std::to_string(qubit);
        if (!inSubroutine) {
            line += "]";
        }
    };
    for (size_t i = 0; i < circuit.size(); i++) {
        GateView gate = circuit.get(i);
        line.clear();
        for (int j = 0; j < gate.numControls; j++) {
            line += "ctrl @ ";
        }
        if (gate.type == GATE_X || gate.type == GATE_H) {
            line += gate.type == GATE_X ? "x" : "h";
            for (int j = 0; j < gate.numControls; j++) {
                addQubit(gate.controls[j]);
                line += ",";
            }
            for (int j = 0; j < gate.numTargets; j++) {
                addQubit(gate.targets[j]);
                if (j < gate.numTargets-1) {
                    line += ",";
                }
            }
            line += ";";
        } else if (gate.type == GATE_CALL) {
            line += "G" + std::to_string(gate.targets[0]);
            for (int j = 0; j < gate.numControls; j++) {
                addQubit(gate.controls[j]);
                line += ", ";
            }
            line += " ALLQUBITS;";
        } else if (gate.type == GATE_JUMP) {
            line += "#j " + std::to_string(gate.targets[0]) + " " + std::to_string(gate.targets[1]) + " ";
        } else if (gate.type == GATE_WAIT) {
            line += "#w";
        } else {
            for (char c : gateText(gate)) {
                if (!inSubroutine || (c != '[' && c != ']')) {
                    line += c;
                }
            }
        }
        line += "\n";
        fwrite(line.data(), 1, line.size(), file);
    }
}
