#include "registers.h"
#include "gates.h"
#include "globals.h"
#include "debug.h"
#include "logic.h"
#include <set>
#include <algorithm>
#include <iostream>
#include <map>

// Ancillas reserved for certain functions
struct AncillaGroup {
    bool isReserved = false;
    std::set<int> ancillas;
};
static std::map<std::string, AncillaGroup> ancillaGroups;

// Which ancillas have been used since startPeakAncilla
static std::set<int> ancillasTouched;

// The number of qubits needed to store every value from zero up to this
static int qubitsToStore(int maxVal) {
    int amount = 1;
    while ((1 << amount) <= maxVal) {
        amount++;
    }
    return amount;
}

// The most that a type of pickup could ever add up to, if everything in the level is collected
static int totalFromPickups(const std::map<std::string, int>& amounts) {
    int total = 0;
    for (auto& pickup : pickups) {
        auto loc = amounts.find(pickup.name);
        if (loc != amounts.end()) {
            total += loc->second;
        }
    }
    return total;
}

// The most damage that could be done to something in a single frame. If the player is in the overlap
// between rooms then everything in all of them can attack
static int maxDamagePerFrame(int EnemyType::*damage) {
    int most = 0;
    for (auto& room : level) {
        int total = 0;
        for (auto& other : level) {
            if (roomsOverlap(room, other)) {
                for (int enemyId : other.enemies) {
                    total += enemyTypes.at(enemies[enemyId].name).*damage;
                }
            }
        }
        most = std::max(most, total);
    }
    return most;
}

// Whether two rooms share any locations, meaning that the player can be in both at once
bool roomsOverlap(const Room& a, const Room& b) {
    return a.minX <= b.maxX && b.minX <= a.maxX && a.minY <= b.maxY && b.minY <= a.maxY;
}

// Whether there's a register with this name
bool hasRegister(const std::string& name) {
    return qubitList.find(name) != qubitList.end();
}

// Init various values in the qubit list
void initQubitList() {

    // Each of these only has as many qubits as could be needed for this level. Health and armor also 
    // need to be able to go below zero, with those values wrapping around to the top of the range
    int maxHealth = 100 + totalFromPickups({{"health", 1}, {"health2", 10}});
    int maxArmor = totalFromPickups({{"armor", 1}, {"armor2", 100}, {"armor3", 200}});
    int maxBullets = 50 + totalFromPickups({{"clip", 10}});
    int maxShells = totalFromPickups({{"shells", 10}});
    int healthLoss = maxDamagePerFrame(&EnemyType::damage);
    int armorLoss = std::max(1, maxDamagePerFrame(&EnemyType::damageToArmor));
    int maxX = 0;
    int maxY = 0;
    for (auto& room : level) {
        maxBullets += 5*room.enemies.size();
        maxX = std::max(maxX, room.maxX);
        maxY = std::max(maxY, room.maxY);
    }

    // The drawing needs the full size, since it uses these for lots of multiplications
    int qubitsX = renderOnQubits ? qubitsPer : qubitsToStore(maxX);
    int qubitsY = renderOnQubits ? qubitsPer : qubitsToStore(maxY);

    // Define the qubit list
    qubitList = {

        // Input qubits
        {"inputLeft",        {.saved = true, .amount = 1, .buffer = 0}},
        {"inputRight",       {.saved = true, .amount = 1, .buffer = 0}},
        {"inputUp",          {.saved = true, .amount = 1, .buffer = 0}},
        {"inputDown",        {.saved = true, .amount = 1, .buffer = 0}},
        {"inputSpace",       {.saved = true, .amount = 1, .buffer = 0}},
        {"inputAlt",         {.saved = true, .amount = 1, .buffer = 0}},
        {"inputCtrl",        {.saved = true, .amount = 1, .buffer = 0}},
        {"input1",           {.saved = true, .amount = 1, .buffer = 0}},
        {"input2",           {.saved = true, .amount = 1, .buffer = 0}},

        // Player info
        {"health",	     {.saved = true, .amount = qubitsToStore(maxHealth+healthLoss), .buffer = 0, .offset = 100, .min = 0, .max = 200}},
        {"armor",            {.saved = true, .amount = qubitsToStore(maxArmor+armorLoss), .buffer = 0, .offset = 0, .min = 0, .max = 200}},
        {"ammoBullets",      {.saved = true, .amount = qubitsToStore(maxBullets), .buffer = 0, .offset = 50, .min = 0, .max = 200}},
        {"ammoShells",       {.saved = true, .amount = qubitsToStore(maxShells), .buffer = 0, .offset = 0, .min = 0, .max = 50}},
        {"currentWeapon",    {.saved = true, .amount = 1, .buffer = 0, .offset = 1, .min = 0, .max = 2}},
        {"playerX",          {.saved = true, .amount = qubitsX, .buffer = 0, .offset = playerStartX}},
        {"playerY",          {.saved = true, .amount = qubitsY, .buffer = 0, .offset = playerStartY}},
        {"playerAngle",      {.saved = true, .amount = 9, .buffer = 0, .offset = playerStartAngle}}, // never 0!
        {"headBob",          {.saved = true, .amount = 3, .buffer = 0, .offset = 0}},

        // Keeping track of the screen. The non-saved ones are worked out at the start of each frame
        {"elevatorPressed",  {.saved = true, .amount = 1, .buffer = 0, .offset = 0}},
        {"postIntro",        {.saved = true, .amount = 1, .buffer = 0, .offset = 0}},
        {"postMain",         {.saved = false, .amount = 1, .buffer = 0, .offset = 0}},
        {"postLife",         {.saved = false, .amount = 1, .buffer = 0, .offset = 0}},

        // Animation stuff
        {"frameCounter",     {.saved = true, .amount = renderOnQubits ? 50 : std::max(3, 2+frameDuplication), .buffer = 0}},
        {"weaponFrame",      {.saved = true, .amount = 3, .buffer = 0, .offset = 0}},
        {"weaponFrameI",     {.saved = true, .amount = 1, .buffer = 0, .offset = 0}},

        // The source of all randomness
        {"random",           {.saved = false, .amount = 10, .buffer = 0}},

        // Output and other qubits. If these are too small then there'll be an error when generating, 
        // if they're too big then the actual usage is output at the end
        {"ancilla",          {.saved = true, .amount = renderOnQubits ? 1500 : partialAncillas, .buffer = 0}},
        {"garbage",          {.saved = false, .amount = renderOnQubits ? screenWidth : partialGarbage, .buffer = 0}},

    };

    // Everything that's only needed for drawing
    if (renderOnQubits) {
        qubitList["playerZ"] = {.saved = true, .amount = 23, .buffer = 0, .offset = playerStartZ, .isTC=true};
        for (std::string name : {"lineXScreenStart", "lineYScreenStart", "lineXScreenEnd", "lineYScreenEnd", "pixelToDrawX", "pixelToDrawY"}) {
            qubitList[name] = {.saved = true, .amount = 10, .buffer = 0};
        }
        for (std::string name : {"enemyDrawX", "enemyDrawY", "enemyDrawZ"}) {
            qubitList[name] = {.saved = true, .amount = 23, .buffer = 0, .offset = 0, .isTC=true};
        }
        qubitList["enemyDrawAction"] = {.saved = true, .amount = 4, .buffer = 0};
        qubitList["enemyDrawFrame"] = {.saved = true, .amount = 3, .buffer = 0};
        qubitList["cosTheta"] = {.saved = true, .amount = 23, .buffer = 0, .isTC=true, .signedBits = leftShift+2};
        qubitList["sinTheta"] = {.saved = true, .amount = 23, .buffer = 0, .isTC=true, .signedBits = leftShift+2};
        qubitList["outputPixels"] = {.saved = false, .amount = screenWidth*screenHeight, .buffer = 0};
    }

    // Create enemy info registers
    std::set<int> enemyIds;
    for (auto& room : level) {
        for (auto& enemyId : room.enemies) {
            enemyIds.insert(enemyId);
        }
    }
    for (auto& enemyId : enemyIds) {
        std::string id = std::to_string(enemyId);
        const std::vector<int>& loc = enemies[enemyId].startLoc;

        // The health is stored as the number of hits left, with zero meaning that it's dead. The state 
        // is the current action if alive, otherwise it's the frame of the death animation
        int health = enemyTypes.at(enemies[enemyId].name).health;
        qubitList["enemy" + id + "Health"] = {.saved = true, .amount = qubitsToStore(health/damagePerHit), .buffer = 0, .offset = health/damagePerHit};
        qubitList["enemy" + id + "Health"].scale = damagePerHit;
        qubitList["enemy" + id + "State"] = {.saved = true, .amount = 2+frameDuplication, .buffer = 0, .offset = 0};
        qubitList["enemy" + id + "PickedUp"] = {.saved = true, .amount = 1, .buffer = 0, .offset = 0};

        // For drawing we need the full location
        if (renderOnQubits) {
            qubitList["enemy" + id + "X"] = {.saved = true, .amount = 23, .buffer = 0, .offset = loc[0]};
            qubitList["enemy" + id + "Y"] = {.saved = true, .amount = 23, .buffer = 0, .offset = loc[1]};
            qubitList["enemy" + id + "Z"] = {.saved = true, .amount = 23, .buffer = 0, .offset = loc[2], .isTC=true};

        // Otherwise, enemies only move towards a player in the same room, so can only go slightly 
        // outside of it, and always move by the same amount. Some never move, so need nothing
        } else if (enemies[enemyId].behaviour != "stationary") {
            int step = 1 << enemyMoveShift;
            std::vector<int> minLoc = {loc[0], loc[1]};
            std::vector<int> maxLoc = {loc[0], loc[1]};
            for (auto& room : level) {
                if (std::count(room.enemies.begin(), room.enemies.end(), enemyId) > 0) {
                    minLoc = {std::min(minLoc[0], room.minX), std::min(minLoc[1], room.minY)};
                    maxLoc = {std::max(maxLoc[0], room.maxX), std::max(maxLoc[1], room.maxY)};
                }
            }
            for (int axis = 0; axis < 2; axis++) {
                int stepsBelow = (loc[axis] - minLoc[axis]) / step + 1;
                int stepsAbove = (maxLoc[axis] - loc[axis]) / step + 1;
                std::string name = "enemy" + id + (axis == 0 ? "X" : "Y");
                qubitList[name] = {.saved = true, .amount = qubitsToStore(stepsBelow + stepsAbove), .buffer = 0, .offset = stepsBelow};
                qubitList[name].base = loc[axis] - stepsBelow*step;
                qubitList[name].scale = step;
            }
        }
    }

    // Create pickup info registers. If not drawing then static pickups don't need anything
    std::set<int> pickupIds;
    for (auto& room : level) {
        for (auto& pickupId : room.pickups) {
            if (renderOnQubits || staticPickups.count(pickups[pickupId].name) == 0) {
                pickupIds.insert(pickupId);
            }
        }
    }
    for (auto& pickupId : pickupIds) {
        std::string id = std::to_string(pickupId);
        qubitList["pickup" + id + "Collected"] = {.saved = true, .amount = 1, .buffer = 0, .offset=0};
    }

    // Create registers for each door
    std::set<int> doorIds;
    for (auto& room : level) {
        for (auto& wallID : room.walls) {
            if (walls[wallID].type == "door") {
                doorIds.insert(wallID);
            }
        }
    }
    for (auto& doorId : doorIds) {
        std::string id = std::to_string(doorId);
        qubitList["door" + id + "IsOpening"] = {.saved = true, .amount = 1, .buffer = 0, .offset=0};

        // The amount open always changes in the same steps, starting one step from being closed
        if (renderOnQubits) {
            qubitList["door" + id + "Open"] = {.saved = true, .amount = doorQubits, .buffer = 0, .offset=doorSpeed+1};
        } else {
            int maxSteps = (getDoorMax(walls[doorId]) - 1) / doorSpeed;
            qubitList["door" + id + "Open"] = {.saved = true, .amount = qubitsToStore(maxSteps), .buffer = 0, .offset=1};
            qubitList["door" + id + "Open"].base = 1;
            qubitList["door" + id + "Open"].scale = doorSpeed;
        }
    }

    // Anything above this counts as negative
    qubitList["health"].maxLoss = healthLoss;
    qubitList["armor"].maxLoss = armorLoss;

    // Can't draw numbers that don't fit
    for (std::string name : {"health", "armor", "ammoBullets", "ammoShells"}) {
        qubitList[name].max = std::min(qubitList[name].max, 1 << qubitList[name].amount);
    }

	// Get the list of keys
	std::vector<std::string> keys;
	for (std::string name : {"inputLeft", "inputRight", "inputUp", "inputDown", "inputSpace", "inputAlt", "inputCtrl", "input1", "input2"}) {
		keys.push_back(name);
	}
	for (auto& [key, value] : qubitList) {
		if (key.substr(0, 5) != "input" && key.substr(0, 6) != "output") {
			keys.push_back(key);
		}
	}
	if (renderOnQubits) {
		keys.push_back("outputPixels");
	}

	// First pass: set the start and end values of the saved qubits
	int currentPos = 0;
	for (auto& key : keys) {
		if (qubitList[key].saved) {
			qubitList[key].start = currentPos;
			qubitList[key].end = currentPos + qubitList[key].amount;
			currentPos += qubitList[key].amount;
		}
	}
	qubitsToSave = currentPos;

	// Then the buffers for the saved qubits
	for (auto& key : keys) {
		if (qubitList[key].saved) {
			qubitList[key].bufferStart = currentPos;
			qubitList[key].bufferEnd = currentPos + qubitList[key].buffer;
			currentPos += qubitList[key].buffer;
		}
	}
	
	// Then all the non-saved qubits
	for (auto& key : keys) {
		if (!qubitList[key].saved && (key != "garbage" || !renderOnQubits)) {
			qubitList[key].start = currentPos;
			qubitList[key].end = currentPos + qubitList[key].amount;
			currentPos += qubitList[key].amount;
		}
	}

    // Garbage qubits are part of the screen, if there is one
    if (renderOnQubits) {
        qubitList["garbage"].start = qubitList["outputPixels"].end - screenWidth;
        qubitList["garbage"].end = qubitList["outputPixels"].end;
    }

    // Some qubit lists keep track of which qubits are currently active
    for (auto& [key, value] : qubitList) {
		if (key.substr(0, 7) == "ancilla" || key.substr(0, 7) == "garbage") {
            value.used.resize(value.amount, false);
        } else {
            value.used.resize(value.amount, true);
        }
    }

	// Store the total number of qubits needed
	qubitsNeeded = currentPos;
	nonScreenQubits = qubitsNeeded - (renderOnQubits ? screenWidth*screenHeight : 0);

    // Duplicate the frame counts 
    int scaling = std::pow(2, frameDuplication);
    for (auto& [key, value] : framesPerAction) {
        for (size_t i=0; i<value.size(); i++) {
            value[i] *= scaling;
        }
    }

    // Create subregs for each frame counter
    for (int i=qubitList["frameCounter"].amount; i>0; i--) {
        subreg("frameCounter", qubitList["frameCounter"].amount-i, qubitList["frameCounter"].amount, "frameCounter" + std::to_string(i));
    }
 
}

// Output the qubit list
void printQubitList() {
    std::cout << "Qubit list:" << std::endl;
    for (auto& [key, value] : qubitList) {
        std::cout << key << ": " << value.start << " to " << value.end << " (" << value.amount << ")" << std::endl;
    }
}

// Output every ancilla name
void printAncillas() {
    std::cout << "Current ancilla registers:" << std::endl;
    for (auto& [key, value] : qubitList) {
        if (key.substr(0, 7) == "ancilla" && key != "ancilla") {
            std::cout << key << ": " << value.amount << " (" << value.start << " to " << value.end << ")" << std::endl;
        }
    }
}

// Given a string, return a string with the first letter capitalized
std::string toCap(std::string str) {
    if (str.size() == 0) {
        return str;
    }
    str[0] = std::toupper(str[0]);
    return str;
}

// Return the number of ancilla qubits used
int getNumAncillaUsed() {
    int numUsed = 0;
    for (int i = 0; i < qubitList["ancilla"].amount; i++) {
        if (qubitList["ancilla"].used[i]) {
            numUsed++;
        }
    }
    return numUsed;
}

// Lock a section of ancilla qubits and return an identifier
std::string ancillaLock(int numRequired, std::string name) {

    // Make sure it's not zero or fewer
    if (numRequired <= 0) {
        std::cout << "WARNING: Skipping ancilla register creation with zero or fewer qubits - " << name << std::endl;
        return "";
    }

    // Search for a suitable section of unused ancilla qubits
    int ancStart = -1;
    for (int i = 0; i <= qubitList["ancilla"].amount - numRequired; i++) {
        bool spotFound = true;
        for (int j = i; j < i + numRequired; j++) {
            if (qubitList["ancilla"].used[j]) {
                spotFound = false;
                break;
            }
        }
        if (spotFound) {
            ancStart = i;
            break;
        }
    }

    // Ensure we have enough space
    if (ancStart <= -1) {
        std::cout << "ERROR: Not enough ancilla qubits (for the partial version, see partialAncillas in globals.cpp)" << std::endl;
        std::cout << "Requested: " << numRequired << std::endl;
        std::cout << "Total available: " << qubitList["ancilla"].amount << std::endl;
        int numInUse = 0;
        for (int i = 0; i < qubitList["ancilla"].amount; i++) {
            if (qubitList["ancilla"].used[i]) {
                numInUse++;
            }
        }
        std::cout << "Num in use: " << numInUse << std::endl;
        printAncillas();
        exit(1);
    }
    int ancEnd = ancStart + numRequired;

    // Get the name
    std::string ancName = "ancilla" + std::to_string(ancStart) + "to" + std::to_string(ancEnd);
    if (name != "") {
        ancName = name;
        if (ancName.substr(0, 7) != "ancilla") {
            ancName = "ancilla" + toCap(ancName);
        }
        while (qubitList.find(ancName) != qubitList.end()) {
            ancName += "+";
        }
    }

    // Create the ancilla register
    qubitList[ancName] = {.saved = true, .start = qubitList["ancilla"].start + ancStart, .end = qubitList["ancilla"].start + ancEnd, .amount = numRequired};

    // Set these qubits as used
    for (int i = ancStart; i < ancEnd; i++) {
        qubitList["ancilla"].used[i] = true;
        if (recordingPeakAncilla) {
            ancillasTouched.insert(i);
        }
    }

    // Check if we've used more ancilla qubits than ever before
    int numUsed = getNumAncillaUsed();
    if (numUsed > peakAncillaUsed) {
        peakAncillaUsed = numUsed;
    }
    if (recordingPeakAncilla && numUsed > peakAncillaUsedTemp) {
        peakAncillaUsedTemp = numUsed;
    }

    // Sanity check to make sure it's zero when initialized
    if (ancillaCheck) {
        outputReg("ERROR - ancilla '" + ancName + "' created from " + std::to_string(ancStart) + " to " + std::to_string(ancEnd) + " with a non-zero value: ", ancName, "binaryIf");
    }

    return ancName;

}

// Free a section of ancilla qubits
void ancillaFree(std::string ancName) {
    if (qubitList.find(ancName) == qubitList.end()) {
        std::cout << "ERROR: Ancilla register does not exist: " << ancName << std::endl;
        exit(1);
    }
    if (ancillaCheck) {
        outputReg("ERROR - ancilla '" + ancName + "' freed but not uncomputed: ", ancName, "binaryIf");
    }
    for (int i = qubitList[ancName].start; i < qubitList[ancName].end; i++) {
        qubitList["ancilla"].used[i - qubitList["ancilla"].start] = false;
    }
    qubitList.erase(ancName);
}

// Work out which ancillas are used, based on the current registers and anything reserved
static void updateUsedAncillas() {
    std::vector<bool>& used = qubitList["ancilla"].used;
    int ancillaStart = qubitList["ancilla"].start;
    std::fill(used.begin(), used.end(), false);
    for (auto& [key, value] : qubitList) {
        if (key.substr(0, 7) == "ancilla" && key != "ancilla") {
            for (int i = value.start; i < value.end; i++) {
                used[i - ancillaStart] = true;
            }
        }
    }
    for (auto& [name, group] : ancillaGroups) {
        if (group.isReserved) {
            for (int ancilla : group.ancillas) {
                used[ancilla] = true;
            }
        }
    }
}

// Reserve everything used since startPeakAncilla (plus anything previously reserved with this name),
// so that functions called whilst these ones are running don't use the same ancillas
void ancillaReserve(std::string name) {
    ancillaGroups[name].isReserved = true;
    ancillaGroups[name].ancillas.insert(ancillasTouched.begin(), ancillasTouched.end());
    ancillasTouched.clear();
    updateUsedAncillas();
}

// Allow some ancillas to be used again, for functions which never run at the same time as these.
// This should be followed by ancillaReserveAgain once those functions have been created
void ancillaRelease(std::string name) {
    ancillaGroups[name].isReserved = false;
    updateUsedAncillas();
}
void ancillaReserveAgain(std::string name) {
    ancillaGroups[name].isReserved = true;
    updateUsedAncillas();
}

// Release everything, for checking at the end that nothing else is still in use
void ancillaReleaseAll() {
    for (auto& [name, group] : ancillaGroups) {
        group.isReserved = false;
    }
    updateUsedAncillas();
}

// Create a subregister of a register
std::string subreg(std::string regName, int start, int end) {
    std::string newRegName = "sub" + regName + "from" + std::to_string(start) + "to" + std::to_string(end);
    qubitList[newRegName] = {.saved = true, .start = qubitList[regName].start + start, .end = qubitList[regName].start + end, .amount = end-start};
    return newRegName;
}

// Create a subregister of a register with a specific name
std::string subreg(std::string regName, int start, int end, std::string newRegName) {
    qubitList[newRegName] = {.saved = true, .start = qubitList[regName].start + start, .end = qubitList[regName].start + end, .amount = end-start};
    return newRegName;
}

// Clear all subregs for memory reasons
void clearAllSubregs() {
    std::vector<std::string> toDelete = {};
    for (auto& [key, value] : qubitList) {
        if (key.substr(0, 3) == "sub") {
            toDelete.push_back(key);
        }
    }
    for (auto& key : toDelete) {
        qubitList.erase(key);
    }
}

// Start recording for the purposes of later uncomputation
int startRecording() {
    recordings.push_back({output.size(), -1});
    return recordings.size() - 1;
}

// Stop recording 
void stopRecording(int ind) {
    recordings[ind].second = output.size();
}

// Get the subroutine name from the index
std::string getSubroutineNameFromIndex(int ind) {
    return subroutineNames[ind];
}

// Start the definition of a subroutine
void beginSubroutine(std::string name) {
    if (currentSubroutineStart != -1) {
        std::cout << "ERROR: Subroutine already in progress" << std::endl;
        exit(1);
    }
    if (subroutineNameToIndex.find(name) != subroutineNameToIndex.end()) {
        std::cout << "ERROR: Subroutine already exists" << std::endl;
        exit(1);
    }
    currentSubroutineStart = output.size();

    // The inverse always comes just before the actual subroutine, only filled in if needed
    subroutineNameToIndex[name+"Inv"] = subroutines.size();
    subroutineNameToIndex[name] = subroutines.size()+1;
    subroutineNames.push_back(name+"Inv");
    subroutineNames.push_back(name);
    subroutines.push_back({});
    subroutines.push_back({});
}

// Finish the definition of a subroutine
void endSubroutine() {

    // Ensure a subroutine is in progress
    if (currentSubroutineStart == -1) {
        std::cout << "ERROR: No subroutine in progress" << std::endl;
        exit(1);
    }

    // Move the gates into the subroutine
    subroutines.back() = output.splitFrom(currentSubroutineStart);
    if (optimizeGates) {
        numGatesRemoved += optimizeCircuit(subroutines.back());
    }
    subroutines.back().shrink();
    currentSubroutineStart = -1;

}

// Create the inverse of a subroutine
void createInverse(int ind) {
    if (subroutines[ind-1].size() > 0) {
        return;
    }
    Circuit inverse;
    for (size_t i = subroutines[ind].size(); i-- > 0;) {
        GateView gate = subroutines[ind].get(i);

        // For any calls we need the inverse of that too
        if (gate.type == GATE_CALL) {
            int toCall = gate.targets[0];
            std::vector<int> controls(gate.controls, gate.controls + gate.numControls);
            createInverse(toCall);
            inverse.add(GATE_CALL, controls, {toCall-1});
        } else if (gate.type != GATE_TEXT) {
            inverse.add(gate);
        }

    }
    inverse.shrink();
    subroutines[ind-1] = std::move(inverse);
}

// When told to uncompute the recording
void uncomputeRecording(int ind) {
    for (int i = recordings[ind].second-1; i >= recordings[ind].first; i--) {
        GateView gate = output.get(i);

        // No need to uncompute debug output
        if (gate.type == GATE_TEXT) {
            continue;
        }

        // Copy it out, since the output is about to change
        std::vector<int> controls(gate.controls, gate.controls + gate.numControls);
        std::vector<int> targets(gate.targets, gate.targets + gate.numTargets);
        int type = gate.type;

        // If it's a call, instead call the inverse
        if (type == GATE_CALL) {
            if (subroutineNames[targets[0]].find("drawPixel") != std::string::npos) {
                continue;
            }
            createInverse(targets[0]);
            targets[0]--;
        }
        output.add(type, controls, targets);

    }
}

// Count the number of used qubits for a register
int countUsed(std::string regName) {
    int count = 0;
    for (int i = 0; i < qubitList[regName].amount; i++) {
        if (qubitList[regName].used[i]) {
            count++;
        }
    }
    return count;
}

// Call a subroutine, with some number of qubits as controls
static void callSubroutineWithControls(const std::string& name, const std::vector<int>& controls) {
    auto loc = subroutineNameToIndex.find(name);
    if (loc == subroutineNameToIndex.end()) {
        std::cout << "ERROR: Subroutine does not exist: " << name << std::endl;
        exit(1);
    }
    output.add(GATE_CALL, controls, {loc->second});
}

// Call a subroutine
void callSubroutine(std::string name) {
    callSubroutineWithControls(name, {});
}

// Call the inverse of a subroutine, with some number of qubits as controls
static void callSubroutineInverseWithControls(const std::string& name, const std::vector<int>& controls) {
    if (subroutineNameToIndex.find(name) == subroutineNameToIndex.end()) {
        std::cout << "ERROR: Subroutine does not exist: " << name << std::endl;
        exit(1);
    }
    createInverse(subroutineNameToIndex[name]);
    callSubroutineWithControls(name + "Inv", controls);
}

// Call the inverse of a subroutine
void callSubroutineInverse(std::string name) {
    callSubroutineInverseWithControls(name, {});
}

// Call the inverse of a subroutine conditioned on a register
void callSubroutineInverseIf(std::string name, std::string regName) {
    std::vector<int> controls;
    for (int i = qubitList[regName].start; i < qubitList[regName].end; i++) {
        controls.push_back(i);
    }
    callSubroutineInverseWithControls(name, controls);
}

// Call a subroutine conditioned on a register
void callSubroutineIf(std::string name, std::string regName) {
    callSubroutineIfAnd(name, {regName});
}

// Call a subroutine conditioned on a several registers
void callSubroutineIfAnd(std::string name, std::vector<std::string> regNames) {
    std::vector<int> controls;
    for (auto& regName : regNames) {
        for (int i = qubitList[regName].start; i < qubitList[regName].end; i++) {
            controls.push_back(i);
        }
    }
    callSubroutineWithControls(name, controls);
}

// Call a subroutine conditioned on a register
void callSubroutineIf(std::string name, int controlQubit) {
    callSubroutineWithControls(name, {controlQubit});
}

// When told to start recording peak ancilla usage
void startPeakAncilla() {
    if (recordingPeakAncilla) {
        std::cout << "ERROR: Already recording peak ancilla usage" << std::endl;
        exit(1);
    }
    ancillasTouched.clear();
    peakAncillaUsedPrev = getNumAncillaUsed();
    peakAncillaUsedTemp = peakAncillaUsedPrev;
    recordingPeakAncilla = true;
}

// When told to stop recording peak ancilla usage
int stopPeakAncilla() {
    recordingPeakAncilla = false;
    return peakAncillaUsedTemp - peakAncillaUsedPrev;
}


