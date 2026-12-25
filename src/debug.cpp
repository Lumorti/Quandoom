#include "debug.h"
#include "globals.h"
#include "registers.h"
#include "binary.h"
#include <algorithm>
#include <fstream>

// Tell the simulator to output the current value of a register, converted to an int
void outputReg(std::string text, std::string registerName, std::string mode) {
    if (forceNoOutput) {
        return;
    }
    std::vector<int> valsToWrite = {1, int(text.size())};
    if (mode == "binary") {
        valsToWrite[0] = 2;
    } else if (mode == "denaryTC") {
        valsToWrite[0] = 3;
    } else if (mode == "binaryIf") {
        valsToWrite[0] = 4;
    }
	std::string gateName = "#o";
    for (size_t i = 0; i < text.size(); i++) {
        valsToWrite.push_back(int(text[i]));
    }
    if (registerName != "") {
        for (int i = qubitList[registerName].start; i < qubitList[registerName].end; i++) {
            valsToWrite.push_back(i);
        }
    }
    for (size_t i = 0; i < valsToWrite.size(); i++) {
        gateName += " q[" + std::to_string(valsToWrite[i]) + "]";
    }
	output.addText(gateName + ";");
}

// Output all the values of the ancillas at the current moment
void outputAncillas(std::string text, std::string mode) {
    outputReg("----------" + text + "----------");
    for (auto& [key, value] : qubitList) {
        if (key.substr(0, 7) == "ancilla" && key != "ancilla") {
            int startInd = qubitList[key].start - qubitList["ancilla"].start;
            int endInd = qubitList[key].end - qubitList["ancilla"].start;
            outputReg(key + "(" + std::to_string(startInd) + "-" + std::to_string(endInd) + "): ", key, mode);
        }
    }
    outputReg("----------------------------");
}

// Output all the values of the registers at the current moment
void outputAll(std::string text, std::string mode) {
    outputReg("----------" + text + "----------");
    for (auto& [key, value] : qubitList) {
        if (key != "ancilla") {
            int startInd = qubitList[key].start;
            int endInd = qubitList[key].end;
            outputReg(key + "(" + std::to_string(startInd) + "-" + std::to_string(endInd) + "): ", key, mode);
        }
    }
    outputReg("----------------------------");
}

// Add a comment to the output
void comment(std::string comment) {
    output.addText("# " + comment);
}

// After a section of code, output the number of gates used
void finishSection(std::string name) {
    int gateCount = output.size();
    std::cout << name << ": " << gateCount - currentGateCount << std::endl;
    currentGateCount = gateCount;
}

// Combine and remove gates in the main circuit (subroutines are done as they are created)
void optimize() {
    numGatesRemoved += optimizeCircuit(output);
    std::cout << "Num gates removed: " << numGatesRemoved << std::endl;
}

// Write the output to a file
int writeCircuit(std::string filename) {

    // Ensure all ancilla are freed
    int numReservedGroups = getNumAncillaUsed();
    ancillaReleaseAll();
    int numInUse = getNumAncillaUsed();
    numReservedGroups -= numInUse;
    int numReservedFunctions = 0;
    for (auto const& [name, val] : qubitList) {
        if (name.substr(0, 15) == "ancillaFunction") {
            numReservedFunctions += val.amount;
            if (ancillaCheck) {
                outputReg("ERROR - function ancilla '" + name + "' freed but not uncomputed: ", name, "binaryIf");
            }
        }
    }
    std::cout << "Ancilla qubits still in use: " << numInUse << std::endl;
    std::cout << "Ancilla qubits reserved for functions: " << numReservedFunctions + numReservedGroups << std::endl;
    if (numInUse - numReservedFunctions > 0) {
        std::cout << "ERROR: Ancillas not all freed" << std::endl;
        printAncillas();
        return 1;
    }

    // Output some stats about the circuit
    int gateCount = output.size();
    std::cout << "--------------------------------" << std::endl;
    int numDrawPixel = 0;
    int numDrawSprite = 0;
    for (auto const& [name, val] : subroutineNameToIndex) {
        if (name.substr(0, 9) == "drawPixel") {
            numDrawPixel++;
            if (numDrawPixel > 5) {
                continue;
            }
        }
        if (name.substr(0, 10) == "drawSprite") {
            numDrawSprite++;
            if (numDrawSprite > 5) {
                continue;
            }
        }
        if (subroutines[val].size() > 0) {
            std::cout << "Subroutine G" << val << " (" << name << ") has " << subroutines[val].size() << " lines" << std::endl;
        }
    }
    std::cout << "--------------------------------" << std::endl;
	std::cout << "Total qubits: " << qubitsNeeded << "\n";
	std::cout << "Total qubits (no screen): " << nonScreenQubits << "\n";
	std::cout << "Total gate count: " << gateCount << "\n";
    std::cout << "Num garbage used: " << peakGarbageUsed << "\n";
	std::cout << "Peak ancilla use: " << peakAncillaUsed << "\n";
    std::cout << "--------------------------------" << std::endl;
    int numLines = 0;
    for (size_t i=0; i<subroutines.size(); i++) {
        numLines += subroutines[i].size();
    }
    numLines += output.size();
    std::cout << "Writing file with " << numLines << " lines" << std::endl;
    std::cout << "Estimated file size in GB: " << numLines*0.00000007 << std::endl;
    std::cout << "--------------------------------" << std::endl;

    // Write the file
    FILE* file = fopen(filename.c_str(), "w");
    if (file == NULL) {
        std::cout << "ERROR: Could not open " << filename << " for writing" << std::endl;
        return 1;
    }
    std::vector<char> buffer(1 << 20);
    setvbuf(file, buffer.data(), _IOFBF, buffer.size());
    fprintf(file, "#q total[%d] saved[%d] nonScreen[%d] screen[%d][%d] cores[%d]\n", qubitsNeeded, qubitsToSave, nonScreenQubits, screenWidth, screenHeight, numCores);

    // The type, so that it can't be run with the wrong simulator, then where each register is
    std::string type = renderOnQubits ? "full" : "partial";
    fprintf(file, "#m %s (this circuit should be run using ./run_%s)\n", type.c_str(), type.c_str());
    std::vector<std::string> registerNames = {"frameCounter"};
    for (auto const& [name, val] : qubitList) {
        if (name.substr(0, 7) != "ancilla" && name.substr(0, 3) != "sub" && name.substr(0, 12) != "frameCounter" && name != "garbage" && name != "outputPixels") {
            registerNames.push_back(name);
        }
    }
    std::sort(registerNames.begin(), registerNames.end());
    for (auto const& name : registerNames) {
        const qubitDescription& reg = qubitList[name];
        fprintf(file, "#r %s start[%d] end[%d] offset[%d] base[%d] scale[%d]\n", name.c_str(), reg.start, reg.end, reg.offset, reg.base, reg.scale);
    }

    fprintf(file, "# To make this file QASM-compliant, replace all \"ALLQUBITS\" with q[0] q[1] q[2] ... q[%d]\n", qubitsNeeded-1);
    fprintf(file, "OPENQASM 3.0;\n");
    fprintf(file, "qreg q[%d];\n", qubitsNeeded);
    for (size_t i = 0; i < subroutines.size(); i++) {
        if (subroutines[i].size() > 0) {
            fprintf(file, "gate G%d ALLQUBITS {\n", int(i));
            writeGates(file, subroutines[i], true);
            fprintf(file, "}\n");
        }
    }
    writeGates(file, output, false);
    bool writeFailed = ferror(file);
    writeFailed = (fclose(file) != 0) || writeFailed;
    if (writeFailed) {
        std::cout << "ERROR: Could not write all of " << filename << ", is the disk full?" << std::endl;
        return 1;
    }

    return 0;

}

// Start a parallel block
void beginParallel() {
    if (numCores == 1) {
        return;
    }

    // Make a note of where we are
    parallelStart = output.size();

    // Add a placeholder for the jump gates
    for (int i = 0; i < numCores; i++) {
        output.add(GATE_JUMP, {}, {i+1, -1});
    }

    sectionStarts = {int(output.size())};
    
}

// Finish a parallel section
void sectionParallel() {
    if (numCores == 1) {
        return;
    }

    // Make a note of this location
    output.add(GATE_JUMP, {}, {int(sectionStarts.size()), -1});
    sectionStarts.push_back(output.size());
    
}

// End a parallel block
void endParallel() {
    if (numCores == 1) {
        return;
    }

    // Make a note of where we are
    parallelEnd = output.size();

    // Stuff for debugging
    std::cout << "Parallel block: " << parallelStart << " to " << parallelEnd << std::endl;
    std::cout << "Section starts: ";
    for (int i = 0; i < numCores; i++) {
        std::cout << sectionStarts[i] << " ";
    }
    std::cout << std::endl;

    // Go back and fill in the jump gates
    for (int i = 0; i < numCores; i++) {
        output.setTarget(parallelStart+i, 1, sectionStarts[i]-parallelStart-i-1);
        output.setTarget(sectionStarts[i+1]-1, 1, parallelEnd-sectionStarts[i+1]);
    }

    // Add a barrier to ensure all cores are synced at the end
    output.add(GATE_WAIT, {}, {});
    
}

// Start a parallel block in which only the main core is active
void beginMainOnly() {
    if (numCores == 1) {
        return;
    }
    beginParallel();
}

// End a parallel block in which only the main core is active
void endMainOnly() {
    if (numCores == 1) {
        return;
    }
    for (int i = 0; i < numCores; i++) {
        sectionParallel();
    }
    endParallel();
}

// Check for functions that are never called
void checkForUnusedFunctions() {
    std::cout << "Checking for unused functions..." << std::endl;
    std::vector<bool> used(subroutines.size(), false);
    auto checkCircuit = [&](const Circuit& circuit) {
        for (size_t i = 0; i < circuit.size(); i++) {
            GateView gate = circuit.get(i);
            if (gate.type == GATE_CALL) {
                used[gate.targets[0]] = true;
            }
        }
    };
    checkCircuit(output);
    for (auto& subroutine : subroutines) {
        checkCircuit(subroutine);
    }
    for (size_t i = 0; i < subroutines.size(); i++) {
        if (subroutines[i].size() > 0 && !used[i]) {
            std::cout << "Warning - function " << subroutineNames[i] << " is never called (size " << subroutines[i].size() << ")" << std::endl;
        }
    }
}

// Check for unused qubits
void checkForUnusedQubits() {
    std::cout << "Checking for unused qubits..." << std::endl;
    std::vector<bool> used(qubitsNeeded, false);
    auto checkCircuit = [&](const Circuit& circuit) {
        for (size_t i = 0; i < circuit.size(); i++) {
            GateView gate = circuit.get(i);
            if (gate.type == GATE_X || gate.type == GATE_H || gate.type == GATE_CALL) {
                for (int j = 0; j < gate.numControls; j++) {
                    used[gate.controls[j]] = true;
                }
            }
            if (gate.type == GATE_X || gate.type == GATE_H) {
                for (int j = 0; j < gate.numTargets; j++) {
                    used[gate.targets[j]] = true;
                }
            }
        }
    };
    checkCircuit(output);
    for (auto& subroutine : subroutines) {
        checkCircuit(subroutine);
    }
    for (auto const& [name, val] : qubitList) {
        if (name.find("frameCounter") != std::string::npos || name.find("sub") == 0) {
            continue;
        }
        if (!used[val.start]) {
            std::cout << "Warning - start of reg " << name << " is never used" << std::endl;
        }
        if (!used[val.end-1]) {
            std::cout << "Warning - end of reg " << name << " is never used" << std::endl;
        }
    }
}
