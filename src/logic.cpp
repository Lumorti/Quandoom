#include "logic.h"
#include "draw.h"
#include "registers.h"
#include "gates.h"
#include "binary.h"
#include "debug.h"
#include <numeric>
#include <map>

// The flags for whether the player is in the current room. These are needed at the same time as 
// everything else so are created before any of the functions here
static const std::string inRoomX = "ancillaInRoomX";
static const std::string inRoomY = "ancillaInRoomY";
void lockRoomFlags() {
    ancillaLock(1, inRoomX);
    ancillaLock(1, inRoomY);
}
void freeRoomFlags() {
    ancillaFree(inRoomX);
    ancillaFree(inRoomY);
}

// Check if the player is in a room
static void flipIfInRoom(const Room& room) {
    flipIfInRange(inRoomX, "playerX", room.minX, room.maxX);
    flipIfInRange(inRoomY, "playerY", room.minY, room.maxY);
}

// Flip a register if the player is within a box, as well as some other registers all being true
static void flipIfInBox(std::string regToFlip, int minX, int maxX, int minY, int maxY, std::vector<std::string> regsToCheck = {}) {
    std::string inBoxX = ancillaLock(1, "inBoxX");
    std::string inBoxY = ancillaLock(1, "inBoxY");
    int rec = startRecording();
    flipIfInRange(inBoxX, "playerX", minX, maxX);
    flipIfInRange(inBoxY, "playerY", minY, maxY);
    stopRecording(rec);
    regsToCheck.push_back(inBoxX);
    regsToCheck.push_back(inBoxY);
    flipIfAnd(regToFlip, regsToCheck);
    uncomputeRecording(rec);
    ancillaFree(inBoxX);
    ancillaFree(inBoxY);
}

// The same, but for a square around a point
static void flipIfNear(std::string regToFlip, const std::vector<int>& loc, int distance, std::vector<std::string> regsToCheck = {}) {
    flipIfInBox(regToFlip, loc[0]-distance, loc[0]+distance, loc[1]-distance, loc[1]+distance, regsToCheck);
}

// Flip a register if (x*multX + y*multY) for the player is within some range, assuming that they're 
// in the given room. This only needs enough qubits to distinguish the values possible in that room 
static void flipIfInStrip(std::string regToFlip, int multX, int multY, int minVal, int maxVal, const Room& room) {
    int lowest = minVal;
    int highest = maxVal;
    for (int x : {room.minX, room.maxX}) {
        for (int y : {room.minY, room.maxY}) {
            lowest = std::min(lowest, x*multX + y*multY);
            highest = std::max(highest, x*multX + y*multY);
        }
    }
    int numQubits = std::ceil(std::log2(double(highest) - lowest + 1));
    int range = 1 << numQubits;
    std::string distance = ancillaLock(numQubits, "stripDistance");
    int rec = startRecording();
    setVal(distance, ((-minVal % range) + range) % range);
    multiplyAddUnsigned("playerX", multX, distance);
    multiplyAddUnsigned("playerY", multY, distance);
    stopRecording(rec);
    flipIfLessOrEqual(regToFlip, distance, maxVal - minVal);
    uncomputeRecording(rec);
    ancillaFree(distance);
}

// Check if the player is in a wall. If a counter is given then instead of flipping something this 
// adds one to it, so that several walls can be checked at once
static void checkWall(const Wall& wall, const Room& room, std::string regToFlip, std::string counter) {

    // Doors only count if they're closed
    std::vector<std::string> regsToCheck;
    std::string doorReg = "door" + std::to_string(wall.id) + "IsOpening";
    if (wall.type == "door") {
        x(doorReg);
        regsToCheck.push_back(doorReg);
    }

    // One flag for each direction
    std::string inWall1 = ancillaLock(1, "inWall1");
    std::string inWall2 = ancillaLock(1, "inWall2");
    regsToCheck.push_back(inWall1);
    regsToCheck.push_back(inWall2);
    int rec = startRecording();

    // If it's a cardinal wall
    int wallThickness = 5*moveSpeed;
    if (wall.startLoc[0] == wall.endLoc[0] || wall.startLoc[1] == wall.endLoc[1] || (wall.type == "floor" && wall.startLoc.size() <= 3)) {

        // The AABB
        int minX = std::min(wall.startLoc[0], wall.endLoc[0]);
        int maxX = std::max(wall.startLoc[0], wall.endLoc[0]);
        int minY = std::min(wall.startLoc[1], wall.endLoc[1]);
        int maxY = std::max(wall.startLoc[1], wall.endLoc[1]);

        // Make sure it has finite volume
        if (wall.type != "floor") {
            if (minX == maxX) {
                minX -= wallThickness;
                maxX += wallThickness;
            }
            if (minY == maxY) {
                minY -= wallThickness;
                maxY += wallThickness;
            }
        }
        flipIfInRange(inWall1, "playerX", minX, maxX);
        flipIfInRange(inWall2, "playerY", minY, maxY);

    // Otherwise, need to rotate
    } else {

        // The start and end of the region
        std::vector<int> startLoc = wall.startLoc;
        std::vector<int> endLoc = wall.endLoc;
        int thickness = wallThickness;
        if (wall.type == "floor" && wall.startLoc.size() > 3) {
            thickness = std::sqrt(std::pow(wall.startLoc[0]-wall.startLoc[3], 2) + std::pow(wall.startLoc[1]-wall.startLoc[4], 2)) / 2;
            startLoc = {(wall.startLoc[0] + wall.startLoc[3])/2, (wall.startLoc[1] + wall.startLoc[4])/2, wall.startLoc[2]};
            endLoc = {startLoc[0] + (wall.endLoc[0] - wall.startLoc[3]), startLoc[1] + (wall.endLoc[1] - wall.startLoc[4]), wall.endLoc[2]};
        }

        // The line of the wall
        int xDiff = startLoc[0] - endLoc[0];
        int yDiff = endLoc[1] - startLoc[1];
        int gcd = std::abs(std::gcd(xDiff, yDiff));
        xDiff /= gcd;
        yDiff /= gcd;
        int c = startLoc[0]*yDiff + startLoc[1]*xDiff;
        int extra = thickness*std::sqrt(xDiff*xDiff + yDiff*yDiff);
        flipIfInStrip(inWall1, yDiff, xDiff, c - extra, c + extra, room);

        // The line at a right angle
        int cPerpStart = startLoc[0]*xDiff - startLoc[1]*yDiff;
        int cPerpEnd = endLoc[0]*xDiff - endLoc[1]*yDiff;
        flipIfInStrip(inWall2, xDiff, -yDiff, cPerpEnd, cPerpStart, room);

    }

    // We're in the wall if all are true
    stopRecording(rec);
    if (counter != "") {
        addIfAnd(counter, 1, regsToCheck);
    } else {
        flipIfAnd(regToFlip, regsToCheck);
    }
    uncomputeRecording(rec);
    ancillaFree(inWall1);
    ancillaFree(inWall2);
    if (wall.type == "door") {
        x(doorReg);
    }

}

// Check if the player is in a wall, assuming that they're in the given room
void flipIfInWall(std::string regToFlip, const Wall& wall, const Room& room) {
    checkWall(wall, room, regToFlip, "");
}

// Function that moves the player, unless that would put them in a wall
void functionMovement(std::vector<Room> rooms) {

    // This never happens at the same time as any rendering, so it can use the same ancillas 
    std::vector<std::string> renderFunctions = {"drawLine", "renderLine", "renderSprite", "renderRoom"};
    for (auto& name : renderFunctions) {
        ancillaRelease(name);
    }

    // Things that are needed the whole time. The wall counter only needs to be big enough for the 
    // number of walls that could overlap
    std::string cosTheta = ancillaLock(leftShiftSmall+2, "cosThetaSmall");
    std::string sinTheta = ancillaLock(leftShiftSmall+2, "sinThetaSmall");
    std::string wallCounter = ancillaLock(3, "wallCounter");

    // Count how many walls the player is in for each room
    auto getName = [](const Room& room) {
        return "countWalls" + std::to_string(room.id);
    };
    for (Room& room : rooms) {
        beginSubroutine(getName(room));
            for (int id : room.walls) {
                if (walls[id].startLoc.size() > 0 && walls[id].checkCollision) {
                    checkWall(walls[id], room, "", wallCounter);
                }
            }
        endSubroutine();
    }

    beginSubroutine("movement");

        // Move based on the keys, or undo it if given a register to check
        auto move = [&](std::string regIfUndo) {
            struct Move {
                std::string reg;
                std::string amount;
                std::vector<std::string> keys;
                bool shouldAdd;
            };
            std::vector<Move> moves = {
                {"playerX", sinTheta, {"inputUp"}, false},
                {"playerY", cosTheta, {"inputUp"}, true},
                {"playerX", sinTheta, {"inputDown"}, true},
                {"playerY", cosTheta, {"inputDown"}, false},
                {"playerY", sinTheta, {"inputLeft", "inputAlt"}, false},
                {"playerX", cosTheta, {"inputLeft", "inputAlt"}, false},
                {"playerY", sinTheta, {"inputRight", "inputAlt"}, true},
                {"playerX", cosTheta, {"inputRight", "inputAlt"}, true},
            };
            for (int i = 0; i < moveSpeed; i++) {
                for (Move m : moves) {
                    if (regIfUndo != "") {
                        m.keys.push_back(regIfUndo);
                        m.shouldAdd = !m.shouldAdd;
                    }
                    if (m.shouldAdd) {
                        addIfAnd(m.reg, m.amount, m.keys);
                    } else {
                        subtractIfAnd(m.reg, m.amount, m.keys);
                    }
                }
            }
        };
        setCosAndSin("playerAngle", cosTheta, sinTheta, leftShiftSmall);
        move("");

        // Check the walls of whichever room we're now in, undoing the movement if in any of them
        int rec = startRecording();
        for (Room& room : rooms) {
            int recRoom = startRecording();
            flipIfInRoom(room);
            stopRecording(recRoom);
            callSubroutineIfAnd(getName(room), {inRoomX, inRoomY});
            uncomputeRecording(recRoom);
        }
        stopRecording(rec);
        std::string needToUndoMovement = garbageLock(1);
        flipIfOr(needToUndoMovement, {wallCounter});
        uncomputeRecording(rec);
        move(needToUndoMovement);
        setCosAndSin("playerAngle", cosTheta, sinTheta, leftShiftSmall);

    endSubroutine();
    ancillaFree(cosTheta);
    ancillaFree(sinTheta);
    ancillaFree(wallCounter);
    for (auto& name : renderFunctions) {
        ancillaReserveAgain(name);
    }

}

// Subtract the location of an enemy from the location of the player. This is done in place, so needs 
// to be undone afterwards
static void subtractEnemyLoc(int id) {
    for (int axis = 0; axis < 2; axis++) {
        std::string playerReg = axis == 0 ? "playerX" : "playerY";
        std::string enemyReg = "enemy" + std::to_string(id) + (axis == 0 ? "X" : "Y");
        if (hasRegister(enemyReg)) {
            subtractStored(playerReg, enemyReg);
        } else {
            subtract(playerReg, enemies[id].startLoc[axis]);
        }
    }
}

// Flip a register if the player is lined up with an enemy such that a shot would hit it
static void flipIfFacingEnemy(std::string regToFlip, int id) {

    // The furthest apart that they could be, given that they are in the same room
    int maxDiff = 0;
    for (auto& room : level) {
        if (std::count(room.enemies.begin(), room.enemies.end(), id) > 0) {
            maxDiff = std::max({maxDiff, room.maxX - room.minX + 10, room.maxY - room.minY + 10});
        }
    }
    int diffBits = std::ceil(std::log2(maxDiff + 1)) + 1;
    int trigBits = leftShift + 2;

    // If the enemy is dX to the side and dY away, then it appears at (eY*dX)/dY on the screen. We want 
    // to know if this is between two limits, but rather than dividing we can multiply everything by 
    // dY, which is negative for anything in front of the player. Anything behind them can never be on 
    // the correct side of both limits, so there's no need to check that separately
    float fovRad = fov * (M_PI / 180.0);
    int eX = 10 + screenWidth / 2;
    int eY = screenWidth / (2*std::tan(fovRad/2));
    int lowerLimit = screenWidth/2 - dispersion - eX - 1;
    int upperLimit = screenWidth/2 + dispersion - eX + 1;
    int biggest = std::max(std::abs(lowerLimit), std::abs(upperLimit));
    double maxTotal = std::sqrt(2)*maxDiff * (1 << leftShift) * std::sqrt(eY*eY + biggest*biggest);
    int totalBits = std::ceil(std::log2(maxTotal)) + 1;

    // If drawing then we already have the cos and sin, otherwise only have one of them at a time
    std::string trig = "";
    if (!hasRegister("cosTheta")) {
        trig = ancillaLock(trigBits, "trig");
    }
    std::string total = ancillaLock(totalBits, "total");
    std::string totalIsNeg = subreg(total, 0, 1);
    std::string firstGood = ancillaLock(1, "firstGood");
    auto withTrig = [&](bool isCos, const std::function<void(std::string)>& func) {
        if (trig == "") {
            func(isCos ? "cosTheta" : "sinTheta");
        } else {
            setCosAndSin("playerAngle", isCos ? trig : "", isCos ? "" : trig, leftShift);
            func(trig);
            setCosAndSin("playerAngle", isCos ? trig : "", isCos ? "" : trig, leftShift);
        }
    };

    // Add multX*dX + multY*dY to the total, where
    //    dX = diffX * cos(theta) + diffY * sin(theta)
    //    dY = diffY * cos(theta) - diffX * sin(theta)
    auto addToTotal = [&](int multX, int multY, bool cosFirst) {
        auto cosPart = [&](std::string reg) {
            multiplyAddLow("playerX", diffBits, reg, trigBits, multX, total);
            multiplyAddLow("playerY", diffBits, reg, trigBits, multY, total);
        };
        auto sinPart = [&](std::string reg) {
            multiplyAddLow("playerY", diffBits, reg, trigBits, multX, total);
            multiplyAddLow("playerX", diffBits, reg, trigBits, -multY, total);
        };
        withTrig(cosFirst, cosFirst ? std::function<void(std::string)>(cosPart) : sinPart);
        withTrig(!cosFirst, cosFirst ? std::function<void(std::string)>(sinPart) : cosPart);
    };

    // First check that eY*dX - lowerLimit*dY <= 0, starting from minus one so that zero is included
    // (i.e. when both are at the same location)
    int rec = startRecording();
    subtractEnemyLoc(id);
    x(total);
    addToTotal(eY, -lowerLimit, true);
    flipIf(firstGood, totalIsNeg);

    // Then check that eY*dX - upperLimit*dY >= 0
    addToTotal(0, lowerLimit - upperLimit, false);
    add(total, 1);
    x(totalIsNeg);
    stopRecording(rec);
    flipIfAnd(regToFlip, {firstGood, totalIsNeg});
    uncomputeRecording(rec);
    ancillaFree(firstGood);
    ancillaFree(total);
    if (trig != "") {
        ancillaFree(trig);
    }

}

// Replace the location of the player with the distance to an enemy in each direction, using two 
// ancillas to keep track of the signs. This also needs to be undone afterwards
static void toEnemyDistance(int id, std::string signX, std::string signY) {
    subtractEnemyLoc(id);
    flipIfNegTC(signX, "playerX");
    flipIfNegTC(signY, "playerY");
    negIf("playerX", signX);
    negIf("playerY", signY);
}

// Flip a register if the player is within a certain distance of an enemy (in terms of x + y)
static void flipIfCloseToEnemy(std::string regToFlip, int id, int distance) {
    std::string signX = ancillaLock(1, "signX");
    std::string signY = ancillaLock(1, "signY");
    int rec = startRecording();
    toEnemyDistance(id, signX, signY);
    addSmaller("playerX", "playerY");
    stopRecording(rec);
    flipIfLessOrEqual(regToFlip, "playerX", distance);
    uncomputeRecording(rec);
    ancillaFree(signX);
    ancillaFree(signY);
}

// Check if there's a wall between the player and an enemy. First find where the enemy is, then check 
// the player location against the zones not visible from there. Returns the name of the function
static std::string functionNoVision(const Room& room, int id, std::string hasNoVision) {
    if (room.noVisionZones.size() == 0) {
        return "";
    }
    std::string name = "checkNoVision" + std::to_string(room.id) + "," + std::to_string(id);

    // Which parts of the grid aren't visible from each other part of the grid
    int gridQubits = std::ceil(std::log2(rayCastSections));
    int gridSize = 1 << gridQubits;
    std::map<int, std::vector<std::vector<int>>> notVisible;
    for (auto& zone : room.noVisionZones) {
        auto& table = notVisible[zone[0]*gridSize + zone[1]];
        table.resize(gridSize*gridSize);
        table[zone[2]*gridSize + zone[3]] = {qubitList[hasNoVision].start};
    }

    // If the enemy can't move then we already know which part it's in
    bool canMove = hasRegister("enemy" + std::to_string(id) + "X");
    std::string playerGrid = ancillaLock(2*gridQubits, "playerGrid");
    std::string enemyGrid = canMove ? ancillaLock(2*gridQubits, "enemyGrid") : "";
    int enemyGridVal = 0;
    if (!canMove) {
        for (size_t i = 0; i < room.zonesX.size(); i++) {
            if (enemies[id].startLoc[0] >= room.zonesX[i].first && enemies[id].startLoc[0] <= room.zonesX[i].second) {
                enemyGridVal += i*gridSize;
            }
        }
        for (size_t i = 0; i < room.zonesY.size(); i++) {
            if (enemies[id].startLoc[1] >= room.zonesY[i].first && enemies[id].startLoc[1] <= room.zonesY[i].second) {
                enemyGridVal += i;
            }
        }
    }

    // The functions checking the player location
    auto leaf = [&](int val) {
        if (notVisible.find(val) == notVisible.end()) {
            return std::string("");
        }
        std::string leafName = name + "Leaf" + std::to_string(val);
        beginSubroutine(leafName);
            flipFromTable(playerGrid, notVisible[val]);
        endSubroutine();
        return leafName;
    };
    std::string checkName;
    if (canMove) {
        std::vector<std::vector<int>> gridLevels;
        for (int i = qubitList[enemyGrid].start; i < qubitList[enemyGrid].end; i++) {
            gridLevels.push_back({i});
        }
        checkName = functionTree(name + "Tree", gridLevels, leaf);
    } else {
        checkName = leaf(enemyGridVal);
    }

    // Work out the locations, then do the check
    if (checkName != "") {
        beginSubroutine(name);
            auto setGrid = [&](std::string grid, std::string regX, std::string regY) {
                setValFromRanges(subreg(grid, 0, gridQubits), regX, room.zonesX);
                setValFromRanges(subreg(grid, gridQubits, 2*gridQubits), regY, room.zonesY);
            };
            int rec = startRecording();
            setGrid(playerGrid, "playerX", "playerY");
            if (canMove) {
                setGrid(enemyGrid, "enemy" + std::to_string(id) + "X", "enemy" + std::to_string(id) + "Y");
            }
            stopRecording(rec);
            callSubroutine(checkName);
            uncomputeRecording(rec);
        endSubroutine();
    }
    ancillaFree(playerGrid);
    if (canMove) {
        ancillaFree(enemyGrid);
    }
    return checkName == "" ? "" : name;

}

// Everything that an enemy does in a frame. For the actions: 0 is standing, 1 is walking, 4 is 
// shooting and 5 is being stunned. When drawing, 5 and 6 are used for if it's dead
static void enemyLogic(int id, int indexInRoom, std::string hasFired, std::string hasNoVision, std::string noVisionName, std::string isFacing) {
    const Enemy& enemy = enemies[id];
    const EnemyType& type = enemyTypes.at(enemy.name);
    std::string idString = "enemy" + std::to_string(id);
    std::string health = idString + "Health";
    std::string state = idString + "State";
    std::string pickedUp = idString + "PickedUp";

    // First see if there's a wall in the way
    int recVision = startRecording();
    if (noVisionName != "") {
        callSubroutine(noVisionName);
    }
    stopRecording(recVision);

    // Check to see if the player is facing this enemy, which only matters on the frame of the weapon 
    // animation where we actually shoot, or if the player is close to it
    int recLoc = startRecording();
    int notShootFrame = ((1 << qubitList["weaponFrame"].amount) - 1) ^ 1;
    setVal("weaponFrame", notShootFrame);
    callSubroutineIfAnd("facingEnemy" + std::to_string(id), {"inputCtrl", "weaponFrame"});
    setVal("weaponFrame", notShootFrame);
    std::string isDead = ancillaLock(1, "isDead");
    std::string isClose = ancillaLock(1, "isClose");
    flipIfCloseToEnemy(isClose, id, meleeDistance);
    stopRecording(recLoc);

    // If enemy is dead and close enough, pick up ammo
    int recDead = startRecording();
    flipIfEqual(isDead, health, 0);
    stopRecording(recDead);
    std::string newPickup = garbageLock(1);
    x(pickedUp);
    flipIfAnd(newPickup, {isDead, isClose, pickedUp});
    x(pickedUp);
    addIf("ammoBullets", 5, newPickup);
    flipIf(pickedUp, newPickup);

    // Whether we hit it, with pistol shots having a small chance to miss. We need to keep this since 
    // otherwise we couldn't tell if the enemy was already dead
    std::string wasHit = garbageLock(1);
    std::string hitShot = ancillaLock(1, "missChance");
    std::string isPunching = ancillaLock(1, "isPunching");
    int recHit = startRecording();
    flipWithChance(hitShot, 0.8);
    flipIfEqual(isPunching, "currentWeapon", 0);
    x(std::vector<std::string>{isDead, hasNoVision});
    stopRecording(recHit);
    flipIfAnd(wasHit, {hasFired, isFacing, hitShot, hasNoVision, isDead});
    flipIfAnd(wasHit, {isPunching, isFacing, isClose, hasNoVision, isDead});
    uncomputeRecording(recHit);
    ancillaFree(hitShot);
    ancillaFree(isPunching);
    uncomputeRecording(recDead);
    subtractIf(health, 1, wasHit);
    uncomputeRecording(recLoc);
    ancillaFree(isClose);

    // Everything that could affect which action to do next
    std::string wasDead = ancillaLock(1, "wasDead");
    std::string isStunned = ancillaLock(1, "isStunned");
    std::string stunChance = ancillaLock(1, "enemyStunnedRand");
    std::string shouldChange = ancillaLock(1, "shouldChangeAction");
    std::string shouldBeWalk = ancillaLock(1, "shouldBeWalk");
    std::string isReplaced = ancillaLock(1, "isReplaced");
    std::string anyReason = ancillaLock(1, "anyReason");
    int recState = startRecording();
    flipIfEqual(isDead, health, 0);
    x(wasHit);
    flipIfAnd(wasDead, {isDead, wasHit});
    x(wasHit);
    flipWithChance(stunChance, 0.7);
    flipIfAnd(isStunned, {wasHit, stunChance});
    if (!simpleRooms) {
        flipIfEqual(shouldChange, "frameCounter3", (8 - (3*indexInRoom) % 8) % 8);
        flipWithChance(shouldBeWalk, enemy.name == "imp" ? 0.85 : 0.7);
    }

    // If any of those happen then get rid of the old action, which is always 0, 1, 4 or 5
    flipIfOr(anyReason, {isDead, isStunned, hasNoVision, shouldChange});
    x(wasDead);
    flipIfAnd(isReplaced, {anyReason, wasDead});
    x(wasDead);
    stopRecording(recState);
    std::string oldState = garbageLock(2);
    int stateEnd = qubitList[state].end;
    cswap(isReplaced, stateEnd-3, qubitList[oldState].start);
    cswap(isReplaced, stateEnd-1, qubitList[oldState].start+1);

    // If it just died, start the death animation
    setValIfAnd(state, 1, {isDead, wasHit});

    // Otherwise, set the new action. If it can't see the player then it goes back to standing, i.e. 0
    x(isDead);
    setValIfAnd(state, 5, {isDead, isStunned});
    x(std::vector<std::string>{isStunned, hasNoVision});
    if (enemy.behaviour != "stationary") {
        setValIfAnd(state, 1, {isDead, isStunned, hasNoVision, shouldChange, shouldBeWalk});
    }
    x(shouldBeWalk);
    setValIfAnd(state, 4, {isDead, isStunned, hasNoVision, shouldChange, shouldBeWalk});
    x(shouldBeWalk);
    x(std::vector<std::string>{isStunned, hasNoVision});
    x(isDead);

    // If it was already dead, increase the animation counter if it's not already at the end
    std::string animationEnded = subreg(oldState, 0, 1);
    flipIfAnd(animationEnded, {wasDead, state});
    x(animationEnded);
    addIfAnd(state, 1, {wasDead, animationEnded});
    x(animationEnded);

    // Free everything
    uncomputeRecording(recState);
    ancillaFree(wasDead);
    ancillaFree(isStunned);
    ancillaFree(stunChance);
    ancillaFree(shouldChange);
    ancillaFree(shouldBeWalk);
    ancillaFree(isReplaced);
    ancillaFree(anyReason);
    uncomputeRecording(recVision);

    // Do the action, as long as it's alive
    std::string isActive = ancillaLock(1, "isActive");
    auto flipIfDoing = [&](int action) {
        int rec = startRecording();
        flipIfEqual(isDead, health, 0);
        x(isDead);
        stopRecording(rec);
        flipIfEqualIf(isActive, state, action, isDead);
        uncomputeRecording(rec);
    };

    // Walking towards the player
    if (enemy.behaviour != "stationary") {
        flipIfDoing(1);
        std::vector<std::string> enemyRegs = {idString + "X", idString + "Y"};
        std::vector<int> steps;
        for (auto& reg : enemyRegs) {
            steps.push_back((1 << enemyMoveShift) / qubitList[reg].scale);
        }

        // If we should forbid diagonal movement then move in whichever direction is furthest
        if (enemy.behaviour == "cardinal") {
            std::string moveInX = garbageLock(1);
            std::string moveBackwards = garbageLock(1);
            std::string signX = ancillaLock(1, "signX");
            std::string signY = ancillaLock(1, "signY");
            std::string xIsBigger = ancillaLock(1, "xIsBigger");
            int rec = startRecording();
            toEnemyDistance(id, signX, signY);
            flipIfLessOrEqual(xIsBigger, "playerY", "playerX");
            stopRecording(rec);
            flipIfAnd(moveInX, {isActive, xIsBigger});
            flipIfAnd(moveBackwards, {isActive, xIsBigger, signX});
            x(xIsBigger);
            flipIfAnd(moveBackwards, {isActive, xIsBigger, signY});
            x(xIsBigger);
            uncomputeRecording(rec);
            ancillaFree(signX);
            ancillaFree(signY);
            ancillaFree(xIsBigger);
            for (int axis = 0; axis < 2; axis++) {
                addIfAnd(enemyRegs[axis], -steps[axis], {isActive, moveInX, moveBackwards});
                x(moveBackwards);
                addIfAnd(enemyRegs[axis], steps[axis], {isActive, moveInX, moveBackwards});
                x(moveBackwards);
                x(moveInX);
            }

        // Otherwise, always move in both
        } else {
            std::vector<std::string> moveBackwards = {garbageLock(1), garbageLock(1)};
            std::vector<std::string> playerRegs = {"playerX", "playerY"};
            int rec = startRecording();
            subtractEnemyLoc(id);
            stopRecording(rec);
            for (int axis = 0; axis < 2; axis++) {
                flipIfAnd(moveBackwards[axis], {isActive, subreg(playerRegs[axis], 0, 1)});
            }
            uncomputeRecording(rec);
            for (int axis = 0; axis < 2; axis++) {
                addIfAnd(enemyRegs[axis], -steps[axis], {isActive, moveBackwards[axis]});
                x(moveBackwards[axis]);
                addIfAnd(enemyRegs[axis], steps[axis], {isActive, moveBackwards[axis]});
                x(moveBackwards[axis]);
            }
        }
        flipIfDoing(1);
    }

    // Shooting, with some chance and only on certain frames
    if (!playerImmortal) {
        std::string hitChance = ancillaLock(1, "hitChance");
        std::string frameValid = ancillaLock(1, "frameValid");
        std::string hitCheck = ancillaLock(1, "hitCheck");
        int rec = startRecording();
        flipIfDoing(4);
        flipWithChance(hitChance, 0.6);
        flipIfEqual(frameValid, "frameCounter3", 2);
        flipIfAnd(hitCheck, {isActive, hitChance, frameValid});
        stopRecording(rec);

        // Armor takes some of the damage. We need to keep whether they had any, since it could now be zero
        std::string hadArmor = garbageLock(1);
        flipIf(hadArmor, hitCheck);
        flipIfEqualIf(hadArmor, "armor", 0, hitCheck);
        subtractIf("health", type.damageWithArmor, hadArmor);
        subtractIf("armor", type.damageToArmor, hadArmor);
        x(hadArmor);
        addIfAnd("health", -type.damage, {hitCheck, hadArmor});
        x(hadArmor);
        uncomputeRecording(rec);
        ancillaFree(hitChance);
        ancillaFree(frameValid);
        ancillaFree(hitCheck);
    }
    ancillaFree(isActive);
    ancillaFree(isDead);

}

// Collecting any items that we're touching
static void pickupLogic(const Room& room) {

    // After something has been collected we need to keep whether it was only just collected, but those 
    // which are far enough apart can use the same qubit for this
    std::vector<std::vector<int>> groups;
    for (int id : room.pickups) {
        if (staticPickups.count(pickups[id].name) > 0) {
            continue;
        }
        auto isFar = [&](int other) {
            return std::abs(pickups[id].loc[0] - pickups[other].loc[0]) > 2*pickupDistance || std::abs(pickups[id].loc[1] - pickups[other].loc[1]) > 2*pickupDistance;
        };
        size_t group = 0;
        while (group < groups.size() && !std::all_of(groups[group].begin(), groups[group].end(), isFar)) {
            group++;
        }
        if (group == groups.size()) {
            groups.push_back({});
        }
        groups[group].push_back(id);
    }

    std::string pickedUpReady = ancillaLock(1, "ancillaPickedUpReady");
    for (auto& group : groups) {
        std::string justCollected = garbageLock(1);
        for (int id : group) {

            // Check if the user is in the location of the pickup and it's still there
            const Pickup& pickup = pickups[id];
            std::string collectedReg = "pickup" + std::to_string(id) + "Collected";
            x(collectedReg);
            flipIfNear(pickedUpReady, pickup.loc, pickupDistance, {collectedReg});
            x(collectedReg);

            // Health
            if (pickup.name == "health") {
                addIf("health", 1, pickedUpReady);

            // Med pack
            } else if (pickup.name == "health2") {
                addIf("health", 10, pickedUpReady);

            // Armor
            } else if (pickup.name == "armor") {
                addIf("armor", 1, pickedUpReady);

            // Security armor
            } else if (pickup.name == "armor2") {
                addIf("armor", 100, pickedUpReady);

            // Mega armor
            } else if (pickup.name == "armor3") {
                addIf("armor", 200, pickedUpReady);

            // Clip
            } else if (pickup.name == "clip") {
                addIf("ammoBullets", 10, pickedUpReady);

            // Shells
            } else if (pickup.name == "shells") {
                addIf("ammoShells", 10, pickedUpReady);

            // Just in case
            } else {
                std::cout << "Error - unknown pickup type: " << pickup.name << std::endl;

            }

            // Note it as collected, then since we can only be touching one of the group at once we can
            // use that to put the ancilla back to zero
            flipIf(collectedReg, pickedUpReady);
            flipIf(justCollected, pickedUpReady);
            flipIfNear(pickedUpReady, pickup.loc, pickupDistance, {justCollected});

        }
    }
    ancillaFree(pickedUpReady);

}

// How far a door can open, which is slightly less than the full height
int getDoorMax(const Wall& wall) {
    return std::abs(wall.endLoc[2] - wall.startLoc[2]) - 5;
}

// Opening/closing any doors, or pressing the elevator button
static void interactLogic(const Room& room) {
    int doorMin = 1;
    for (int id : room.interactables) {
        const Interactable& object = interactables[id];

        // If it's a door then it needs to not be currently moving
        if (object.type == "door") {
            std::string doorId = "door" + std::to_string(object.idToAffect);
            std::string canToggle = ancillaLock(1, "canToggle");
            int rec = startRecording();
            x(canToggle);
            flipIfInRange(canToggle, doorId + "Open", doorMin+2, getDoorMax(walls[object.idToAffect])-2);
            stopRecording(rec);
            flipIfNear(doorId + "IsOpening", object.loc, object.range, {"inputSpace", canToggle});
            uncomputeRecording(rec);
            ancillaFree(canToggle);

        // If it's the final elevator
        } else if (object.type == "elevator") {
            flipIfNear("elevatorPressed", object.loc, object.range, {"inputSpace"});
        }

    }
    for (int id : room.walls) {
        if (walls[id].type == "door") {
            std::string doorRegOpen = "door" + std::to_string(id) + "Open";
            std::string doorRegIsOpening = "door" + std::to_string(id) + "IsOpening";
            int step = doorSpeed / qubitList[doorRegOpen].scale;

            // Check if we're already at the end. We need to keep this, since a door that's just reached 
            // the end looks the same as one that was already there
            std::string doorAtEnd = garbageLock(1);
            std::string isLow = ancillaLock(1, "isLow");
            int rec = startRecording();
            flipIfInRange(isLow, doorRegOpen, 0, getDoorMax(walls[id]) - doorSpeed);
            x(isLow);
            stopRecording(rec);
            flipIfAnd(doorAtEnd, {doorRegIsOpening, isLow});
            uncomputeRecording(rec);
            x(doorRegIsOpening);
            rec = startRecording();
            flipIfInRange(isLow, doorRegOpen, 0, doorMin + doorSpeed - 1);
            stopRecording(rec);
            flipIfAnd(doorAtEnd, {doorRegIsOpening, isLow});
            uncomputeRecording(rec);
            ancillaFree(isLow);

            // Otherwise open or close it a bit more
            x(doorAtEnd);
            addIfAnd(doorRegOpen, -step, {doorRegIsOpening, doorAtEnd});
            x(doorRegIsOpening);
            addIfAnd(doorRegOpen, step, {doorRegIsOpening, doorAtEnd});
            x(doorAtEnd);

        }
    }
}

// Function that runs all the logic for a room 
void functionRoomLogic(std::vector<Room> rooms, std::string hasFired) {

    // This never happens at the same time as any rendering, so it can use the same ancillas 
    std::vector<std::string> renderFunctions = {"drawLine", "renderLine", "renderSprite", "renderRoom"};
    for (auto& name : renderFunctions) {
        ancillaRelease(name);
    }

    // The player is normally only in one room, so all of the rooms can use the same garbage qubits, 
    // other than those which overlap
    int garbageStart = getGarbageUsed();
    std::vector<int> garbageEnds;

    // For each room
    std::string hasNoVision = ancillaLock(1, "hasNoVision");
    std::string isFacing = ancillaLock(1, "isFacing");
    for (size_t r=0; r<rooms.size(); r++) {
        const Room& room = rooms[r];
        int roomGarbageStart = garbageStart;
        for (size_t other=0; other<r; other++) {
            if (roomsOverlap(room, rooms[other])) {
                roomGarbageStart = std::max(roomGarbageStart, garbageEnds[other]);
            }
        }
        setGarbageUsed(roomGarbageStart);

        // The function applying the z map for that room, which only matters for the drawing
        if (renderOnQubits) {
            beginSubroutine("roomZMap" + std::to_string(room.id));

                // Find the floors
                if (room.walls.size() > 0) {

                    // Create an ancilla for each bounds check
                    std::vector<std::string> floorChecks(room.walls.size());
                    for (size_t j=0; j<room.walls.size(); j++) {
                        int i = room.walls[j];
                        if (walls[i].startLoc.size() > 0 && walls[i].type == "floor") {
                            floorChecks[j] = ancillaLock(1, "ancillaFloorCheck"+std::to_string(j));
                        }
                    }

                    // Check whether the player is within the bounds for each one
                    int recFloor = startRecording();
                    for (size_t j=0; j<room.walls.size(); j++) {
                        int i = room.walls[j];
                        if (walls[i].startLoc.size() > 0 && walls[i].type == "floor") {
                            flipIfInWall(floorChecks[j], walls[i], room);
                        }
                    }
                    stopRecording(recFloor);

                    // Output every floor check
                    //for (size_t j=0; j<room.walls.size(); j++) {
                        //int i = room.walls[j];
                        //if (walls[i].startLoc.size() > 0 && walls[i].type == "floor") {
                            //outputReg("floor check " + std::to_string(i) + " (height " + std::to_string(walls[i].startLoc[2]) + ") = ", floorChecks[j], "binary");
                        //}
                    //}

                    // Get an index list sorted by the z value of each floor
                    std::vector<int> sortedFloors;
                    for (size_t j=0; j<room.walls.size(); j++) {
                        int i = room.walls[j];
                        if (walls[i].startLoc.size() > 0 && walls[i].type == "floor") {
                            sortedFloors.push_back(j);
                        }
                    }
                    //std::sort(sortedFloors.begin(), sortedFloors.end(), [&](int a, int b) {
                        //return std::abs(walls[room.walls[a]].startLoc[2]) > std::abs(walls[room.walls[b]].startLoc[2]);
                    //});

                    // Output the player's z value
                    //outputReg("playerZ = ", "playerZ", "denary");

                    // Set the z value to the lowest floor that the player is on
                    for (size_t j=0; j<sortedFloors.size(); j++) {
                        int i = room.walls[sortedFloors[j]];
                        std::vector<std::string> regsToCheck;
                        for (size_t k=0; k<j; k++) {
                            x(floorChecks[sortedFloors[k]]);
                            regsToCheck.push_back(floorChecks[sortedFloors[k]]);
                        }
                        regsToCheck.push_back(floorChecks[sortedFloors[j]]);
                        setValTCIfAnd("playerZ", playerStartZ, regsToCheck);
                        setValTCIfAnd("playerZ", playerStartZ+walls[i].startLoc[2], regsToCheck);
                        for (size_t k=0; k<j; k++) {
                            x(floorChecks[sortedFloors[k]]);
                        }
                    }

                    // Output the player's z value
                    //outputReg("playerZ = ", "playerZ", "denary");

                    // Uncompute the checks
                    uncomputeRecording(recFloor);
                    for (size_t j=0; j<room.walls.size(); j++) {
                        int i = room.walls[j];
                        if (walls[i].startLoc.size() > 0 && walls[i].type == "floor") {
                            ancillaFree(floorChecks[j]);
                        }
                    }

                }

                // Head bob
                std::string deltaZ = ancillaLock(qubitList["playerX"].amount, "deltaZ");
                std::string aboveHalf = ancillaLock(1, "aboveHalf");
                int recBob = startRecording();
                flipIfGreaterOrEqual(aboveHalf, "headBob", std::pow(2, qubitList["headBob"].amount-1));
                copy("headBob", deltaZ);
                negIf(deltaZ, aboveHalf);
                addIf(deltaZ, std::pow(2, qubitList["headBob"].amount-1), aboveHalf);
                stopRecording(recBob);
                add("playerZ", deltaZ);
                uncomputeRecording(recBob);
                ancillaFree(deltaZ);
                ancillaFree(aboveHalf);

            endSubroutine();
        }

        // The functions checking if each enemy can see the player, and if the player is facing them
        std::vector<std::string> noVisionNames;
        for (int id : room.enemies) {
            noVisionNames.push_back(functionNoVision(room, id, hasNoVision));
            beginSubroutine("facingEnemy" + std::to_string(id));
                flipIfFacingEnemy(isFacing, id);
            endSubroutine();
        }

        // The function controlling the logic for that room
        beginSubroutine("roomLogic" + std::to_string(room.id));
            pickupLogic(room);
            interactLogic(room);
            for (size_t j=0; j<room.enemies.size(); j++) {
                enemyLogic(room.enemies[j], j, hasFired, hasNoVision, noVisionNames[j], isFacing);
            }
        endSubroutine();
        garbageEnds.push_back(getGarbageUsed());

    }
    ancillaFree(hasNoVision);
    ancillaFree(isFacing);
    setGarbageUsed(*std::max_element(garbageEnds.begin(), garbageEnds.end()));
    for (auto& name : renderFunctions) {
        ancillaReserveAgain(name);
    }

}

// Given a room object, process it and then render it if the user is in it
void processRoomIfInside(Room room) {
    int rec = startRecording();
    flipIfInRoom(room);
    stopRecording(rec);
    callSubroutineIfAnd("roomLogic" + std::to_string(room.id), {inRoomX, inRoomY});
    if (renderOnQubits) {
        int zMapRec = startRecording();
        callSubroutineIfAnd("roomZMap" + std::to_string(room.id), {inRoomX, inRoomY});
        stopRecording(zMapRec);
        callSubroutineIfAnd("renderRoom" + std::to_string(room.id), {inRoomX, inRoomY});
        uncomputeRecording(zMapRec);
    }
    uncomputeRecording(rec);
}
