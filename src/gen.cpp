#include <iostream>
#include <fstream>

// Local files
#include "globals.h"
#include "debug.h"
#include "registers.h"
#include "gates.h"
#include "binary.h"
#include "draw.h"
#include "levels.h"
#include "logic.h"

// Entry point
int main(int argc, char** argv) {

	// Load the level
    std::cout << "--------------------------------" << std::endl;
    initLevel();
    checkLevel();

    // Init the circuit
	initQubitList();
	addOffsets();
    h("random");
    //outputReg("random = ", "random", "binary");
    finishSection("circuit init");

    // Incremement the counters
    add("frameCounter", 1);
    //outputReg("frameCounter = ", "frameCounter", "denary");

    // Which enemies and pickups we have
    std::set<std::string> enemyTypes;
    for (auto enemy : enemies) {
        if (enemy.name.size() > 0) {
            enemyTypes.insert(enemy.name);
        }
    }
    bool pickupsExist = false;
    for (auto pickup : pickups) {
        if (pickup.name.size() > 0) {
            pickupsExist = true;
            break;
        }
    }

    // If we're not doing the drawing then there's no need for any sprites
    bool drawSprites = renderOnQubits && !simpleRooms;

    // Sprite loading
    if (drawSprites) {
        for (auto enemyType : enemyTypes) {
            for (int i=1; i<=maxSpriteHeight; i++) {
                loadPPMSheet("sprites/"+enemyType+"/"+enemyType+"-"+std::to_string(i)+".ppm", enemyType+"-"+std::to_string(i), i, i, 1);
            }
        }
    }
    if (renderOnQubits) {
        for (int i=1; i<=8; i++) {
            loadPPM("sprites/weapons/fists/fists" + std::to_string(i) + ".ppm", "fists-" + std::to_string(i));
        }
        for (int i=1; i<=8; i++) {
            loadPPM("sprites/weapons/pistol/pistol" + std::to_string(i) + ".ppm", "pistol-" + std::to_string(i));
        }
        loadPPM("sprites/ui/intro.ppm", "intro");
        loadPPM("sprites/ui/death.ppm", "death");
        loadPPM("sprites/ui/endings/ending1.ppm", "ending1");
        loadPPM("sprites/ui/endings/ending2.ppm", "ending2");
        loadPPM("sprites/ui/endings/ending3.ppm", "ending3");
        loadPPM("sprites/ui/endings/ending4.ppm", "ending4");
        loadPPM("sprites/ui/ui.ppm", "ui");
        loadPPMSheet("sprites/numbers/numbers.ppm", "numbers", 20, 20, 1);
    }
    if (pickupsExist && drawSprites) {
        for (int i=1; i<=maxSpriteHeight; i++) {
            loadPPMSheet("sprites/pickups/pickups-"+std::to_string(i)+".ppm", "pickups-"+std::to_string(i), i, i, 1);
        }
    }
    finishSection("sprite loading");

    // Ancilla definitions that need to be before main
    std::string screenCheck = ancillaLock(1, "ancillaScreenCheck");
    lockRoomFlags();

    // Function/gate defs
    if (renderOnQubits) {
        functionRenderLine();
    }
    if (drawSprites) {
        for (auto enemyType : enemyTypes) {
            std::cout << "creating function for enemy type " << enemyType << std::endl;
            functionRenderEnemy(enemyType, "enemyDrawX", "enemyDrawY", "enemyDrawZ", {0,maxFrame,0,maxAction});
        }
        if (pickupsExist) {
            functionRenderEnemy("pickups", "enemyDrawX", "enemyDrawY", "enemyDrawZ", {0,7,0,2});
        }
    }
    finishSection("function defs");

    if (renderOnQubits) {

        // Wrap the intro in a function
        beginSubroutine("intro");
            beginMainOnly();
                drawSprite("intro", 0, 0);
            endMainOnly();
        endSubroutine();

        // Wrap the death screen in a function
        beginSubroutine("death");
            beginMainOnly();
                //outputReg("drawing death screen", "ancillaScreenCheck", "binary");
                drawSprite("death", 0, 0);
            endMainOnly();
        endSubroutine();

        // Wrap the ending in a function
        beginSubroutine("ending");
            beginMainOnly();

                // Pick one of the endings at "random"
                std::string ancillaEnding = ancillaLock(1);
                //outputReg("playerX = ", "playerX", "binary");
                //outputReg("playerY = ", "playerY", "binary");
                std::string rand1 = subreg("playerX", qubitList["playerX"].amount-1, qubitList["playerX"].amount);
                std::string rand2 = subreg("playerY", qubitList["playerY"].amount-1, qubitList["playerY"].amount);
                //outputReg("rand1 = ", rand1, "binary");
                //outputReg("rand2 = ", rand2, "binary");

                // Ending 11
                flipIfAnd(ancillaEnding, {rand1, rand2});
                drawSprite("ending1", 0, 0, ancillaEnding);
                flipIfAnd(ancillaEnding, {rand1, rand2});

                // Ending 01
                x(rand1);
                flipIfAnd(ancillaEnding, {rand1, rand2});
                drawSprite("ending2", 0, 0, ancillaEnding);
                flipIfAnd(ancillaEnding, {rand1, rand2});
                x(rand1);

                // Ending 10
                x(rand2);
                flipIfAnd(ancillaEnding, {rand1, rand2});
                drawSprite("ending3", 0, 0, ancillaEnding);
                flipIfAnd(ancillaEnding, {rand1, rand2});
                x(rand2);

                // Ending 00
                x(rand1);
                x(rand2);
                flipIfAnd(ancillaEnding, {rand1, rand2});
                drawSprite("ending4", 0, 0, ancillaEnding);
                flipIfAnd(ancillaEnding, {rand1, rand2});
                x(rand2);
                x(rand1);

                // Free the ancilla
                ancillaFree(ancillaEnding);

            endMainOnly();
        endSubroutine();

    }

    // The movement, including checking for any walls
    functionMovement(level);
    std::string hasFired = garbageLock(1);

    // For each room, create the function and then run if them if inside
    for (size_t i=0; i<level.size(); i++) {
        std::cout << "Generating render function for room with id " << level[i].id << " at loc " << i << std::endl;
        if (renderOnQubits) {
            functionRenderRoom(level[i]);
        }
    }
    functionRoomLogic(level, hasFired);

    // Wrap main in a function
    beginSubroutine("main");

        // Turning, as long as alt isn't pressed
        std::string shouldTurn = ancillaLock(1, "ancillaShouldTurn");
        for (std::string key : {"inputLeft", "inputRight"}) {
            x("inputAlt");
            flipIfAnd(shouldTurn, {key, "inputAlt"});
            for (int i=0; i<turnSpeed; i++) {
                if (key == "inputLeft") {
                    addWrappedIf("playerAngle", 1, shouldTurn, 0, 361);
                } else {
                    subtractWrappedIf("playerAngle", 1, shouldTurn, 0, 361);
                }
            }
            flipIfAnd(shouldTurn, {key, "inputAlt"});
            x("inputAlt");
        }
        ancillaFree(shouldTurn);
        finishSection("turning");

        // Movement
        callSubroutine("movement");
        finishSection("movement");

        // If drawing, this is needed by everything. The logic otherwise does this only when needed
        if (renderOnQubits) {
            setCosAndSin("playerAngle", "cosTheta", "sinTheta", leftShift);
            finishSection("sin and cos calc");
        }

        // Head bob
        std::string someMovement = ancillaLock(1);
        std::string leftOrRight = ancillaLock(1);
        std::string isStrafing = ancillaLock(1);
        int recBob = startRecording();
        flipIfOr(leftOrRight, {"inputLeft", "inputRight"});
        flipIfAnd(isStrafing, {leftOrRight, "inputAlt"});
        flipIfOr(someMovement, {"inputUp", "inputDown", isStrafing});
        stopRecording(recBob);
        addIf("headBob", 1, someMovement);
        uncomputeRecording(recBob);
        ancillaFree(someMovement);
        ancillaFree(leftOrRight);
        ancillaFree(isStrafing);

        // Debug output
        if (debugRender) {
            outputReg("----------------------------------------------");
            outputReg("playerAngle = ", "playerAngle", "denary");
            outputReg("playerX = ", "playerX", "denaryTC");
            outputReg("playerY = ", "playerY", "denaryTC");
            if (renderOnQubits) {
                outputReg("playerZ = ", "playerZ", "denaryTC");
            }
        }

        // Weapon frame update. The animation only runs if weaponFrameI is on, which is turned off once
        // it's back to the first frame
        std::string animationEnded = garbageLock(1);
        flipIfEqual(animationEnded, "weaponFrame", (1 << qubitList["weaponFrame"].amount) - 1);
        addIf("weaponFrame", 1, "weaponFrameI");
        flipIf("weaponFrameI", animationEnded);

        // Change weapon
        std::string shouldClear = ancillaLock(1, "ancillaShouldClearWeapon");
        std::string switchToPistol = ancillaLock(1, "ancillaSwitchToPistol");
        int recWeapon = startRecording();
        x("input1");
        flipIfAnd(switchToPistol, {"input1", "input2"});
        x("input1");
        flipIfOr(shouldClear, {"input1", "input2"});
        stopRecording(recWeapon);
        clearIf("currentWeapon", shouldClear);
        setValIf("currentWeapon", 1, switchToPistol);
        uncomputeRecording(recWeapon);
        ancillaFree(shouldClear);
        ancillaFree(switchToPistol);
        finishSection("weapon swapping");

        // If we shot, start the animation
        std::string weaponCorrect = ancillaLock(1, "weaponCorrect");
        std::string frameIsNew = ancillaLock(1, "frameIsNew");
        std::string frameIsGood = ancillaLock(1, "frameIsGood");
        std::string noAmmo = ancillaLock(1, "noAmmo");
        int recShoot = startRecording();
        flipIfEqual(frameIsNew, "weaponFrame", 0);
        flipIfEqual(frameIsGood, "weaponFrame", 1);
        flipIfEqual(noAmmo, "ammoBullets", 0);
        x(noAmmo);
        stopRecording(recShoot);
        flipIfEqual(weaponCorrect, "currentWeapon", 0);
        flipIfAnd("weaponFrameI", {"inputCtrl", frameIsNew, weaponCorrect});
        flipIfEqual(weaponCorrect, "currentWeapon", 0);
        flipIfEqual(weaponCorrect, "currentWeapon", 1);
        flipIfAnd("weaponFrameI", {"inputCtrl", frameIsNew, weaponCorrect, noAmmo});

        // On the next frame of the animation, actually fire, even if the key has since been released.
        // We need to keep this since if there's no ammo left then we couldn't tell if this was the 
        // last shot
        flipIfAnd(hasFired, {frameIsGood, weaponCorrect, noAmmo});
        flipIfEqual(weaponCorrect, "currentWeapon", 1);
        uncomputeRecording(recShoot);
        subtractIf("ammoBullets", 1, hasFired);
        ancillaFree(weaponCorrect);
        ancillaFree(frameIsNew);
        ancillaFree(frameIsGood);
        ancillaFree(noAmmo);
        finishSection("shooting");

        // For each room, run it if inside
        for (size_t i=0; i<level.size(); i++) {
            std::cout << "Processing room with id " << level[i].id << " at loc " << i << std::endl;
            processRoomIfInside(level[i]);
        }
        finishSection("room drawing and logic");

        // Make sure the player's armor is at least 0. If it's negative then the upper bits are all one, 
        // whilst the lower bits are never all zero so can be used to put the ancilla back to zero
        int armorSize = 1 << qubitList["armor"].amount;
        int lowBits = 1;
        while ((1 << lowBits) <= qubitList["armor"].maxLoss) {
            lowBits++;
        }
        std::string armorIsNeg = ancillaLock(1, "ancillaArmorIsNeg");
        std::string armorHigh = subreg("armor", 0, qubitList["armor"].amount-lowBits);
        std::string armorLow = subreg("armor", qubitList["armor"].amount-lowBits, qubitList["armor"].amount);
        flipIfGreaterOrEqual(armorIsNeg, "armor", armorSize - qubitList["armor"].maxLoss);
        flipIf(armorHigh, armorIsNeg);
        std::string oldArmor = garbageLock(lowBits);
        for (int i=0; i<lowBits; i++) {
            cswap(armorIsNeg, qubitList[armorLow].start+i, qubitList[oldArmor].start+i);
        }
        flipIfOr(armorIsNeg, {oldArmor});
        ancillaFree(armorIsNeg);

        // All static draw calls on the main core
        if (renderOnQubits) {
            beginMainOnly();

                // Draw the weapon
                std::string ancillaBinaryWeaponDraw = ancillaLock(1);
                std::string ancillaWeaponFrameCheck = ancillaLock(1);
                std::string ancillaWeaponOverall = ancillaLock(1);
                flipIfEqual(ancillaBinaryWeaponDraw, "currentWeapon", 0);
                for (int i=1; i<=8; i++) {
                    flipIfEqual(ancillaWeaponFrameCheck, "weaponFrame", i-1);
                    flipIfAnd(ancillaWeaponOverall, {ancillaBinaryWeaponDraw, ancillaWeaponFrameCheck});
                    drawSprite("fists-"+std::to_string(i), 105, 126, ancillaWeaponOverall);
                    flipIfAnd(ancillaWeaponOverall, {ancillaBinaryWeaponDraw, ancillaWeaponFrameCheck});
                    flipIfEqual(ancillaWeaponFrameCheck, "weaponFrame", i-1);
                }
                flipIfEqual(ancillaBinaryWeaponDraw, "currentWeapon", 0);
                flipIfEqual(ancillaBinaryWeaponDraw, "currentWeapon", 1);
                for (int i=1; i<=8; i++) {
                    flipIfEqual(ancillaWeaponFrameCheck, "weaponFrame", i-1);
                    flipIfAnd(ancillaWeaponOverall, {ancillaBinaryWeaponDraw, ancillaWeaponFrameCheck});
                    drawSprite("pistol-"+std::to_string(i), 135, 101, ancillaWeaponOverall);
                    flipIfAnd(ancillaWeaponOverall, {ancillaBinaryWeaponDraw, ancillaWeaponFrameCheck});
                    flipIfEqual(ancillaWeaponFrameCheck, "weaponFrame", i-1);
                }
                flipIfEqual(ancillaBinaryWeaponDraw, "currentWeapon", 1);
                ancillaFree(ancillaBinaryWeaponDraw);
                ancillaFree(ancillaWeaponFrameCheck);
                ancillaFree(ancillaWeaponOverall);
                finishSection("weapon drawing");

                // Draw the ui
                drawSprite("ui", 0, 169);
                drawNumber("ammoBullets", 37, 169, true);  
                drawNumber("health", 72, 169, true);
                drawNumber("armor", 170, 169, true);
                drawNumber("ammoBullets", 235, 166, false);
                drawNumber("ammoShells", 235, 172, false);
                finishSection("ui");

            endMainOnly();
        }

        // Uncompute the cos and sin of the angle
        if (renderOnQubits) {
            setCosAndSin("playerAngle", "cosTheta", "sinTheta", leftShift);
            finishSection("cos sin uncompute");
        }

    endSubroutine();

    // Leave the intro if we've ever pressed space
    clearIf("postIntro", "inputSpace");
    flipIf("postIntro", "inputSpace");

    // Finish if we've ever pressed the elevator button
    flipIf("postMain", "elevatorPressed");

    // Finish if we've ever died, i.e. if the health is zero or negative
    flipIfGreaterOrEqual("postLife", "health", (1 << qubitList["health"].amount) - qubitList["health"].maxLoss);
    flipIfEqual("postLife", "health", 0);

    // Run the intro if not post intro, not died, not post main
    if (renderOnQubits) {
        x("postIntro");
        x("postMain");
        x("postLife");
        flipIfAnd(screenCheck, {"postIntro", "postMain", "postLife"});
        callSubroutineIf("intro", "ancillaScreenCheck");
        flipIfAnd(screenCheck, {"postIntro", "postMain", "postLife"});
        x("postLife");
        x("postMain");
        x("postIntro");

        // Run the ending if we're post main, post intro, not died
        x("postLife");
        flipIfAnd(screenCheck, {"postIntro", "postMain", "postLife"});
        callSubroutineIf("ending", "ancillaScreenCheck");
        flipIfAnd(screenCheck, {"postIntro", "postMain", "postLife"});
        x("postLife");
    }

    // Run the main routine if we're post intro, not died, not post main
    x("postMain");
    x("postLife");
    flipIfAnd(screenCheck, {"postIntro", "postMain", "postLife"});
    callSubroutineIf("main", "ancillaScreenCheck");
    flipIfAnd(screenCheck, {"postIntro", "postMain", "postLife"});
    x("postLife");
    x("postMain");

    // Run the death screen if we've died, past the intro, not post main
    if (renderOnQubits) {
        x("postMain");
        flipIfAnd(screenCheck, {"postIntro", "postMain", "postLife"});
        callSubroutineIf("death", "ancillaScreenCheck");
        flipIfAnd(screenCheck, {"postIntro", "postMain", "postLife"});
        x("postMain");
    }

	// Final uncomputation
    freeRoomFlags();
    ancillaFree(screenCheck);
	addOffsets();
    finishSection("final uncomputation");

    // Run optimisations
    if (optimizeGates) {
        optimize();
    }

    // Run checks
    if (unusedChecks) {
        checkForUnusedFunctions();
        checkForUnusedQubits();
    }
    
	return writeCircuit(renderOnQubits ? "quandoom_full.qasm" : "quandoom_partial.qasm");

}

