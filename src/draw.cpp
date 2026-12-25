#include "draw.h"
#include "binary.h"
#include "debug.h"
#include "gates.h"
#include "registers.h"
#include <iostream>
#include <fstream>
#include <map>
#include <functional>

// How many pixels of a sprite to deal with at once
const int spriteBlockSize = 16;

// Convert a pixel coordinate to a qubit number
int screenToQubit(int x, int y) {
	if (x < 0 || x >= 320 || y < 0 || y >= 200) {
		std::cout << "Error: Tried to access pixel outside of screen: (" << x << ", " << y << ")\n";
	}
	return nonScreenQubits + x + y * 320;
}

// Round a double to an int
int roundInt(double x) {
    return int(x + 0.5);
}

// Draw a pixel, optionally only if an ancilla is true
void drawPixel(int xCoord, int yCoord, std::string ancillaIf) {
	if (ancillaIf.size() == 0) {
		x(screenToQubit(xCoord, yCoord));
	} else {
		cx(ancillaIf, screenToQubit(xCoord, yCoord));
	}
}

// Draw a pixel, optionally only if an ancilla is true
void drawPixels(std::vector<std::pair<int, int>> points, std::string ancillaIf) {
    std::vector<int> ancillaIfQubits;
    for (int i=qubitList[ancillaIf].start; i<qubitList[ancillaIf].end; i++) {
        ancillaIfQubits.push_back(i);
    }
    std::vector<int> pointsQubits;
    for (auto& [x, y] : points) {
        pointsQubits.push_back(screenToQubit(x, y));
    }
    if (ancillaIf.size() == 0) {
        x(pointsQubits);
    } else {
        cx(ancillaIfQubits, pointsQubits);
    }
}

// Draw a pixel, optionally only if an ancilla is true
void drawPixels(std::set<std::pair<int, int>> points, std::string ancillaIf) {
    std::vector<int> ancillaIfQubits;
    for (int i=qubitList[ancillaIf].start; i<qubitList[ancillaIf].end; i++) {
        ancillaIfQubits.push_back(i);
    }
    std::vector<int> pointsQubits;
    for (auto& [x, y] : points) {
        pointsQubits.push_back(screenToQubit(x, y));
    }
    if (ancillaIf.size() == 0) {
        x(pointsQubits);
    } else {
        cx(ancillaIfQubits, pointsQubits);
    }
}

// Draw a line known at compile time
void drawLine(int x1, int y1, int x2, int y2) {
	std::set<std::pair<int, int>> points;
	if (x2 == x1) {
		if (y2 > y1) {
			for (int y = y1; y <= y2; y++) {
                points.insert({x1, y});
			}
		} else {
			for (int y = y2; y <= y1; y++) {
                points.insert({x1, y});
			}
		}
	} else {
		double grad = double(y2 - y1) / double(x2 - x1);
		if (x2 > x1) {
			for (int x = x1; x <= x2; x++) {
				int y = y1 + grad * (x - x1);
				points.insert({x, y});
			}
		} else {
			for (int x = x2; x <= x1; x++) {
				int y = y2 + grad * (x - x2);
				points.insert({x, y});
			}
		}
	}
    drawPixels(points);
}

// Draw a sprite, optionally only if an ancilla is true
void drawSprite(std::vector<std::vector<bool>> sprite, int x, int y, std::string ancillaIf) {
    std::vector<std::pair<int, int>> points;
	for (size_t i = 0; i < sprite.size(); i++) {
		for (size_t j = 0; j < sprite[i].size(); j++) {
			if (sprite[i][j]) {
                points.push_back({x + i, y + j});
			}
		}
	}
    drawPixels(points, ancillaIf);
}

// Draw a sprite, optionally only if an ancilla is true
void drawSprite(std::string spriteName, int x, int y, std::string ancillaIf) {
    std::vector<std::pair<int, int>> points;
    if (spriteList.find(spriteName) == spriteList.end()) {
        std::cout << "Error: Sprite " << spriteName << " not found\n";
        return;
    }
    std::vector<std::vector<bool>> sprite = spriteList[spriteName];
	for (size_t i = 0; i < sprite.size(); i++) {
		for (size_t j = 0; j < sprite[i].size(); j++) {
			if (sprite[i][j]) {
                points.push_back({x + i, y + j});
			}
		}
	}
    drawPixels(points, ancillaIf);
}

// Load a sprite from a PPM file
// Based on this http://josiahmanson.com/prose/optimize_ppm/
void ignoreComment(std::ifstream &f) {
    char linebuf[1024];
    char ppp;
    while (ppp = f.peek(), ppp == '\n' || ppp == '\r') {
        f.get();
	}
    if (ppp == '#') {
        f.getline(linebuf, 1023);
	}
}
std::vector<std::vector<bool>> loadPPM(const std::string &name) {
    if (!std::ifstream(name.c_str())) {
        std::cout << "Error: File " << name << " not found\n";
        return {};
    }
	std::ifstream f(name.c_str(), std::ios::binary);
	std::string s;
	ignoreComment(f);
    f >> s;
	ignoreComment(f);
	int w = 0;
	int h = 0;
    int bits = 0;
    f >> w >> h;
    if (s == "P4") {
        f.get();
    } else {
	    ignoreComment(f);
        f >> bits;
	    ignoreComment(f);
    }
	std::vector<bool> img(w*h, false);
	if (s == "P4") {
        // One bit per pixel with each row padded to a whole byte, as used in the releases. Here a zero is white
        std::vector<char> row((w+7)/8);
        for (int y = 0; y < h; y++) {
            f.read(row.data(), row.size());
            for (int x = 0; x < w; x++) {
                img[y*w + x] = !((row[x/8] >> (7 - x%8)) & 1);
            }
        }
	} else if (s == "P6") {
		for (size_t i = 0; i < img.size(); i++) {
			char r, g, b;
			f >> r >> g >> b;
			if (r != 0 || g != 0 || b != 0) {
				img[i] = true;
			}
		}
	} else {
		for (size_t i = 0; i < img.size(); i++) {
			int r, g, b;
			f >> r >> g >> b;
			if (r != 0 || g != 0 || b != 0) {
				img[i] = true;
			}
		}
	}
    f.close();
	std::vector<std::vector<bool>> img2D(w, std::vector<bool>(h, false));
	for (size_t i = 0; i < img.size(); i++) {
		img2D[i%w][i/w] = img[i];
	}
	return img2D;
}

// Load a sprite from a PPM file and store it in the global sprite list
void loadPPM(std::string filename, std::string nameToStore) {
    std::vector<std::vector<bool>> sprite = loadPPM(filename);
    spriteList[nameToStore] = sprite;
}

// Load a spritesheet from a PPM file and store it in the global sprite list
void loadPPMSheet(std::string filename, std::string nameToStore, int spriteWidth, int spriteHeight, int gap) {
    if (!std::ifstream(filename.c_str())) {
        std::cout << "Error: File " << filename << " not found\n";
        return;
    }
    std::vector<std::vector<bool>> sheet = loadPPM(filename);
    if (spriteWidth == 60 || nameToStore == "numbers") {
        std::cout << "processing spritesheet of size " << sheet.size() << " x " << sheet[0].size() << " with name " << nameToStore << std::endl;
        std::cout << "sprite size: " << spriteWidth << " x " << spriteHeight << std::endl;
        std::cout << "gap between sprites: " << gap << std::endl;
    }
    int numAdded = 0;
    for (size_t i = 0; i < sheet.size(); i += spriteWidth + gap) {
        for (size_t j = 0; j < sheet[i].size(); j += spriteHeight + gap) {
            std::vector<std::vector<bool>> sprite;
            for (int k = 0; k < spriteWidth; k++) {
                std::vector<bool> row;
                for (int l = 0; l < spriteHeight; l++) {
                    row.push_back(sheet[i+k][j+l]);
                }
                sprite.push_back(row);
            }
            if (spriteWidth > 60) {
                int numToRemove = spriteWidth - 60;
                int every = std::max(2, spriteWidth / numToRemove);
                for (int k = 0; k < spriteWidth; k++) {
                    for (int l = 0; l < spriteHeight; l++) {
                        if (k % every == 0 || l % every == 0) {
                            sprite[k][l] = false;
                        }
                    }
                }
            }
            int indX = i/(spriteWidth+gap);
            int indY = j/(spriteHeight+gap);
            if (nameToStore == "numbers") {
                std::string spriteName = nameToStore + "-" + std::to_string(indX) + "-" + std::to_string(indY);
                spriteList[spriteName] = sprite;
            } else {
                std::string nameWithoutSize = nameToStore.substr(0, nameToStore.find("-"));
                std::string sizeString = nameToStore.substr(nameToStore.find("-")+1);
                std::string spriteName = nameWithoutSize + "-" + std::to_string(indX) + "-" + std::to_string(indY) + "-" + sizeString;
                spriteList[spriteName] = sprite;
            }
            numAdded++;
        }
    }
    if (spriteWidth == 60 || nameToStore == "numbers") {
        std::cout << "loaded " << numAdded << " sprites from this sheet" << std::endl;
    }
}

// Draw a number, known at compile time, optionally only if an ancilla is true
void drawNumber(int num, int x, int y, bool isBig, std::string ancilla) {
	std::vector<int> digits = toDenary(num);
	for (size_t i = 0; i < digits.size(); i++) {
		std::string sprite;
        int width = 0;
		if (isBig) {
			sprite = "numbers-" + std::to_string(digits[i]) + "-0";
            width = 10;
		} else {
			sprite = "numbers-" + std::to_string(digits[i]) + "-1";
            width = 3;
		}
		drawSprite(sprite, x + i * (1 + width), y, ancilla);
	}
}

// Draw one of the numbers based on the value of a register
void drawNumber(std::string num, int x, int y, bool isBig) {
	int numDigits = 3;
    std::string binaryReg = ancillaLock(1);
    std::vector<std::string> smallRegs;
    for (int i = 0; i < numDigits; i++) {
        smallRegs.push_back(ancillaLock(4));
    }
    std::vector<std::vector<int>> digitTable(std::pow(2, qubitList[num].amount));
    for (int i = qubitList[num].min; i < qubitList[num].max; i++) {
        std::vector<int> denaryVal = toDenary(i, numDigits);
        for (size_t j = 0; j < denaryVal.size(); j++) {
            std::vector<int> qubits = qubitsForValue(smallRegs[j], denaryVal[j]);
            digitTable[i].insert(digitTable[i].end(), qubits.begin(), qubits.end());
        }
    }
    flipFromTable(num, digitTable);
	for (int j = 0; j < numDigits; j++) {
		for (int i = 0; i <= 9; i++) {
            flipIfEqual(binaryReg, smallRegs[j], i);
            std::string sprite;
            int width;
            if (isBig) {
                sprite = "numbers-" + std::to_string(i) + "-0";
                width = 8;
            } else {
                sprite = "numbers-" + std::to_string(i) + "-1";
                width = 3;
            }
			drawSprite(sprite, x + j * (1 + width), y, binaryReg);
            flipIfEqual(binaryReg, smallRegs[j], i);
		}
	}
    flipFromTable(num, digitTable);
    ancillaFree(binaryReg);
    for (int i = 0; i < numDigits; i++) {
        ancillaFree(smallRegs[i]);
    }
}

// Create a tree of functions, each checking a bit more of a number and then calling the next. 
// The levels start from the most significant part, each being either a single qubit or four qubits 
// where the first is on if the next two bits are 00, the second if 01, etc.
// The leaf function should return the name of the function to call for a given number, or an empty 
// string if nothing should happen, in which case that part of the tree isn't created.
std::string functionTree(std::string name, const std::vector<std::vector<int>>& levels, const std::function<std::string(int)>& leaf, size_t level, int val) {
    if (level == levels.size()) {
        return leaf(val);
    }

    // Create everything lower down first
    int numOptions = levels[level].size() == 1 ? 2 : 4;
    std::vector<std::string> children;
    bool anyChildren = false;
    for (int i = 0; i < numOptions; i++) {
        children.push_back(functionTree(name + std::to_string(i), levels, leaf, level+1, val*numOptions + i));
        anyChildren = anyChildren || children[i] != "";
    }
    if (!anyChildren) {
        return "";
    }

    // Call the correct one
    beginSubroutine(name);
        if (numOptions == 2) {
            int qubit = levels[level][0];
            if (children[1] != "") {
                callSubroutineIf(children[1], qubit);
            }
            if (children[0] != "") {
                x(qubit);
                callSubroutineIf(children[0], qubit);
                x(qubit);
            }
        } else {
            for (int i = 0; i < numOptions; i++) {
                if (children[i] != "") {
                    callSubroutineIf(children[i], levels[level][i]);
                }
            }
        }
    endSubroutine();
    return name;

}

// Create a function to draw a pixel, top level
void functionDrawPixel(std::string xReg, std::string yReg, std::string regName) {

    // Make sure it's only defined once
    if (subroutineNameToIndex.find("drawPixel"+regName) != subroutineNameToIndex.end()) {
        std::cout << "Function drawPixel already defined, skipping" << std::endl;
        return;
    }

    // The final three x bits are all done at once
    std::cout << "Creating draw pixel functions..." << std::endl;
    int numAtOnce = 3;
    std::vector<std::vector<int>> levels;
    for (int i = qubitList[yReg].start; i < qubitList[yReg].end; i++) {
        levels.push_back({i});
    }
    for (int i = qubitList[xReg].start; i < qubitList[xReg].end - numAtOnce; i++) {
        levels.push_back({i});
    }
    int numHighX = 1 << (qubitList[xReg].amount - numAtOnce);
    std::string lowX = subreg(xReg, qubitList[xReg].amount - numAtOnce, qubitList[xReg].amount);
    std::string name = "drawPixel" + regName;
    functionTree(name, levels, [&](int val) {
        int yVal = val / numHighX;
        int xStart = (val % numHighX) << numAtOnce;
        if (xStart >= screenWidth || yVal >= screenHeight - barHeight) {
            return std::string("");
        }
        std::vector<std::vector<int>> toFlip(1 << numAtOnce);
        for (int i = 0; i < int(toFlip.size()) && xStart + i < screenWidth; i++) {
            toFlip[i] = {screenToQubit(xStart + i, yVal)};
        }
        std::string leafName = name + "Leaf" + std::to_string(xStart) + "," + std::to_string(yVal);
        beginSubroutine(leafName);
            flipFromTable(lowX, toFlip);
        endSubroutine();
        return leafName;
    });

}

// Draw a pixel based on the values of some registers
void drawPixel(std::string name) {
    callSubroutine("drawPixel" + name);
}

// Draw a pixel based on the values of some registers if another register
void drawPixelIf(std::string name, std::string regToCheck) {
    callSubroutineIf("drawPixel" + name, regToCheck);
}

// Draw a pixel based on the values of some registers if the values are in range
void drawPixelIfValid(std::string name, std::string xCoord, int minX, int maxX, std::string yCoord, int minY, int maxY) {
    std::string allInRange = ancillaLock(4, "ancillaAllInRange");
    std::string xGreaterThanMin = subreg(allInRange, 0, 1);
    std::string xLessThanMax = subreg(allInRange, 1, 2);
    std::string yGreaterThanMin = subreg(allInRange, 2, 3);
    std::string yLessThanMax = subreg(allInRange, 3, 4);
    int rec = startRecording();
    flipIfGreaterOrEqualTC(xGreaterThanMin, xCoord, minX);
    flipIfLessOrEqualTC(xLessThanMax, xCoord, maxX);
    flipIfGreaterOrEqualTC(yGreaterThanMin, yCoord, minY);
    flipIfLessOrEqualTC(yLessThanMax, yCoord, maxY);
    stopRecording(rec);
    callSubroutineIf("drawPixel" + name, allInRange);
    uncomputeRecording(rec);
    ancillaFree(allInRange);
}

// The functions called whenever a line is drawn
void functionDrawLine(std::string startX, std::string startY, std::string endX, std::string endY) {

    // If the function is already defined, don't define it again
    if (subroutineNameToIndex.find("drawLine") != subroutineNameToIndex.end()) {
        std::cout << "Function drawLine already defined, skipping" << std::endl;
        return;
    }

    // How much buffer we need for floating point operations with ints
    std::cout << "Creating draw line functions..." << std::endl;
    int shiftBits = 5;
    int shiftAmount = std::pow(2, shiftBits);

    // Start recording the peak ancilla usage
    startPeakAncilla();

    // Define all the ancilla we need
    std::string startXLessThanEnd = ancillaLock(1, "ancillaStartXLessThanEnd");
    std::string startYLessThanEnd = ancillaLock(1, "ancillaStartYLessThanEnd");
    std::string diffYGreaterThanX = ancillaLock(1, "ancillaDiffYGreaterThanX");
    std::string subX = ancillaLock(qubitList[endX].amount+shiftBits, "ancillaSubX");
    std::string subY = ancillaLock(qubitList[endY].amount+shiftBits, "ancillaSubY");
    std::string gradient = ancillaLock(qubitList[subY].amount, "ancillaGradient");
    std::string remainder = ancillaLock(qubitList[subY].amount, "ancillaRemainder");
    std::string movingX = ancillaLock(qubitList[endX].amount+shiftBits, "ancillaMovingX");
    std::string movingY = ancillaLock(qubitList[endY].amount+shiftBits, "ancillaMovingY");
    std::string keepDrawing = ancillaLock(1, "ancillaKeepDrawing");

    // The integer parts of the current location
    std::string xSubreg = subreg(movingX, 0, qubitList[endX].amount);
    std::string ySubreg = subreg(movingY, 0, qubitList[endY].amount);

    // The gradient is never more than one, i.e. 100000 after shifting
    int gradientBits = shiftBits+1;
    std::string gradientSmall = subreg(gradient, qubitList[gradient].amount-gradientBits, qubitList[gradient].amount);

    // Create a function specifically for drawing pixels from the subregs
    std::string drawPixelName = "DrawLine";
    functionDrawPixel(xSubreg, ySubreg, drawPixelName);

    // Third level subroutines, for each of the possible directions
    for (bool xIncreasing : {true, false}) {
        for (bool yIncreasing : {true, false}) {
            for (bool isSteep : {true, false}) {
                std::string name = "drawLine";
                name += xIncreasing ? ",X<X" : ",X>X";
                name += yIncreasing ? ",Y<Y" : ",Y>Y";
                name += isSteep ? ",X<Y" : ",X>Y";

                // Each step we move by one along the longer direction and by the gradient in the other
                std::string subLong = isSteep ? subY : subX;
                std::string subShort = isSteep ? subX : subY;
                std::string movingLong = isSteep ? movingY : movingX;
                std::string movingShort = isSteep ? movingX : movingY;
                std::string movingLongInt = isSteep ? ySubreg : xSubreg;
                bool longIncreasing = isSteep ? yIncreasing : xIncreasing;
                bool shortIncreasing = isSteep ? xIncreasing : yIncreasing;
                auto step = [&]() {
                    if (longIncreasing) {
                        add(movingLong, shiftAmount);
                    } else {
                        subtract(movingLong, shiftAmount);
                    }
                    if (shortIncreasing) {
                        addSmaller(movingShort, gradientSmall);
                    } else {
                        subtract(movingShort, gradientSmall, false);
                    }
                };

                // Whether to run each block of steps. The blocks change keepDrawing, so can't be controlled by it
                std::string blockNeeded = ancillaLock(1, "blockNeeded");
                beginSubroutine(name + ",Step");
                    step();
                    drawPixel(drawPixelName);
                endSubroutine();

                // Do a certain number of steps, stopping once we've done as many as the length of 
                // the line. These are in blocks so that everything after that can be skipped
                int stepsPerBlock = 16;
                int maxSteps = isSteep ? maxLineY : maxLineX;
                int numBlocks = maxSteps / stepsPerBlock + 1;
                int lengthBits = std::ceil(std::log2(maxSteps+1));
                std::string length = subreg(subLong, qubitList[subLong].amount-lengthBits, qubitList[subLong].amount);
                int lengthMask = (1 << lengthBits) - 1;
                for (int block = 0; block < numBlocks; block++) {
                    beginSubroutine(name + ",Block" + std::to_string(block));
                        int flipped = 0;
                        for (int i = block*stepsPerBlock+1; i <= std::min((block+1)*stepsPerBlock, maxSteps); i++) {
                            x(qubitsForValue(length, flipped ^ (~i & lengthMask)));
                            flipped = ~i & lengthMask;
                            flipIf(keepDrawing, length);
                            callSubroutineIf(name + ",Step", keepDrawing);
                        }
                        x(qubitsForValue(length, flipped));
                    endSubroutine();
                }

                // The main function
                beginSubroutine(name);
                    int rec = startRecording();
                    shiftLeft(subShort, shiftBits);
                    divide(subShort, subLong, gradient, remainder, gradientBits);
                    copy(startX, movingX);
                    copy(startY, movingY);
                    shiftLeft(movingX, shiftBits);
                    shiftLeft(movingY, shiftBits);
                    stopRecording(rec);
                    x(keepDrawing);
                    for (int block = 0; block < numBlocks; block++) {
                        flipIfGreaterOrEqual(blockNeeded, length, block*stepsPerBlock+1);
                        callSubroutineIf(name + ",Block" + std::to_string(block), blockNeeded);
                        flipIfGreaterOrEqual(blockNeeded, length, block*stepsPerBlock+1);
                    }

                    // The above always does one fewer step than the length. After one more we've 
                    // moved by exactly length and length*gradient = subShort - remainder
                    step();
                    std::string lengthFull = subreg(subLong, shiftBits, qubitList[subLong].amount);
                    if (longIncreasing) {
                        subtract(movingLongInt, lengthFull);
                    } else {
                        add(movingLongInt, lengthFull);
                    }
                    if (shortIncreasing) {
                        subtract(movingShort, subShort);
                        add(movingShort, remainder);
                    } else {
                        add(movingShort, subShort);
                        subtract(movingShort, remainder);
                    }
                    uncomputeRecording(rec);
                endSubroutine();
                ancillaFree(blockNeeded);

            }
        }
    }

    // Second level subroutines, checking which direction is longer
    for (bool xIncreasing : {true, false}) {
        for (bool yIncreasing : {true, false}) {
            std::string name = "drawLine";
            name += xIncreasing ? ",X<X" : ",X>X";
            name += yIncreasing ? ",Y<Y" : ",Y>Y";
            beginSubroutine(name);
                int rec = startRecording();
                copy(xIncreasing ? endX : startX, subX);
                subtract(subX, xIncreasing ? startX : endX, false);
                copy(yIncreasing ? endY : startY, subY);
                subtract(subY, yIncreasing ? startY : endY, false);
                flipIfLessOrEqual(diffYGreaterThanX, subX, subY);
                stopRecording(rec);
                callSubroutineIf(name + ",X<Y", diffYGreaterThanX);
                x(diffYGreaterThanX);
                callSubroutineIf(name + ",X>Y", diffYGreaterThanX);
                x(diffYGreaterThanX);
                uncomputeRecording(rec);
            endSubroutine();
        }
    }

    // First level subroutines, checking whether y is increasing
    for (std::string name : {"drawLine,X<X", "drawLine,X>X"}) {
        beginSubroutine(name);
            flipIfLessOrEqual(startYLessThanEnd, startY, endY);
            callSubroutineIf(name + ",Y<Y", startYLessThanEnd);
            x(startYLessThanEnd);
            callSubroutineIf(name + ",Y>Y", startYLessThanEnd);
            x(startYLessThanEnd);
            flipIfLessOrEqual(startYLessThanEnd, startY, endY);
        endSubroutine();
    }

    // Top level subroutine, checking whether x is increasing
    beginSubroutine("drawLine");
        flipIfLessOrEqual(startXLessThanEnd, startX, endX);
        callSubroutineIf("drawLine,X<X", startXLessThanEnd);
        x(startXLessThanEnd);
        callSubroutineIf("drawLine,X>X", startXLessThanEnd);
        x(startXLessThanEnd);
        flipIfLessOrEqual(startXLessThanEnd, startX, endX);
    endSubroutine();

    // Free all the ancillas
    ancillaFree(startXLessThanEnd);
    ancillaFree(startYLessThanEnd);
    ancillaFree(diffYGreaterThanX);
    ancillaFree(subX);
    ancillaFree(subY);
    ancillaFree(gradient);
    ancillaFree(remainder);
    ancillaFree(movingX);
    ancillaFree(movingY);
    ancillaFree(keepDrawing);

    // See how many peak ancillas we used during the function
    int ancillasUsedInFunc = stopPeakAncilla();
    std::cout << "Peak ancillas used in draw line: " << ancillasUsedInFunc << std::endl;
    ancillaReserve("drawLine");

}

// Draw a line based on the values of some registers
void drawLine() {
    callSubroutine("drawLine");
}

// Draw a line based on the values of some registers
void drawLineIf(std::string reg) {
    callSubroutineIf("drawLine", reg);
}

// Draw a line based on the values of some registers
void drawLineIfValid(std::string reg, int minX, int maxX, int minY, int maxY, std::string x1RegName, std::string y1RegName, std::string x2RegName, std::string y2RegName) {

    // The main ancilla and its subregs
    std::string allInRange = ancillaLock(8, "ancillaAllInRangeLine");
    std::string x1GreaterThanMin = subreg(allInRange, 0, 1);
    std::string x1LessThanMax = subreg(allInRange, 1, 2);
    std::string y1GreaterThanMin = subreg(allInRange, 2, 3);
    std::string y1LessThanMax = subreg(allInRange, 3, 4);
    std::string x2GreaterThanMin = subreg(allInRange, 4, 5);
    std::string x2LessThanMax = subreg(allInRange, 5, 6);
    std::string y2GreaterThanMin = subreg(allInRange, 6, 7);
    std::string y2LessThanMax = subreg(allInRange, 7, 8);
    std::string allGood = ancillaLock(1, "ancillaAllGood");

    // Some extra ancillas that I realised I needed later
    std::string x1NotEqualX2 = ancillaLock(1, "ancillaX1NotEqualX2");
    std::string y1NotEqualY2 = ancillaLock(1, "ancillaY1NotEqualY2");
    std::string notEverythingIsEqual = ancillaLock(1, "ancillaNotEverythingIsEqual");

    // Do each check
    int rec = startRecording();
    flipIfGreaterOrEqualTC(x1GreaterThanMin, x1RegName, minX);
    flipIfLessOrEqualTC(x1LessThanMax, x1RegName, maxX);
    flipIfGreaterOrEqualTC(y1GreaterThanMin, y1RegName, minY);
    flipIfLessOrEqualTC(y1LessThanMax, y1RegName, maxY);
    flipIfGreaterOrEqualTC(x2GreaterThanMin, x2RegName, minX);
    flipIfLessOrEqualTC(x2LessThanMax, x2RegName, maxX);
    flipIfGreaterOrEqualTC(y2GreaterThanMin, y2RegName, minY);
    flipIfLessOrEqualTC(y2LessThanMax, y2RegName, maxY);
    flipIfEqual(x1NotEqualX2, x1RegName, x2RegName);
    flipIfEqual(y1NotEqualY2, y1RegName, y2RegName);
    x(x1NotEqualX2);
    x(y1NotEqualY2);
    flipIfOr(notEverythingIsEqual, {x1NotEqualX2, y1NotEqualY2});

    // Flip the ancilla if all the checks passed
    flipIfAnd(allGood, {allInRange, reg, notEverythingIsEqual});

    // Draw the line if everything is good
    stopRecording(rec);
    callSubroutineIf("drawLine", allGood);
    uncomputeRecording(rec);

    // Free the ancillas
    ancillaFree(allInRange);
    ancillaFree(allGood);
    ancillaFree(x1NotEqualX2);
    ancillaFree(y1NotEqualY2);
    ancillaFree(notEverythingIsEqual);
    clearAllSubregs();

}

// Given a fixed coord, project it onto the screen relative to the player
// https://en.wikipedia.org/wiki/3D_projection
void projectCoord(std::vector<int> coord, std::string xReg, std::string yReg) {

    // Should probably be moved to be global, but eh for now it's fine

    // Define all the ancillas we need
    std::string diffX = ancillaLock(qubitsPer, "ancillaDiffX");
    std::string diffY = ancillaLock(qubitsPer, "ancillaDiffY");
    std::string diffZ = ancillaLock(qubitsPer, "ancillaDiffZ");
    std::string dX = ancillaLock(qubitsPer, "ancillaDX");
    std::string dY = ancillaLock(qubitsPer, "ancillaDY");
    std::string dZ = ancillaLock(qubitsPer, "ancillaDZ");
    std::string diffXCos = ancillaLock(qubitsPer, "ancillaDiffXCos");
    std::string diffXSin = ancillaLock(qubitsPer, "ancillaDiffXSin");
    std::string diffYCos = ancillaLock(qubitsPer, "ancillaDiffYCos");
    std::string diffYSin = ancillaLock(qubitsPer, "ancillaDiffYSin");
    std::string eYdX = ancillaLock(qubitsPer, "ancillaEYdX");
    std::string eYdZ = ancillaLock(qubitsPer, "ancillaEYdZ");
    std::string bX = ancillaLock(qubitsPer, "ancillaBX");
    std::string bY = ancillaLock(qubitsPer, "ancillaBY");
    std::string rem1 = ancillaLock(qubitsPer, "ancillaRem1");
    std::string rem2 = ancillaLock(qubitsPer, "ancillaRem2");
    int rec = startRecording();

    // diff = a - c
    setValTC(diffX, coord[0]);
    setValTC(diffY, coord[1]);
    setValTC(diffZ, coord[2]);
    subtract(diffX, "playerX");
    subtract(diffY, "playerY");
    subtract(diffZ, "playerZ");

    // dx = diffX * cos(theta) + diffY * sin(theta)
    multiply(diffX, "cosTheta", diffXCos);
    multiply(diffY, "sinTheta", diffYSin);
    copy(diffXCos, dX);
    add(dX, diffYSin);
    
    // dy = diffY * cos(theta) - diffX * sin(theta)
    multiply(diffY, "cosTheta", diffYCos);
    multiply(diffX, "sinTheta", diffXSin);
    copy(diffYCos, dY);
    subtract(dY, diffXSin);

    // dz = diffZ 
    copy(diffZ, dZ);
    shiftLeft(dZ, leftShift);
    neg(dZ);

    // bX = (eY*dX) / dY + eX
    multiply(dX, eY, eYdX);
    divideTC(eYdX, dY, bX, rem1);
    add(bX, eX);

    // bY = (eY*dZ) / dY + eZ
    multiply(dZ, eY, eYdZ);
    divideTC(eYdZ, dY, bY, rem2);
    add(bY, eZ);

    // If diffY is <= 0, don't draw
    std::string shouldDraw = ancillaLock(3, "ancillaShouldDrawPixel");
    std::string dYPositive = subreg(shouldDraw, 0, 1);
    std::string bXSmall = subreg(shouldDraw, 1, 2);
    std::string bYSmall = subreg(shouldDraw, 2, 3);
    std::string shouldDrawCombined = ancillaLock(1, "ancillaShouldDrawCombined");
    flipIfGreaterOrEqualTC(dYPositive, dY, 1);
    flipIfLessOrEqualTC(bXSmall, bX, screenWidth);
    flipIfLessOrEqualTC(bYSmall, bY, screenHeight);
    flipIf(shouldDrawCombined, shouldDraw);

    // Copy the final coord to the registers
    stopRecording(rec);
    x(shouldDrawCombined);
    setValIf(xReg, 500, shouldDrawCombined);
    setValIf(yReg, 500, shouldDrawCombined);
    x(shouldDrawCombined);
    copyTCIf(bX, xReg, shouldDrawCombined);
    copyTCIf(bY, yReg, shouldDrawCombined);

    // Uncompute everything and free all of our ancillas
    uncomputeRecording(rec);
    ancillaFree(diffX);
    ancillaFree(diffY);
    ancillaFree(diffZ);
    ancillaFree(dX);
    ancillaFree(dY);
    ancillaFree(dZ);
    ancillaFree(diffXCos);
    ancillaFree(diffXSin);
    ancillaFree(diffYCos);
    ancillaFree(diffYSin);
    ancillaFree(eYdX);
    ancillaFree(eYdZ);
    ancillaFree(bX);
    ancillaFree(bY);
    ancillaFree(rem1);
    ancillaFree(rem2);
    ancillaFree(shouldDraw);
    ancillaFree(shouldDrawCombined);

}

// Given a point in world coords, render the pixel relative to the player
void renderPoint(std::vector<int> point) {
    int rec = startRecording();
    projectCoord(point, "pixelToDrawX", "pixelToDrawY");
    stopRecording(rec);
    drawPixelIfValid("Main", "pixelToDrawX", 0, screenWidth, "pixelToDrawY", 0, screenHeight);
    uncomputeRecording(rec);
}

// The registers containing the location of each end of the line relative to the player
static const std::vector<std::string> lineEnds = {"1", "2"};
static std::string lineReg(std::string name, std::string lineEnd) {
    return "ancillaFunctionLine" + name + lineEnd;
}

// Set up the above registers as if each end was at the origin
static void startRenderingLines() {
    std::string dX1 = lineReg("DX", "1");
    std::string dY1 = lineReg("DY", "1");
    std::string dZ1 = lineReg("DZ", "1");
    std::string dZ1Scaled = lineReg("DZScaled", "1");

    // dX = -playerX * cos(theta) - playerY * sin(theta)
    multiplySubtract("playerX", "cosTheta", dX1);
    multiplySubtract("playerY", "sinTheta", dX1);

    // dY = -playerY * cos(theta) + playerX * sin(theta)
    multiply("playerX", "sinTheta", dY1);
    multiplySubtract("playerY", "cosTheta", dY1);

    // dZ = playerZ, and when scaled is multiplied by 1.6 ~= 51/32
    multiply("playerZ", 1 << leftShift, dZ1);
    multiply("playerZ", 51, dZ1Scaled);

    // Same for the other end
    copy(dX1, lineReg("DX", "2"));
    copy(dY1, lineReg("DY", "2"));
    copy(dZ1, lineReg("DZ", "2"));
    copy(dZ1Scaled, lineReg("DZScaled", "2"));

}

// Move one end of the line by some amount in world coords. Since the rotation is linear we only need 
// to add the rotated difference, which is much cheaper than starting from scratch for each line 
static void moveLineEnd(std::string lineEnd, std::vector<int> from, std::vector<int> to) {
    int diffX = to[0] - from[0];
    int diffY = to[1] - from[1];
    int diffZ = to[2] - from[2];
    multiplyAdd("cosTheta", diffX, lineReg("DX", lineEnd));
    multiplyAdd("sinTheta", diffY, lineReg("DX", lineEnd));
    multiplyAdd("cosTheta", diffY, lineReg("DY", lineEnd));
    multiplyAdd("sinTheta", -diffX, lineReg("DY", lineEnd));
    addTC(lineReg("DZ", lineEnd), -diffZ * (1 << leftShift));
    addTC(lineReg("DZScaled", lineEnd), -diffZ * 51);
}

// Roughly how expensive the above is
static int moveLineEndCost(std::vector<int> from, std::vector<int> to) {
    return 2*multiplyAddCost(to[0] - from[0]) + 2*multiplyAddCost(to[1] - from[1]) + (to[2] != from[2] ? 1 : 0);
}

// Render a number of lines, needing startRenderingLines first. The order doesn't matter, so keep 
// doing whichever is the cheapest to get to from the previous
static void renderLines(std::vector<LineToRender> lines) {
    std::vector<int> origin = {0, 0, 0};
    std::vector<int> start = origin;
    std::vector<int> end = origin;
    while (lines.size() > 0) {
        int best = 0;
        int bestCost = -1;
        for (size_t i = 0; i < lines.size(); i++) {
            int cost = moveLineEndCost(start, lines[i].start) + moveLineEndCost(end, lines[i].end);
            if (bestCost == -1 || cost < bestCost) {
                best = i;
                bestCost = cost;
            }
        }
        LineToRender line = lines[best];
        lines.erase(lines.begin() + best);
        moveLineEnd("1", start, line.start);
        moveLineEnd("2", end, line.end);
        start = line.start;
        end = line.end;

        // Things like doors might not have a fixed height
        int rec = startRecording();
        if (line.startAddZ != "") {
            multiplyAdd(line.startAddZ, -(1 << leftShift), lineReg("DZ", "1"));
            multiplyAdd(line.startAddZ, -51, lineReg("DZScaled", "1"));
        }
        if (line.endAddZ != "") {
            multiplyAdd(line.endAddZ, -(1 << leftShift), lineReg("DZ", "2"));
            multiplyAdd(line.endAddZ, -51, lineReg("DZScaled", "2"));
        }
        stopRecording(rec);
        callSubroutine("renderLine");
        uncomputeRecording(rec);
    }
    moveLineEnd("1", start, origin);
    moveLineEnd("2", end, origin);
}

// Create the function to draw a line, given the location of each end relative to the player
void functionRenderLine() {

    // Requires draw line function
    functionDrawLine("lineXScreenStart", "lineYScreenStart", "lineXScreenEnd", "lineYScreenEnd");

    // Screen settings based on the FOV
    int clipShift = 5;
    
    // The location of each end is kept from one line to the next
    for (auto& lineEnd : lineEnds) {
        ancillaLock(qubitsPer, lineReg("DX", lineEnd));
        ancillaLock(qubitsPer, lineReg("DY", lineEnd));
        ancillaLock(qubitsPer, lineReg("DZ", lineEnd));
        ancillaLock(qubitsPer, lineReg("DZScaled", lineEnd));
    }

    // Start recording the peak ancilla usage
    startPeakAncilla();

    // Define all the ancillas we need for the first
    std::string dX1 = lineReg("DX", "1");
    std::string dY1 = lineReg("DY", "1");
    std::string dZ1 = lineReg("DZ", "1");
    std::string dZ1Scaled = lineReg("DZScaled", "1");
    std::string eYdX1 = ancillaLock(qubitsPer, "ancillaEYdX1");
    std::string eYdZ1 = ancillaLock(qubitsPer, "ancillaEYdZ1");
    std::string bX1 = ancillaLock(qubitsPer, "ancillaBX1");
    std::string bY1 = ancillaLock(qubitsPer, "ancillaBY1");
    std::string rem11 = ancillaLock(qubitsPer, "ancillaRem11");
    std::string rem21 = ancillaLock(qubitsPer, "ancillaRem21");

    // Define all the ancillas we need for the second
    std::string dX2 = lineReg("DX", "2");
    std::string dY2 = lineReg("DY", "2");
    std::string dZ2 = lineReg("DZ", "2");
    std::string dZ2Scaled = lineReg("DZScaled", "2");
    std::string eYdX2 = ancillaLock(qubitsPer, "ancillaEYdX2");
    std::string eYdZ2 = ancillaLock(qubitsPer, "ancillaEYdZ2");
    std::string bX2 = ancillaLock(qubitsPer, "ancillaBX2");
    std::string bY2 = ancillaLock(qubitsPer, "ancillaBY2");
    std::string rem12 = ancillaLock(qubitsPer, "ancillaRem12");
    std::string rem22 = ancillaLock(qubitsPer, "ancillaRem22");

    // Ancillas for the clipping
    std::string outLeft1 = ancillaLock(1, "outLeft1");
    std::string outRight1 = ancillaLock(1, "outRight1");
    std::string outTop1 = ancillaLock(1, "outTop1");
    std::string outBottom1 = ancillaLock(1, "outBottom1");
    std::string outNear1 = ancillaLock(1, "outNear1");
    std::string outFar1 = ancillaLock(1, "outFar1");
    std::string outLeft2 = ancillaLock(1, "outLeft2");
    std::string outRight2 = ancillaLock(1, "outRight2");
    std::string outTop2 = ancillaLock(1, "outTop2");
    std::string outBottom2 = ancillaLock(1, "outBottom2");
    std::string outNear2 = ancillaLock(1, "outNear2");
    std::string outFar2 = ancillaLock(1, "outFar2");
    std::string out2Left1 = ancillaLock(1, "out2Left1");
    std::string out2Right1 = ancillaLock(1, "out2Right1");
    std::string out2Top1 = ancillaLock(1, "out2Top1");
    std::string out2Bottom1 = ancillaLock(1, "out2Bottom1");
    std::string out2Near1 = ancillaLock(1, "out2Near1");
    std::string out2Far1 = ancillaLock(1, "out2Far1");
    std::string out2Left2 = ancillaLock(1, "out2Left2");
    std::string out2Right2 = ancillaLock(1, "out2Right2");
    std::string out2Top2 = ancillaLock(1, "out2Top2");
    std::string out2Bottom2 = ancillaLock(1, "out2Bottom2");
    std::string out2Near2 = ancillaLock(1, "out2Near2");
    std::string out2Far2 = ancillaLock(1, "out2Far2");
    std::string needClipping = ancillaLock(1, "needClipping");
    std::string shouldDraw = ancillaLock(1, "shouldDraw");
    std::string andLeft = ancillaLock(1, "andLeft");
    std::string andRight = ancillaLock(1, "andRight");
    std::string andTop = ancillaLock(1, "andTop");
    std::string andBottom = ancillaLock(1, "andBottom");
    std::string andNear = ancillaLock(1, "andNear");
    std::string andFar = ancillaLock(1, "andFar");
    std::string tRem = ancillaLock(qubitsPer, "tRem");
    std::string tTop = ancillaLock(qubitsPer, "tTop");
    std::string tBottom = ancillaLock(qubitsPer, "tBottom");
    std::string tAdd = ancillaLock(qubitsPer, "tAdd");
    std::string tSub = subreg(tAdd, 0, qubitsPer-clipShift);
    std::string dXDiff = ancillaLock(qubitsPer, "dXDiff");
    std::string dYDiff = ancillaLock(qubitsPer, "dYDiff");
    std::string dZDiff = ancillaLock(qubitsPer, "dZDiff");
    std::string dZDiffScaled = ancillaLock(qubitsPer, "dZDiffScaled");

    std::string tRight1 = ancillaLock(qubitsPer, "tRight1");
    std::string tRight2 = ancillaLock(qubitsPer, "tRight2");
    std::string tLeft1 = ancillaLock(qubitsPer, "tLeft1");
    std::string tLeft2 = ancillaLock(qubitsPer, "tLeft2");
    std::string tTopMain1 = ancillaLock(qubitsPer, "tTopMain1");
    std::string tTopMain2 = ancillaLock(qubitsPer, "tTopMain2");
    std::string tBottomMain1 = ancillaLock(qubitsPer, "tBottomMain1");
    std::string tBottomMain2 = ancillaLock(qubitsPer, "tBottomMain2");
    std::string tNear1 = ancillaLock(qubitsPer, "tNear1");
    std::string tNear2 = ancillaLock(qubitsPer, "tNear2");
    std::string tFar1 = ancillaLock(qubitsPer, "tFar1");
    std::string tFar2 = ancillaLock(qubitsPer, "tFar2");
    std::string tSwapRight1 = ancillaLock(qubitsPer, "tSwapRight1");
    std::string tSwapRight2 = ancillaLock(qubitsPer, "tSwapRight2");
    std::string tSwapLeft1 = ancillaLock(qubitsPer, "tSwapLeft1");
    std::string tSwapLeft2 = ancillaLock(qubitsPer, "tSwapLeft2");
    std::string tSwapTop1 = ancillaLock(qubitsPer, "tSwapTop1");
    std::string tSwapTop2 = ancillaLock(qubitsPer, "tSwapTop2");
    std::string tSwapBottom1 = ancillaLock(qubitsPer, "tSwapBottom1");
    std::string tSwapBottom2 = ancillaLock(qubitsPer, "tSwapBottom2");
    std::string tSwapNear1 = ancillaLock(qubitsPer, "tSwapNear1");
    std::string tSwapNear2 = ancillaLock(qubitsPer, "tSwapNear2");
    std::string tSwapFar1 = ancillaLock(qubitsPer, "tSwapFar1");
    std::string tSwapFar2 = ancillaLock(qubitsPer, "tSwapFar2");

    // The function for when everything has been clipped
    beginSubroutine("renderLineInside");

        // bX1 = (eY*dX1) / dY1 + eX
        multiply(dX1, eY, eYdX1);
        divideTC(eYdX1, dY1, bX1, rem11);
        add(bX1, eX);

        // bX2 = (eY*dX2) / dY2 + eX
        multiply(dX2, eY, eYdX2);
        divideTC(eYdX2, dY2, bX2, rem12);
        add(bX2, eX);

        // bY1 = (eY*dZ1) / dY1 + eZ
        multiply(dZ1, eY, eYdZ1);
        divideTC(eYdZ1, dY1, bY1, rem21);
        add(bY1, eZ);

        // bY2 = (eY*dZ2) / dY2 + eZ
        multiply(dZ2, eY, eYdZ2);
        divideTC(eYdZ2, dY2, bY2, rem22);
        add(bY2, eZ);

        // Copy the final coord to the registers
        copyTC(bX1, "lineXScreenStart");
        copyTC(bY1, "lineYScreenStart");
        copyTC(bX2, "lineXScreenEnd");
        copyTC(bY2, "lineYScreenEnd");

        // Debug text
        if (debugRender) {
            outputReg("dX1 = ", dX1, "denaryTC");
            outputReg("dY1 = ", dY1, "denaryTC");
            outputReg("dZ1 = ", dZ1, "denaryTC");
            outputReg("dX2 = ", dX2, "denaryTC");
            outputReg("dY2 = ", dY2, "denaryTC");
            outputReg("dZ2 = ", dZ2, "denaryTC");
            outputReg("lineXScreenStart = ", "lineXScreenStart", "denaryTC");
            outputReg("lineYScreenStart = ", "lineYScreenStart", "denaryTC");
            outputReg("lineXScreenEnd = ", "lineXScreenEnd", "denaryTC");
            outputReg("lineYScreenEnd = ", "lineYScreenEnd", "denaryTC");
        }

    endSubroutine();

    // Things shared by all clipping subroutines
    beginSubroutine("renderLineShared");

        // Calculate the differences between the two points
        copyTC(dX2, dXDiff);
        subtract(dXDiff, dX1);
        copyTC(dY2, dYDiff);
        subtract(dYDiff, dY1);
        copyTC(dZ2, dZDiff);
        subtract(dZDiff, dZ1);
        copyTC(dZ2Scaled, dZDiffScaled);
        subtract(dZDiffScaled, dZ1Scaled);

        //outputReg("xDiff = ", dXDiff, "denaryTC");
        //outputReg("yDiff = ", dYDiff, "denaryTC");
        //outputReg("zDiff = ", dZDiff, "denaryTC");
        //outputReg("zDiff scaled = ", dZDiffScaled, "denaryTC");

    endSubroutine();

    // If need clipping and second point is out the right plane, clip
    beginSubroutine("renderLineRight2");

        if (debugRender) {
            outputReg("Clipping second point to the right");
            outputReg("x = ", dX2, "denaryTC");
            outputReg("y = ", dY2, "denaryTC");
            outputReg("z = ", dZ2, "denaryTC");
        }

        // t = (dX2 - dY2) / (dXDiff - dYDiff)
        int recTRight2 = startRecording();
        copyTC(dX2, tTop);
        subtract(tTop, dY2);
        copyTC(dXDiff, tBottom);
        subtract(tBottom, dYDiff);
        //outputReg("tTop = ", tTop, "denaryTC");
        //outputReg("tBottom = ", tBottom, "denaryTC");
        shiftLeftTC(tTop, clipShift);
        stopRecording(recTRight2);
        //outputReg("tRight before = ", tRight2, "denaryTC");
        divideTC(tTop, tBottom, tRight2, tRem);
        uncomputeRecording(recTRight2);
        //outputReg("t * 32 = ", tRight2, "denaryTC");

        // dX2 <- dX2 - t*dXDiff
        int recXRight2 = startRecording();
        multiply(dXDiff, tRight2, tAdd);
        stopRecording(recXRight2);
        //outputReg("tAdd X = ", tAdd, "denaryTC");
        //outputReg("tSub X = ", tSub, "denaryTC");
        subtractTC(dX2, tSub);
        uncomputeRecording(recXRight2);
        //outputReg("uncomuted tAdd X = ", tAdd, "denaryTC");

        // dY2 <- dX2
        swap(dY2, tSwapRight2);
        copyTC(dX2, dY2);

        // dZ2 <- dZ2 - t*dZDiff
        int recZRight2 = startRecording();
        multiply(dZDiff, tRight2, tAdd);
        stopRecording(recZRight2);
        //outputReg("tAdd Z = ", tAdd, "denaryTC");
        //outputReg("tSub Z = ", tSub, "denaryTC");
        subtractTC(dZ2, tSub);
        uncomputeRecording(recZRight2);

        //outputReg("uncomuted tAdd Z = ", tAdd, "denaryTC");
        //outputReg("uncomuted tTop = ", tTop, "denaryTC");
        //outputReg("uncomuted tBottom = ", tBottom, "denaryTC");
        //outputReg("new x = ", dX2, "denaryTC");
        //outputReg("new y = ", dY2, "denaryTC");
        //outputReg("new z = ", dZ2, "denaryTC");
        //outputReg();

    endSubroutine();
    
    // If need clipping and first point is out the right plane, clip
    beginSubroutine("renderLineRight1");

        if (debugRender) {
            outputReg("Clipping first point to the right");
            outputReg("x = ", dX1, "denaryTC");
            outputReg("y = ", dY1, "denaryTC");
            outputReg("z = ", dZ1, "denaryTC");
        }

        // t = (dX1 - dY1) / (dYDiff - dXDiff)
        int recTRight1 = startRecording();
        copyTC(dX1, tTop);
        subtract(tTop, dY1);
        copyTC(dYDiff, tBottom);
        subtract(tBottom, dXDiff);
        //outputReg("tTop = ", tTop, "denaryTC");
        //outputReg("tBottom = ", tBottom, "denaryTC");
        shiftLeftTC(tTop, clipShift);
        stopRecording(recTRight1);
        divideTC(tTop, tBottom, tRight1, tRem);
        uncomputeRecording(recTRight1);
        //outputReg("t * 32 = ", tRight1, "denaryTC");

        // dX1 <- dX1 + t*dXDiff
        int recXRight1 = startRecording();
        multiply(dXDiff, tRight1, tAdd);
        stopRecording(recXRight1);
        //outputReg("tAdd X = ", tAdd, "denaryTC");
        //outputReg("tSub X = ", tSub, "denaryTC");
        addTC(dX1, tSub);
        uncomputeRecording(recXRight1);
        //outputReg("uncomuted tAdd X = ", tAdd, "denaryTC");

        // dY1 <- dX1
        swap(dY1, tSwapRight1);
        copyTC(dX1, dY1);

        // dZ1 <- dZ1 + t*dZDiff
        int recZRight1 = startRecording();
        multiply(dZDiff, tRight1, tAdd);
        stopRecording(recZRight1);
        //outputReg("tAdd Z = ", tAdd, "denaryTC");
        //outputReg("tSub Z = ", tSub, "denaryTC");
        addTC(dZ1, tSub);
        uncomputeRecording(recZRight1);

        //outputReg("uncomuted tAdd Z = ", tAdd, "denaryTC");
        //outputReg("uncomuted tTop = ", tTop, "denaryTC");
        //outputReg("uncomuted tBottom = ", tBottom, "denaryTC");
        //outputReg("new x = ", dX1, "denaryTC");
        //outputReg("new y = ", dY1, "denaryTC");
        //outputReg("new z = ", dZ1, "denaryTC");
        //outputReg();

    endSubroutine();

    // If need clipping and second point is out the left plane, clip
    beginSubroutine("renderLineLeft2");

        if (debugRender) {
            outputReg("Clipping second point to the left");
            outputReg("x = ", dX2, "denaryTC");
            outputReg("y = ", dY2, "denaryTC");
            outputReg("z = ", dZ2, "denaryTC");
        }

        // t = (dX2 + dY2) / (dYDiff + dXDiff)
        int recTLeft2 = startRecording();
        copyTC(dX2, tTop);
        add(tTop, dY2);
        copyTC(dYDiff, tBottom);
        add(tBottom, dXDiff);
        //outputReg("tTop = ", tTop, "denaryTC");
        //outputReg("tBottom = ", tBottom, "denaryTC");
        shiftLeftTC(tTop, clipShift);
        stopRecording(recTLeft2);
        divideTC(tTop, tBottom, tLeft2, tRem);
        uncomputeRecording(recTLeft2);
        //outputReg("t * 32 = ", tLeft2, "denaryTC");

        // dX2 <- dX2 - t*dXDiff
        int recXLeft2 = startRecording();
        multiply(dXDiff, tLeft2, tAdd);
        stopRecording(recXLeft2);
        //outputReg("tAdd X = ", tAdd, "denaryTC");
        //outputReg("tSub X = ", tSub, "denaryTC");
        subtractTC(dX2, tSub);
        uncomputeRecording(recXLeft2);
        //outputReg("uncomuted tAdd X = ", tAdd, "denaryTC");

        // dY2 <- -dX2
        swap(dY2, tSwapLeft2);
        copyTC(dX2, dY2);
        neg(dY2);

        // dZ2 <- dZ2 - t*dZDiff
        int recZLeft2 = startRecording();
        multiply(dZDiff, tLeft2, tAdd);
        stopRecording(recZLeft2);
        //outputReg("tAdd Z = ", tAdd, "denaryTC");
        //outputReg("tSub Z = ", tSub, "denaryTC");
        subtractTC(dZ2, tSub);
        uncomputeRecording(recZLeft2);

        //outputReg("uncomuted tAdd Z = ", tAdd, "denaryTC");
        //outputReg("uncomuted tTop = ", tTop, "denaryTC");
        //outputReg("uncomuted tBottom = ", tBottom, "denaryTC");
        //outputReg("new x = ", dX2, "denaryTC");
        //outputReg("new y = ", dY2, "denaryTC");
        //outputReg("new z = ", dZ2, "denaryTC");
        //outputReg();

    endSubroutine();

    // If need clipping and first point is out the left plane, clip
    beginSubroutine("renderLineLeft1");

        if (debugRender) {
            outputReg("Clipping first point to the left");
            outputReg("x = ", dX1, "denaryTC");
            outputReg("y = ", dY1, "denaryTC");
            outputReg("z = ", dZ1, "denaryTC");
        }

        // t = (-dX1 - dY1) / (dYDiff + dXDiff)
        int recTLeft1 = startRecording();
        copyTC(dX1, tTop);
        neg(tTop);
        subtract(tTop, dY1);
        copyTC(dYDiff, tBottom);
        add(tBottom, dXDiff);
        //outputReg("tTop = ", tTop, "denaryTC");
        //outputReg("tBottom = ", tBottom, "denaryTC");
        shiftLeftTC(tTop, clipShift);
        stopRecording(recTLeft1);
        divideTC(tTop, tBottom, tLeft1, tRem);
        uncomputeRecording(recTLeft1);
        //outputReg("t * 32 = ", tLeft1, "denaryTC");

        // dX1 <- dX1 + t*dXDiff
        int recXLeft1 = startRecording();
        multiply(dXDiff, tLeft1, tAdd);
        stopRecording(recXLeft1);
        //outputReg("tAdd X = ", tAdd, "denaryTC");
        //outputReg("tSub X = ", tSub, "denaryTC");
        addTC(dX1, tSub);
        uncomputeRecording(recXLeft1);
        //outputReg("uncomuted tAdd X = ", tAdd, "denaryTC");

        // dY1 <- -dX1
        swap(dY1, tSwapLeft1);
        copyTC(dX1, dY1);
        neg(dY1);

        // dZ1 <- dZ1 + t*dZDiff
        int recZLeft1 = startRecording();
        multiply(dZDiff, tLeft1, tAdd);
        stopRecording(recZLeft1);
        //outputReg("tAdd Z = ", tAdd, "denaryTC");
        //outputReg("tSub Z = ", tSub, "denaryTC");
        addTC(dZ1, tSub);
        uncomputeRecording(recZLeft1);
        //outputReg("uncomuted tAdd Z = ", tAdd, "denaryTC");

        //outputReg("uncomuted tAdd Z = ", tAdd, "denaryTC");
        //outputReg("uncomuted tTop = ", tTop, "denaryTC");
        //outputReg("uncomuted tBottom = ", tBottom, "denaryTC");
        //outputReg("new x = ", dX2, "denaryTC");
        //outputReg("new y = ", dY2, "denaryTC");
        //outputReg("new z = ", dZ2, "denaryTC");
        //outputReg();

    endSubroutine();

    // If need clipping and second point is out the top plane, clip
    beginSubroutine("renderLineTop2");

        if (debugRender) {
            outputReg("Clipping second point to the top");
            outputReg("x = ", dX2, "denaryTC");
            outputReg("y = ", dY2, "denaryTC");
            outputReg("z = ", dZ2, "denaryTC");
            outputReg("z scaled = ", dZ2Scaled, "denaryTC");
        }

        // t = (1.6 dZ2 + dY2) / (1.6 dZDiff + dYDiff)
        int recTTop2 = startRecording();
        copyTC(dZ2Scaled, tTop);
        add(tTop, dY2);
        copyTC(dZDiffScaled, tBottom);
        add(tBottom, dYDiff);
        //outputReg("tTop = ", tTop, "denaryTC");
        //outputReg("tBottom = ", tBottom, "denaryTC");
        shiftLeftTC(tTop, clipShift);
        stopRecording(recTTop2);
        divideTC(tTop, tBottom, tTopMain2, tRem);
        uncomputeRecording(recTTop2);
        //outputReg("t * 32 = ", tTopMain2, "denaryTC");

        // dX2 <- dX2 - t*dXDiff
        int recXTop2 = startRecording();
        multiply(dXDiff, tTopMain2, tAdd);
        stopRecording(recXTop2);
        //outputReg("tAdd X = ", tAdd, "denaryTC");
        //outputReg("tSub X = ", tSub, "denaryTC");
        subtractTC(dX2, tSub);
        uncomputeRecording(recXTop2);
        //outputReg("uncomuted tAdd X = ", tAdd, "denaryTC");

        // 1.6 dZ2 <- 1.6 dZ2 - t * 1,6 dZDiff
        int recZTop2 = startRecording();
        multiply(dZDiffScaled, tTopMain2, tAdd);
        stopRecording(recZTop2);
        //outputReg("tAdd Z scaled = ", tAdd, "denaryTC");
        //outputReg("tSub Z scaled = ", tSub, "denaryTC");
        subtractTC(dZ2Scaled, tSub);
        uncomputeRecording(recZTop2);
        //outputReg("uncomuted tAdd Z = ", tAdd, "denaryTC");

        // dZ2 <- dZ2 - t*dZDiff
        int recZSTop2 = startRecording();
        multiply(dZDiff, tTopMain2, tAdd);
        stopRecording(recZSTop2);
        //outputReg("tAdd Z = ", tAdd, "denaryTC");
        //outputReg("tSub Z = ", tSub, "denaryTC");
        subtractTC(dZ2, tSub);
        uncomputeRecording(recZSTop2);
        //outputReg("uncomuted tAdd Z = ", tAdd, "denaryTC");

        // dY2 <- -1.6 dZ2
        swap(dY2, tSwapTop2);
        copyTC(dZ2Scaled, dY2);
        neg(dY2);

        //outputReg("uncomuted tAdd Z = ", tAdd, "denaryTC");
        //outputReg("uncomuted tTop = ", tTop, "denaryTC");
        //outputReg("uncomuted tBottom = ", tBottom, "denaryTC");
        //outputReg("new x = ", dX2, "denaryTC");
        //outputReg("new y = ", dY2, "denaryTC");
        //outputReg("new z = ", dZ2, "denaryTC");
        //outputReg("new z scaled = ", dZ2Scaled, "denaryTC");
        //outputReg();

    endSubroutine();

    // If need clipping and first point is out the top plane, clip
    beginSubroutine("renderLineTop1");

        if (debugRender) {
            outputReg("Clipping first point to the top");
            outputReg("x = ", dX1, "denaryTC");
            outputReg("y = ", dY1, "denaryTC");
            outputReg("z = ", dZ1, "denaryTC");
            outputReg("z scaled = ", dZ1Scaled, "denaryTC");
        }

        // t = (1.6 dZ1 + dY1) / (-1.6 dZDiff - dYDiff)
        int recTTop1 = startRecording();
        copyTC(dZ1Scaled, tTop);
        add(tTop, dY1);
        copyTC(dZDiffScaled, tBottom);
        add(tBottom, dYDiff);
        neg(tBottom);
        //outputReg("tTop = ", tTop, "denaryTC");
        //outputReg("tBottom = ", tBottom, "denaryTC");
        shiftLeftTC(tTop, clipShift);
        stopRecording(recTTop1);
        divideTC(tTop, tBottom, tTopMain1, tRem);
        uncomputeRecording(recTTop1);
        //outputReg("t * 32 = ", tTopMain1, "denaryTC");

        // dX1 <- dX1 + t*dXDiff
        int recXTop1 = startRecording();
        multiply(dXDiff, tTopMain1, tAdd);
        stopRecording(recXTop1);
        //outputReg("tAdd X = ", tAdd, "denaryTC");
        //outputReg("tSub X = ", tSub, "denaryTC");
        addTC(dX1, tSub);
        uncomputeRecording(recXTop1);
        //outputReg("uncomuted tAdd X = ", tAdd, "denaryTC");

        // 1.6 dZ1 <- 1.6 dZ1 + t * 1,6 dZDiff
        int recZTop1 = startRecording();
        multiply(dZDiffScaled, tTopMain1, tAdd);
        stopRecording(recZTop1);
        //outputReg("tAdd Z scaled = ", tAdd, "denaryTC");
        //outputReg("tSub Z scaled = ", tSub, "denaryTC");
        addTC(dZ1Scaled, tSub);
        uncomputeRecording(recZTop1);
        //outputReg("uncomuted tAdd Z = ", tAdd, "denaryTC");

        // dZ1 <- dZ1 + t*dZDiff
        int recZSTop1 = startRecording();
        multiply(dZDiff, tTopMain1, tAdd);
        stopRecording(recZSTop1);
        //outputReg("tAdd Z = ", tAdd, "denaryTC");
        //outputReg("tSub Z = ", tSub, "denaryTC");
        addTC(dZ1, tSub);
        uncomputeRecording(recZSTop1);
        //outputReg("uncomuted tAdd Z = ", tAdd, "denaryTC");

        // dY1 <- -1.6 dZ1
        swap(dY1, tSwapTop1);
        copyTC(dZ1Scaled, dY1);
        neg(dY1);

        //outputReg("uncomuted tAdd Z = ", tAdd, "denaryTC");
        //outputReg("uncomuted tTop = ", tTop, "denaryTC");
        //outputReg("uncomuted tBottom = ", tBottom, "denaryTC");
        //outputReg("new x = ", dX1, "denaryTC");
        //outputReg("new y = ", dY1, "denaryTC");
        //outputReg("new z = ", dZ1, "denaryTC");
        //outputReg("new z scaled = ", dZ1Scaled, "denaryTC");
        //outputReg();

    endSubroutine();

    // If need clipping and second point is out the bottom plane, clip
    beginSubroutine("renderLineBottom2");

        if (debugRender) {
            outputReg("Clipping second point to the bottom");
            outputReg("x = ", dX2, "denaryTC");
            outputReg("y = ", dY2, "denaryTC");
            outputReg("z = ", dZ2, "denaryTC");
            outputReg("z scaled = ", dZ2Scaled, "denaryTC");
        }

        // t = (dY2 - 1.6 dZ2) / (dYDiff - 1.6 dZDiff)
        int recTBottom2 = startRecording();
        copyTC(dY2, tTop);
        subtract(tTop, dZ2Scaled);
        copyTC(dYDiff, tBottom);
        subtract(tBottom, dZDiffScaled);
        //outputReg("tTop = ", tTop, "denaryTC");
        //outputReg("tBottom = ", tBottom, "denaryTC");
        shiftLeftTC(tTop, clipShift);
        stopRecording(recTBottom2);
        divideTC(tTop, tBottom, tBottomMain2, tRem);
        uncomputeRecording(recTBottom2);
        //outputReg("t * 32 = ", tBottomMain2, "denaryTC");

        // dX2 <- dX2 - t*dXDiff
        int recXBottom2 = startRecording();
        multiply(dXDiff, tBottomMain2, tAdd);
        stopRecording(recXBottom2);
        //outputReg("tAdd X = ", tAdd, "denaryTC");
        //outputReg("tSub X = ", tSub, "denaryTC");
        subtractTC(dX2, tSub);
        uncomputeRecording(recXBottom2);
        //outputReg("uncomuted tAdd X = ", tAdd, "denaryTC");

        // 1.6 dZ2 <- 1.6 dZ2 - t * 1,6 dZDiff
        int recZSBottom2 = startRecording();
        multiply(dZDiffScaled, tBottomMain2, tAdd);
        stopRecording(recZSBottom2);
        //outputReg("tAdd Z scaled = ", tAdd, "denaryTC");
        //outputReg("tSub Z scaled = ", tSub, "denaryTC");
        subtractTC(dZ2Scaled, tSub);
        uncomputeRecording(recZSBottom2);
        //outputReg("uncomuted tAdd Z = ", tAdd, "denaryTC");

        // dZ2 <- dZ2 - t*dZDiff
        int recZBottom2 = startRecording();
        multiply(dZDiff, tBottomMain2, tAdd);
        stopRecording(recZBottom2);
        //outputReg("tAdd Z = ", tAdd, "denaryTC");
        //outputReg("tSub Z = ", tSub, "denaryTC");
        subtractTC(dZ2, tSub);
        uncomputeRecording(recZBottom2);
        //outputReg("uncomuted tAdd Z = ", tAdd, "denaryTC");

        // dY2 <- 1.6 dZ2
        swap(dY2, tSwapBottom2);
        copyTC(dZ2Scaled, dY2);

        //outputReg("uncomuted tAdd Z = ", tAdd, "denaryTC");
        //outputReg("uncomuted tTop = ", tTop, "denaryTC");
        //outputReg("uncomuted tBottom = ", tBottom, "denaryTC");
        //outputReg("new x = ", dX2, "denaryTC");
        //outputReg("new y = ", dY2, "denaryTC");
        //outputReg("new z = ", dZ2, "denaryTC");
        //outputReg("new z scaled = ", dZ2Scaled, "denaryTC");
        //outputReg();

    endSubroutine();

    // If need clipping and first point is out the bottom plane, clip
    beginSubroutine("renderLineBottom1");

        if (debugRender) {
            outputReg("Clipping first point to the bottom");
            outputReg("x = ", dX1, "denaryTC");
            outputReg("y = ", dY1, "denaryTC");
            outputReg("z = ", dZ1, "denaryTC");
            outputReg("z scaled = ", dZ1Scaled, "denaryTC");
        }

        // t = (dY1 - 1.6 dZ1) / (1.6 dZDiff - dYDiff)
        int recTBottom1 = startRecording();
        copyTC(dY1, tTop);
        subtract(tTop, dZ1Scaled);
        copyTC(dZDiffScaled, tBottom);
        subtract(tBottom, dYDiff);
        //outputReg("tTop = ", tTop, "denaryTC");
        //outputReg("tBottom = ", tBottom, "denaryTC");
        shiftLeftTC(tTop, clipShift);
        stopRecording(recTBottom1);
        divideTC(tTop, tBottom, tBottomMain1, tRem);
        uncomputeRecording(recTBottom1);
        //outputReg("t * 32 = ", tBottomMain1, "denaryTC");

        // dX1 <- dX1 + t*dXDiff
        int recXBottom1 = startRecording();
        multiply(dXDiff, tBottomMain1, tAdd);
        stopRecording(recXBottom1);
        //outputReg("tAdd X = ", tAdd, "denaryTC");
        //outputReg("tSub X = ", tSub, "denaryTC");
        addTC(dX1, tSub);
        uncomputeRecording(recXBottom1);
        //outputReg("uncomuted tAdd X = ", tAdd, "denaryTC");

        // 1.6 dZ1 <- 1.6 dZ1 + t * 1,6 dZDiff
        int recZSBottom1 = startRecording();
        multiply(dZDiffScaled, tBottomMain1, tAdd);
        stopRecording(recZSBottom1);
        //outputReg("tAdd Z scaled = ", tAdd, "denaryTC");
        //outputReg("tSub Z scaled = ", tSub, "denaryTC");
        addTC(dZ1Scaled, tSub);
        uncomputeRecording(recZSBottom1);
        //outputReg("uncomuted tAdd Z = ", tAdd, "denaryTC");

        // dZ1 <- dZ1 + t*dZDiff
        int recZBottom1 = startRecording();
        multiply(dZDiff, tBottomMain1, tAdd);
        stopRecording(recZBottom1);
        //outputReg("tAdd Z = ", tAdd, "denaryTC");
        //outputReg("tSub Z = ", tSub, "denaryTC");
        addTC(dZ1, tSub);
        uncomputeRecording(recZBottom1);
        //outputReg("uncomuted tAdd Z = ", tAdd, "denaryTC");

        // dY1 <- 1.6 dZ1
        swap(dY1, tSwapBottom1);
        copyTC(dZ1Scaled, dY1);

        //outputReg("uncomuted tAdd Z = ", tAdd, "denaryTC");
        //outputReg("uncomuted tTop = ", tTop, "denaryTC");
        //outputReg("uncomuted tBottom = ", tBottom, "denaryTC");
        //outputReg("new x = ", dX1, "denaryTC");
        //outputReg("new y = ", dY1, "denaryTC");
        //outputReg("new z = ", dZ1, "denaryTC");
        //outputReg("new z scaled = ", dZ1Scaled, "denaryTC");
        //outputReg();

    endSubroutine();

    // If need clipping and second point is out the near plane, clip
    beginSubroutine("renderLineNear2");

        if (debugRender) {
            outputReg("Clipping second point to the near");
            outputReg("x = ", dX2, "denaryTC");
            outputReg("y = ", dY2, "denaryTC");
            outputReg("z = ", dZ2, "denaryTC");
        }

        // t = (dY2 - nearDist) / dYDiff
        int recTNear2 = startRecording();
        copyTC(dY2, tTop);
        subtract(tTop, nearDist);
        copyTC(dYDiff, tBottom);
        //outputReg("tTop = ", tTop, "denaryTC");
        //outputReg("tBottom = ", tBottom, "denaryTC");
        shiftLeftTC(tTop, clipShift);
        stopRecording(recTNear2);
        divideTC(tTop, tBottom, tNear2, tRem);
        uncomputeRecording(recTNear2);
        //outputReg("t * 32 = ", tNear2, "denaryTC");

        // dX2 <- dX2 - t*dXDiff
        int recXNear2 = startRecording();
        multiply(dXDiff, tNear2, tAdd);
        stopRecording(recXNear2);
        //outputReg("tAdd X = ", tAdd, "denaryTC");
        //outputReg("tSub X = ", tSub, "denaryTC");
        subtractTC(dX2, tSub);
        uncomputeRecording(recXNear2);
        //outputReg("uncomuted tAdd X = ", tAdd, "denaryTC");

        // dZ2 <- dZ2 - t*dZDiff
        int recZNear2 = startRecording();
        multiply(dZDiff, tNear2, tAdd);
        stopRecording(recZNear2);
        //outputReg("tAdd Z = ", tAdd, "denaryTC");
        //outputReg("tSub Z = ", tSub, "denaryTC");
        subtractTC(dZ2, tSub);
        uncomputeRecording(recZNear2);

        // dY2 <- nearDist
        swap(dY2, tSwapNear2);
        setValTC(dY2, nearDist);

        //outputReg("uncomuted tAdd Z = ", tAdd, "denaryTC");
        //outputReg("uncomuted tTop = ", tTop, "denaryTC");
        //outputReg("uncomuted tBottom = ", tBottom, "denaryTC");
        //outputReg("new x = ", dX2, "denaryTC");
        //outputReg("new y = ", dY2, "denaryTC");
        //outputReg("new z = ", dZ2, "denaryTC");
        //outputReg();

    endSubroutine();

    // If need clipping and first point is out the near plane, clip
    beginSubroutine("renderLineNear1");

        if (debugRender) {
            outputReg("Clipping first point to the near");
            outputReg("x = ", dX1, "denaryTC");
            outputReg("y = ", dY1, "denaryTC");
            outputReg("z = ", dZ1, "denaryTC");
        }

        // t = (nearDist - dY1) / dYDiff
        int recTNear1 = startRecording();
        setValTC(tTop, nearDist);
        subtract(tTop, dY1);
        copyTC(dYDiff, tBottom);
        //outputReg("tTop = ", tTop, "denaryTC");
        //outputReg("tBottom = ", tBottom, "denaryTC");
        shiftLeftTC(tTop, clipShift);
        stopRecording(recTNear1);
        divideTC(tTop, tBottom, tNear1, tRem);
        uncomputeRecording(recTNear1);
        //outputReg("t * 32 = ", tNear1, "denaryTC");

        // dX1 <- dX1 + t*dXDiff
        int recXNear1 = startRecording();
        multiply(dXDiff, tNear1, tAdd);
        stopRecording(recXNear1);
        //outputReg("tAdd X = ", tAdd, "denaryTC");
        //outputReg("tSub X = ", tSub, "denaryTC");
        addTC(dX1, tSub);
        uncomputeRecording(recXNear1);
        //outputReg("uncomuted tAdd X = ", tAdd, "denaryTC");

        // dZ1 <- dZ1 + t*dZDiff
        int recZNear1 = startRecording();
        multiply(dZDiff, tNear1, tAdd);
        stopRecording(recZNear1);
        //outputReg("tAdd Z = ", tAdd, "denaryTC");
        //outputReg("tSub Z = ", tSub, "denaryTC");
        addTC(dZ1, tSub);
        uncomputeRecording(recZNear1);
        //outputReg("uncomuted tAdd Z = ", tAdd, "denaryTC");

        // dY1 <- nearDist
        swap(dY1, tSwapNear1);
        setValTC(dY1, nearDist);

        //outputReg("uncomuted tAdd Z = ", tAdd, "denaryTC");
        //outputReg("uncomuted tTop = ", tTop, "denaryTC");
        //outputReg("uncomuted tBottom = ", tBottom, "denaryTC");
        //outputReg("new x = ", dX1, "denaryTC");
        //outputReg("new y = ", dY1, "denaryTC");
        //outputReg("new z = ", dZ1, "denaryTC");
        //outputReg();

    endSubroutine();

    // If need clipping and second point is out the far plane, clip
    beginSubroutine("renderLineFar2");

        if (debugRender) {
            outputReg("Clipping second point to the far");
            outputReg("x = ", dX2, "denaryTC");
            outputReg("y = ", dY2, "denaryTC");
            outputReg("z = ", dZ2, "denaryTC");
        }

        // t = (dY2 - farDist) / dYDiff
        int recTFar2 = startRecording();
        copyTC(dY2, tTop);
        subtract(tTop, farDist);
        copyTC(dYDiff, tBottom);
        //outputReg("tTop = ", tTop, "denaryTC");
        //outputReg("tBottom = ", tBottom, "denaryTC");
        shiftLeftTC(tTop, clipShift);
        stopRecording(recTFar2);
        divideTC(tTop, tBottom, tFar2, tRem);
        uncomputeRecording(recTFar2);
        //outputReg("t * 32 = ", tFar2, "denaryTC");

        // dX2 <- dX2 - t*dXDiff
        int recXFar2 = startRecording();
        multiply(dXDiff, tFar2, tAdd);
        stopRecording(recXFar2);
        //outputReg("tAdd X = ", tAdd, "denaryTC");
        //outputReg("tSub X = ", tSub, "denaryTC");
        subtractTC(dX2, tSub);
        uncomputeRecording(recXFar2);
        //outputReg("uncomuted tAdd X = ", tAdd, "denaryTC");

        // dZ2 <- dZ2 - t*dZDiff
        int recZFar2 = startRecording();
        multiply(dZDiff, tFar2, tAdd);
        stopRecording(recZFar2);
        //outputReg("tAdd Z = ", tAdd, "denaryTC");
        //outputReg("tSub Z = ", tSub, "denaryTC");
        subtractTC(dZ2, tSub);
        uncomputeRecording(recZFar2);

        // dY2 <- farDist
        swap(dY2, tSwapFar2);
        setValTC(dY2, farDist);

        //outputReg("uncomuted tAdd Z = ", tAdd, "denaryTC");
        //outputReg("uncomuted tTop = ", tTop, "denaryTC");
        //outputReg("uncomuted tBottom = ", tBottom, "denaryTC");
        //outputReg("new x = ", dX2, "denaryTC");
        //outputReg("new y = ", dY2, "denaryTC");
        //outputReg("new z = ", dZ2, "denaryTC");
        //outputReg();

    endSubroutine();

    // If need clipping and first point is out the far plane, clip
    beginSubroutine("renderLineFar1");

        if (debugRender) {
            outputReg("Clipping first point to the far");
            outputReg("x = ", dX1, "denaryTC");
            outputReg("y = ", dY1, "denaryTC");
            outputReg("z = ", dZ1, "denaryTC");
        }

        // t = (farDist - dY1) / dYDiff
        int recTFar1 = startRecording();
        setValTC(tTop, farDist);
        subtract(tTop, dY1);
        copyTC(dYDiff, tBottom);
        //outputReg("tTop = ", tTop, "denaryTC");
        //outputReg("tBottom = ", tBottom, "denaryTC");
        shiftLeftTC(tTop, clipShift);
        stopRecording(recTFar1);
        divideTC(tTop, tBottom, tFar1, tRem);
        uncomputeRecording(recTFar1);
        //outputReg("t * 32 = ", tFar1, "denaryTC");

        // dX1 <- dX1 + t*dXDiff
        int recXFar1 = startRecording();
        multiply(dXDiff, tFar1, tAdd);
        stopRecording(recXFar1);
        //outputReg("tAdd X = ", tAdd, "denaryTC");
        //outputReg("tSub X = ", tSub, "denaryTC");
        addTC(dX1, tSub);
        uncomputeRecording(recXFar1);
        //outputReg("uncomuted tAdd X = ", tAdd, "denaryTC");

        // dZ1 <- dZ1 + t*dZDiff
        int recZFar1 = startRecording();
        multiply(dZDiff, tFar1, tAdd);
        stopRecording(recZFar1);
        //outputReg("tAdd Z = ", tAdd, "denaryTC");
        //outputReg("tSub Z = ", tSub, "denaryTC");
        addTC(dZ1, tSub);
        uncomputeRecording(recZFar1);
        //outputReg("uncomuted tAdd Z = ", tAdd, "denaryTC");

        // dY1 <- farDist
        swap(dY1, tSwapFar1);
        setValTC(dY1, farDist);

        //outputReg("uncomuted tAdd Z = ", tAdd, "denaryTC");
        //outputReg("uncomuted tTop = ", tTop, "denaryTC");
        //outputReg("uncomuted tBottom = ", tBottom, "denaryTC");
        //outputReg("new x = ", dX1, "denaryTC");
        //outputReg("new y = ", dY1, "denaryTC");
        //outputReg("new z = ", dZ1, "denaryTC");
        //outputReg();

    endSubroutine();

    // The function for clipping a line against each plane
    beginSubroutine("renderLineClip");

        // Calculate the gradient of the line and then clip
        callSubroutine("renderLineShared");

        // Check, clip, check clip etc. 

        neg(dY1);
        neg(dY2);
        flipIfLessOrEqualTC(out2Top1, dZ1Scaled, dY1);
        flipIfLessOrEqualTC(out2Top2, dZ2Scaled, dY2);
        neg(dY1);
        neg(dY2);
        callSubroutineIf("renderLineTop1", out2Top1);
        callSubroutineIf("renderLineTop2", out2Top2);

        flipIfGreaterOrEqualTC(out2Bottom1, dZ1Scaled, dY1);
        flipIfGreaterOrEqualTC(out2Bottom2, dZ2Scaled, dY2);
        callSubroutineIf("renderLineBottom1", out2Bottom1);
        callSubroutineIf("renderLineBottom2", out2Bottom2);

        flipIfLessOrEqualTC(out2Near1, dY1, nearDist);
        flipIfLessOrEqualTC(out2Near2, dY2, nearDist);
        callSubroutineIf("renderLineNear1", out2Near1);
        callSubroutineIf("renderLineNear2", out2Near2);

        flipIfGreaterOrEqualTC(out2Far1, dY1, farDist);
        flipIfGreaterOrEqualTC(out2Far2, dY2, farDist);
        callSubroutineIf("renderLineFar1", outFar1);
        callSubroutineIf("renderLineFar2", outFar2);

        flipIfGreaterOrEqualTC(out2Right1, dX1, dY1);
        flipIfGreaterOrEqualTC(out2Right2, dX2, dY2);
        callSubroutineIf("renderLineRight1", out2Right1);
        callSubroutineIf("renderLineRight2", out2Right2);

        neg(dY1);
        neg(dY2);
        flipIfLessOrEqualTC(out2Left1, dX1, dY1);
        flipIfLessOrEqualTC(out2Left2, dX2, dY2);
        neg(dY1);
        neg(dY2);
        callSubroutineIf("renderLineLeft1", out2Left1);
        callSubroutineIf("renderLineLeft2", out2Left2);

        //outputReg("secondary checks");
        //outputReg("out2Right1 = ", out2Right1, "binary");
        //outputReg("out2Right2 = ", out2Right2, "binary");
        //outputReg("out2Left1 = ", out2Left1, "binary");
        //outputReg("out2Left2 = ", out2Left2, "binary");
        //outputReg("out2Top1 = ", out2Top1, "binary");
        //outputReg("out2Top2 = ", out2Top2, "binary");
        //outputReg("out2Bottom1 = ", out2Bottom1, "binary");
        //outputReg("out2Bottom2 = ", out2Bottom2, "binary");

    endSubroutine();

    // The main outer function
    beginSubroutine("renderLine");
    
        // Start the recording
        int rec = startRecording();

        if (debugRender) {
            outputReg();
            outputReg("dX1 = ", dX1, "denaryTC");
            outputReg("dY1 = ", dY1, "denaryTC");
            outputReg("dZ1 = ", dZ1, "denaryTC");
            outputReg("dZ1 scaled = ", dZ1Scaled, "denaryTC");
            outputReg("dX2 = ", dX2, "denaryTC");
            outputReg("dY2 = ", dY2, "denaryTC");
            outputReg("dZ2 = ", dZ2, "denaryTC");
            outputReg("dZ2 scaled = ", dZ2Scaled, "denaryTC");
        }

        // Determine clipping of the first point in camera space
        flipIfGreaterOrEqualTC(outRight1, dX1, dY1);
        neg(dY1);
        flipIfLessOrEqualTC(outLeft1, dX1, dY1);
        flipIfLessOrEqualTC(outTop1, dZ1Scaled, dY1);
        neg(dY1);
        flipIfGreaterOrEqualTC(outBottom1, dZ1Scaled, dY1);
        flipIfLessOrEqualTC(outNear1, dY1, nearDist);
        flipIfGreaterOrEqualTC(outFar1, dY1, farDist);

        // Determine clipping of the second point in camera space
        flipIfGreaterOrEqualTC(outRight2, dX2, dY2);
        neg(dY2);
        flipIfLessOrEqualTC(outLeft2, dX2, dY2);
        flipIfLessOrEqualTC(outTop2, dZ2Scaled, dY2);
        neg(dY2);
        flipIfGreaterOrEqualTC(outBottom2, dZ2Scaled, dY2);
        flipIfLessOrEqualTC(outNear2, dY2, nearDist);
        flipIfGreaterOrEqualTC(outFar2, dY2, farDist);

        // If AND of both is not all zero, reject
        flipIfAnd(andLeft, {outLeft1, outLeft2});
        flipIfAnd(andRight, {outRight1, outRight2});
        flipIfAnd(andTop, {outTop1, outTop2});
        flipIfAnd(andBottom, {outBottom1, outBottom2});
        flipIfAnd(andNear, {outNear1, outNear2});
        flipIfAnd(andFar, {outFar1, outFar2});
        x({andLeft, andRight, andTop, andBottom, andNear, andFar});
        flipIfAnd(shouldDraw, {andLeft, andRight, andTop, andBottom, andNear, andFar});

        // If all are zero, accept, no clipping
        x({outLeft1, outRight1, outTop1, outBottom1, outNear1, outFar1, outLeft2, outRight2, outTop2, outBottom2, outNear2, outFar2});
        flipIfAnd(needClipping, {outLeft1, outRight1, outTop1, outBottom1, outNear1, outFar1, outLeft2, outRight2, outTop2, outBottom2, outNear2, outFar2});
        x({outLeft1, outRight1, outTop1, outBottom1, outNear1, outFar1, outLeft2, outRight2, outTop2, outBottom2, outNear2, outFar2});
        x(needClipping);

        //outputReg();
        //outputReg("initial checks");
        //outputReg("outLeft1 = ", outLeft1, "binary");
        //outputReg("outRight1 = ", outRight1, "binary");
        //outputReg("outTop1 = ", outTop1, "binary");
        //outputReg("outBottom1 = ", outBottom1, "binary");
        //outputReg("outNear1 = ", outNear1, "binary");
        //outputReg("outFar1 = ", outFar1, "binary");
        //outputReg("outLeft2 = ", outLeft2, "binary");
        //outputReg("outRight2 = ", outRight2, "binary");
        //outputReg("outTop2 = ", outTop2, "binary");
        //outputReg("outBottom2 = ", outBottom2, "binary");
        //outputReg("outNear2 = ", outNear2, "binary");
        //outputReg("outFar2 = ", outFar2, "binary");
        //outputReg();
        //outputReg("needClipping = ", needClipping, "binary");
        //outputReg("shouldDraw = ", shouldDraw, "binary");
        //outputReg();
            
        // If need clipping, clip against each plane
        callSubroutineIfAnd("renderLineClip", {shouldDraw, needClipping});

        // Render the point if we should
        callSubroutineIf("renderLineInside", shouldDraw);

        // Draw the line
        stopRecording(rec);
        drawLineIfValid(shouldDraw, 0, maxLineX, 0, maxLineY, "lineXScreenStart", "lineYScreenStart", "lineXScreenEnd", "lineYScreenEnd");

        // Uncompute everything, including the called functions
        uncomputeRecording(rec);

    endSubroutine();

    // Free ancillas for clipping
    ancillaFree(outLeft1);
    ancillaFree(outRight1);
    ancillaFree(outTop1);
    ancillaFree(outBottom1);
    ancillaFree(outFar1);
    ancillaFree(outNear1);
    ancillaFree(outLeft2);
    ancillaFree(outRight2);
    ancillaFree(outTop2);
    ancillaFree(outBottom2);
    ancillaFree(outFar2);
    ancillaFree(outNear2);
    ancillaFree(out2Left1);
    ancillaFree(out2Right1);
    ancillaFree(out2Top1);
    ancillaFree(out2Bottom1);
    ancillaFree(out2Far1);
    ancillaFree(out2Near1);
    ancillaFree(out2Left2);
    ancillaFree(out2Right2);
    ancillaFree(out2Top2);
    ancillaFree(out2Bottom2);
    ancillaFree(out2Far2);
    ancillaFree(out2Near2);
    ancillaFree(needClipping);
    ancillaFree(shouldDraw);
    ancillaFree(andLeft);
    ancillaFree(andRight);
    ancillaFree(andTop);
    ancillaFree(andBottom);
    ancillaFree(andNear);
    ancillaFree(andFar);
    ancillaFree(tTop);
    ancillaFree(tBottom);
    ancillaFree(tRem);
    ancillaFree(tAdd);
    ancillaFree(dXDiff);
    ancillaFree(dYDiff);
    ancillaFree(dZDiff);
    ancillaFree(dZDiffScaled);
    ancillaFree(tRight1);
    ancillaFree(tRight2);
    ancillaFree(tLeft1);
    ancillaFree(tLeft2);
    ancillaFree(tTopMain1);
    ancillaFree(tTopMain2);
    ancillaFree(tBottomMain1);
    ancillaFree(tBottomMain2);
    ancillaFree(tNear1);
    ancillaFree(tNear2);
    ancillaFree(tFar1);
    ancillaFree(tFar2);
    ancillaFree(tSwapRight1);
    ancillaFree(tSwapRight2);
    ancillaFree(tSwapLeft1);
    ancillaFree(tSwapLeft2);
    ancillaFree(tSwapTop1);
    ancillaFree(tSwapTop2);
    ancillaFree(tSwapBottom1);
    ancillaFree(tSwapBottom2);
    ancillaFree(tSwapNear1);
    ancillaFree(tSwapNear2);
    ancillaFree(tSwapFar1);
    ancillaFree(tSwapFar2);

    // Free ancillas for the first coord
    ancillaFree(eYdX1);
    ancillaFree(eYdZ1);
    ancillaFree(bX1);
    ancillaFree(bY1);
    ancillaFree(rem11);
    ancillaFree(rem21);

    // Free ancillas for the second coord
    ancillaFree(eYdX2);
    ancillaFree(eYdZ2);
    ancillaFree(bX2);
    ancillaFree(bY2);
    ancillaFree(rem12);
    ancillaFree(rem22);

    // See how many peak ancillas we used during the function
    int ancillasUsedInFunc = stopPeakAncilla();
    std::cout << "Peak ancillas used in render line: " << ancillasUsedInFunc << std::endl;
    ancillaReserve("renderLine");

}

// Create the functions needed to quickly draw sprites. To draw a row of a sprite the pattern is 
// first set in a register, then copied to the correct place in another register as big as a row of 
// the screen, before then being copied to the correct row on the screen. 
void functionDrawSpriteRow(std::string xReg, std::string yReg) {
    if (subroutineNameToIndex.find("drawSpriteRow") != subroutineNameToIndex.end()) {
        return;
    }
    std::cout << "Creating draw sprite functions..." << std::endl;

    // Everything is split into blocks, each with a qubit saying whether it's used
    int numBlocks = (maxSpriteHeight + spriteBlockSize - 1) / spriteBlockSize;
    int numColumns = (screenWidth + spriteBlockSize - 1) / spriteBlockSize;
    std::string pattern = ancillaLock(numBlocks*spriteBlockSize, "ancillaFunctionSpritePattern");
    std::string patternUsed = ancillaLock(numBlocks, "ancillaFunctionSpritePatternUsed");
    std::string row = ancillaLock(screenWidth, "ancillaFunctionSpriteRow");
    std::string rowUsed = ancillaLock(numColumns, "ancillaFunctionSpriteRowUsed");
    int patternStart = qubitList[pattern].start;
    int patternUsedStart = qubitList[patternUsed].start;
    int rowStart = qubitList[row].start;
    int rowUsedStart = qubitList[rowUsed].start;

    // Since the x value is the same for the whole sprite, for each pair of bits we first set one of 
    // four qubits depending on the value 
    int numPairs = qubitList[xReg].amount / 2;
    std::string xDecoded = ancillaLock(numPairs*4, "ancillaFunctionSpriteXDecoded");
    std::vector<std::vector<int>> xLevels;
    beginSubroutine("spriteDecodeX");
        for (int i = 0; i < numPairs; i++) {
            int start = qubitList[xDecoded].start + 4*i;
            xLevels.push_back({start, start+1, start+2, start+3});
            flipFromTable(subreg(xReg, 2*i, 2*i+2), {{start}, {start+1}, {start+2}, {start+3}});
        }
    endSubroutine();

    // Copy the pattern to the correct place in the row
    int xRange = 1 << qubitList[xReg].amount;
    functionTree("spritePatternToRow", xLevels, [&](int val) {
        int xStart = val < screenWidth ? val : val - xRange;
        if (xStart <= -maxSpriteHeight) {
            return std::string("");
        }
        std::string leafName = "spritePatternToRowLeaf" + std::to_string(xStart);
        std::vector<int> visibleBlocks;
        for (int i = 0; i < numBlocks; i++) {
            int blockStart = xStart + i*spriteBlockSize;
            if (blockStart + spriteBlockSize <= 0 || blockStart >= screenWidth) {
                continue;
            }
            visibleBlocks.push_back(i);
            beginSubroutine(leafName + "Block" + std::to_string(i));
                for (int j = 0; j < spriteBlockSize; j++) {
                    if (blockStart + j >= 0 && blockStart + j < screenWidth) {
                        cx(patternStart + i*spriteBlockSize + j, rowStart + blockStart + j);
                    }
                }
            endSubroutine();
        }
        beginSubroutine(leafName);
            for (int i : visibleBlocks) {
                callSubroutineIf(leafName + "Block" + std::to_string(i), patternUsedStart + i);
            }
        endSubroutine();
        return leafName;
    });

    // Check which columns of the screen are needed
    beginSubroutine("spriteCheckColumns");
        x(row);
        for (int i = 0; i < numColumns; i++) {
            std::vector<int> controls;
            for (int j = i*spriteBlockSize; j < std::min((i+1)*spriteBlockSize, screenWidth); j++) {
                controls.push_back(rowStart + j);
            }
            cx(controls, rowUsedStart + i);
        }
        x(row);
        x(rowUsed);
    endSubroutine();

    // Copy the row to the correct place on the screen
    std::vector<std::vector<int>> yLevels;
    for (int i = qubitList[yReg].start; i < qubitList[yReg].end; i++) {
        yLevels.push_back({i});
    }
    functionTree("spriteRowToScreen", yLevels, [&](int val) {
        if (val >= screenHeight - barHeight) {
            return std::string("");
        }
        std::string leafName = "spriteRowToScreenLeaf" + std::to_string(val);
        for (int i = 0; i < numColumns; i++) {
            beginSubroutine(leafName + "Column" + std::to_string(i));
                for (int j = i*spriteBlockSize; j < std::min((i+1)*spriteBlockSize, screenWidth); j++) {
                    cx(rowStart + j, screenToQubit(j, val));
                }
            endSubroutine();
        }
        beginSubroutine(leafName);
            for (int i = 0; i < numColumns; i++) {
                callSubroutineIf(leafName + "Column" + std::to_string(i), rowUsedStart + i);
            }
        endSubroutine();
        return leafName;
    });

    // Do both of the above, then move down
    beginSubroutine("drawSpriteRow");
        callSubroutine("spritePatternToRow");
        callSubroutine("spriteRowToScreen");
        add(yReg, 1);
    endSubroutine();

}

// Create the functions to work out where on the screen a sprite should be, which are the same
// for every sprite. The results are left in various ancillas, so these aren't freed
void functionProjectSprite(std::string xCoord, std::string yCoord, std::string zCoord) {
    if (subroutineNameToIndex.find("projectSprite") != subroutineNameToIndex.end()) {
        return;
    }

    // Define all the ancillas we need
    std::string diffX = ancillaLock(qubitsPer, "ancillaFunctionSpriteDiffX");
    std::string diffY = ancillaLock(qubitsPer, "ancillaFunctionSpriteDiffY");
    std::string diffZ = ancillaLock(qubitsPer, "ancillaFunctionSpriteDiffZ");
    std::string dX = ancillaLock(qubitsPer, "ancillaFunctionSpriteDX");
    std::string dY = ancillaLock(qubitsPer, "ancillaFunctionSpriteDY");
    std::string dZ = ancillaLock(qubitsPer, "ancillaFunctionSpriteDZ");
    std::string dZ2 = ancillaLock(qubitsPer, "ancillaFunctionSpriteDZ2");
    std::string eYdX = ancillaLock(qubitsPer, "ancillaFunctionSpriteEYdX");
    std::string eYdZ = ancillaLock(qubitsPer, "ancillaFunctionSpriteEYdZ");
    std::string eYdZ2 = ancillaLock(qubitsPer, "ancillaFunctionSpriteEYdZ2");
    std::string bX = ancillaLock(qubitsPer, "ancillaFunctionSpriteBX");
    std::string bY = ancillaLock(qubitsPer, "ancillaFunctionSpriteBY");
    std::string bY2 = ancillaLock(qubitsPer, "ancillaFunctionSpriteBY2");
    std::string rem1 = ancillaLock(qubitsPer, "ancillaFunctionSpriteRem1");
    std::string rem2 = ancillaLock(qubitsPer, "ancillaFunctionSpriteRem2");
    std::string rem3 = ancillaLock(qubitsPer, "ancillaFunctionSpriteRem3");
    std::string spriteSize = ancillaLock(qubitsPer, "ancillaFunctionSpriteSize");
    std::string shouldDraw = ancillaLock(4, "ancillaFunctionSpriteShouldDraw");
    std::string dYPositive = ancillaLock(1, "ancillaFunctionSpriteDYPositive");

    int sizeBits = std::ceil(std::log2(maxSpriteHeight+1));
    std::string sizeHigh = subreg(spriteSize, 0, qubitsPer-sizeBits);

    // The function to do the projection, for when it's in front of the player
    beginSubroutine("projectSprite");

        // bX = (eY*dX) / dY + eX
        multiply(dX, eY, eYdX);
        divideTC(eYdX, dY, bX, rem1);
        add(bX, eX);

        // bY = (eY*dZ) / dY + eZ
        multiply(dZ, eY, eYdZ);
        divideTC(eYdZ, dY, bY, rem2);
        add(bY, eZ);

        // bY2 = (eY*dZ2) / dY + eZ
        multiply(dZ2, eY, eYdZ2);
        divideTC(eYdZ2, dY, bY2, rem3);
        add(bY2, eZ);

        // Check that the coords are valid
        std::string bXNotTooBig = subreg(shouldDraw, 0, 1);
        std::string bXNotTooSmall = subreg(shouldDraw, 1, 2);
        std::string bYNotTooSmall = subreg(shouldDraw, 2, 3);
        std::string sizeNotTooBig = subreg(shouldDraw, 3, 4);
        flipIfLessOrEqualTC(bXNotTooBig, bX, screenWidth-10);
        flipIfGreaterOrEqualTC(bXNotTooSmall, bX, 10);
        flipIfGreaterOrEqualTC(bYNotTooSmall, bY, 10);
        copyTC(bY, spriteSize);
        subtract(spriteSize, bY2);
        flipIfEqual(sizeNotTooBig, sizeHigh, 0);

    endSubroutine();

    // The function to figure out where it is relative to the player
    beginSubroutine("locateSprite");

        // diff = a - c
        copyTC(xCoord, diffX);
        copyTC(yCoord, diffY);
        copyTC(zCoord, diffZ);
        subtract(diffX, "playerX");
        subtract(diffY, "playerY");
        subtract(diffZ, "playerZ");

        // dx = diffX * cos(theta) + diffY * sin(theta)
        multiply(diffX, "cosTheta", dX);
        multiplyAdd(diffY, "sinTheta", dX);
        
        // dy = diffY * cos(theta) - diffX * sin(theta)
        multiply(diffY, "cosTheta", dY);
        multiplySubtract(diffX, "sinTheta", dY);

        // dz = diffZ 
        copy(diffZ, dZ);
        shiftLeft(dZ, leftShift);
        neg(dZ);

        // dz2 = diffZ + something
        copy(dZ, dZ2);
        subtract(dZ2, spriteWorldHeight*std::pow(2, leftShift));

        // Only draw if it's in front of the player
        flipIfGreaterOrEqualTC(dYPositive, dY, 1);

    endSubroutine();

}

// Function to render a sprite
void functionRenderSprite(std::string spriteName) {

    // The functions for drawing each sprite
    for (int i = 1; i <= maxSpriteHeight; i++) {

        // Check that the sprite exists
        std::string spriteNamePlusSize = spriteName + "-" + std::to_string(i);
        if (spriteList.find(spriteNamePlusSize) == spriteList.end()) {
            std::cout << "Sprite " << spriteNamePlusSize << " not found" << std::endl;
        }
        int halfSize = i/2;

        // The inner function for drawing the sprite
        std::cout << "Creating function for sprite " << spriteNamePlusSize << "         \r" << std::flush;
        const std::vector<std::vector<bool>>& sprite = spriteList[spriteNamePlusSize];
        int spriteHeight = 0;
        for (auto& column : sprite) {
            spriteHeight = std::max(spriteHeight, int(column.size()));
        }
        auto isOn = [&](int xLoc, int yLoc) {
            return yLoc >= 0 && yLoc < int(sprite[xLoc].size()) && sprite[xLoc][yLoc];
        };

        // Given which pixels of the pattern should be on, get the qubits (including which blocks are used)
        int patternStart = qubitList["ancillaFunctionSpritePattern"].start;
        int patternUsedStart = qubitList["ancillaFunctionSpritePatternUsed"].start;
        auto patternQubits = [&](const std::function<bool(int)>& shouldBeOn) {
            std::vector<int> qubits;
            int lastBlock = -1;
            for (int k=0; k<int(sprite.size()); k++) {
                if (shouldBeOn(k)) {
                    qubits.push_back(patternStart + k);
                    if (k / spriteBlockSize != lastBlock) {
                        lastBlock = k / spriteBlockSize;
                        qubits.push_back(patternUsedStart + lastBlock);
                    }
                }
            }
            return qubits;
        };
        std::vector<int> allColumns = patternQubits([&](int k) {
            for (int j=0; j<spriteHeight; j++) {
                if (isOn(k, j)) {
                    return true;
                }
            }
            return false;
        });

        beginSubroutine("drawSprite" + spriteName + "-" + std::to_string(i));

            // Figure out where on the screen it is
            int recSprite = startRecording();
            copy("ancillaFunctionSpriteBX", "pixelToDrawX");
            copy("ancillaFunctionSpriteBY2", "pixelToDrawY");
            subtract("pixelToDrawX", halfSize);
            callSubroutine("spriteDecodeX");
            stopRecording(recSprite);
            int recColumns = startRecording();
            x(allColumns);
            callSubroutine("spritePatternToRow");
            stopRecording(recColumns);
            callSubroutine("spriteCheckColumns");
            uncomputeRecording(recColumns);

            // For each row, rather than undoing the previous we just change whatever is different.
            // The extra row at the end is to undo the final row, which doesn't need drawing
            for (int j=0; j<=spriteHeight; j++) {
                std::vector<int> toChange = patternQubits([&](int k) {return isOn(k, j) != isOn(k, j-1);});
                x(toChange);
                callSubroutine(j < spriteHeight ? "drawSpriteRow" : "spritePatternToRow");
                x(toChange);
            }

            // Uncompute everything
            subtract("pixelToDrawY", spriteHeight);
            x(allColumns);
            callSubroutine("spritePatternToRow");
            callSubroutineInverse("spriteCheckColumns");
            callSubroutine("spritePatternToRow");
            x(allColumns);
            uncomputeRecording(recSprite);

        endSubroutine();
    }
    std::cout << std::endl;

    // The function to pick between them based on the size
    int sizeBits = std::ceil(std::log2(maxSpriteHeight+1));
    std::vector<std::vector<int>> sizeLevels;
    for (int i = qubitList["ancillaFunctionSpriteSize"].end-sizeBits; i < qubitList["ancillaFunctionSpriteSize"].end; i++) {
        sizeLevels.push_back({i});
    }
    functionTree("drawSpriteSized" + spriteName, sizeLevels, [&](int val) {
        if (val < 1 || val > maxSpriteHeight) {
            return std::string("");
        }
        return "drawSprite" + spriteName + "-" + std::to_string(val);
    });

    // The main outer function
    beginSubroutine("renderSprite" + spriteName);
        callSubroutine("locateSprite");
        callSubroutineIf("projectSprite", "ancillaFunctionSpriteDYPositive");
        callSubroutineIf("drawSpriteSized" + spriteName, "ancillaFunctionSpriteShouldDraw");
        callSubroutineInverseIf("projectSprite", "ancillaFunctionSpriteDYPositive");
        callSubroutineInverse("locateSprite");
    endSubroutine();

}

// Given a sprite name and world location, draw it (just flat with scaling)
void renderSprite(std::string spriteName) {
    callSubroutine("renderSprite" + spriteName);
}

// Given a sprite name and world location, draw it (just flat with scaling)
void renderSpriteIf(std::string spriteName, std::string regToCheck) {
    callSubroutineIf("renderSprite" + spriteName, regToCheck);
}

// Create all the functions to render an enemy
void functionRenderEnemy(std::string spriteName, std::string xCoord, std::string yCoord, std::string zCoord, std::vector<int> limits) {

    // We're never drawing two sprites at once, or a line and a sprite
    ancillaRelease("drawLine");
    ancillaRelease("renderLine");
    ancillaRelease("renderSprite");

    // Need the general sprite functions if not already defined
    functionDrawSpriteRow("pixelToDrawX", "pixelToDrawY");

    // Start recording the peak ancilla usage
    startPeakAncilla();
    functionProjectSprite(xCoord, yCoord, zCoord);

    // For each non-zero sprite, create a function to draw it
    for (int i=limits[0]; i<=limits[1]; i++) {
        for (int j=limits[2]; j<=limits[3]; j++) {
            std::string fullName = spriteName + "-" + std::to_string(i) + "-" + std::to_string(j);
            std::string fullName60 = fullName + "-60";
            if (spriteList.find(fullName60) != spriteList.end() && spriteList[fullName60].size() > 0) {
                bool hasOnes = false;
                for (int k=0; k<int(spriteList[fullName60].size()); k++) {
                    for (int l=0; l<int(spriteList[fullName60][k].size()); l++) {
                        if (spriteList[fullName60][k][l]) {
                            hasOnes = true;
                            break;
                        }
                    }
                    if (hasOnes) {
                        break;
                    }
                }
                if (hasOnes) {
                    functionRenderSprite(fullName);
                }
            }
        }
    }

    // See how many peak ancillas we used during the function
    int ancillasUsedInFunc = stopPeakAncilla();
    std::cout << "Peak ancillas used in render sprite: " << ancillasUsedInFunc << std::endl;
    ancillaReserve("renderSprite");
    ancillaReserveAgain("drawLine");
    ancillaReserveAgain("renderLine");

}

// Given a enemy name and world location, draw it (just flat with scaling)
void renderEnemy(std::string spriteName, std::string action, std::string frame) {
    std::string ancAction = ancillaLock(1, "ancillaRenderAction");
    std::string ancFrame = ancillaLock(1, "ancillaRenderFrame");
    for (int i=0; i<=maxAction; i++) {
        for (int j=0; j<=maxFrame; j++) {
            std::string fullName = spriteName + "-" + std::to_string(j) + "-" + std::to_string(i);
            std::string subroutineName = "renderSprite" + fullName;
            if (spriteList.find(fullName+"-60") != spriteList.end() && spriteList[fullName+"-60"].size() > 0 && subroutineNameToIndex.find(subroutineName) != subroutineNameToIndex.end()) {
                flipIfEqual(ancAction, action, i);
                flipIfEqual(ancFrame, frame, j);
                callSubroutineIfAnd(subroutineName, {ancAction, ancFrame});
                flipIfEqual(ancAction, action, i);
                flipIfEqual(ancFrame, frame, j);
            }
        }
    }
    ancillaFree(ancAction);
    ancillaFree(ancFrame);
}

// Get all of the lines that need drawing for a wall
std::vector<LineToRender> getWallLines(const Wall& wall) {
    std::vector<LineToRender> lines;
    auto addLine = [&](std::vector<int> start, std::vector<int> end) {
        lines.push_back({start, end});
    };

    // If it's a door
    std::string type = wall.type;
    if (type == "door") {

        // Same base locations
        std::vector<int> cornerTopLeft = wall.startLoc;
        std::vector<int> cornerBottomRight = wall.endLoc;
        std::vector<int> cornerBottomLeft = {cornerTopLeft[0], cornerTopLeft[1], cornerBottomRight[2]};
        std::vector<int> cornerTopRight = {cornerBottomRight[0], cornerBottomRight[1], cornerTopLeft[2]};
        std::string doorRegOpen = "door" + std::to_string(wall.id) + "Open";

        // Top line is the same
        addLine(cornerTopLeft, cornerTopRight);

        // Diagonal lines and the bottom line are adjusted by the open amount
        lines.push_back({cornerTopLeft, cornerBottomRight, "", doorRegOpen});
        lines.push_back({cornerTopRight, cornerBottomLeft, "", doorRegOpen});
        lines.push_back({cornerBottomLeft, cornerBottomRight, doorRegOpen, doorRegOpen});

    // If it's a line
    } else if (type == "line") {
        std::vector<int> corner1 = wall.startLoc;
        std::vector<int> corner2 = wall.endLoc;
        addLine(corner1, corner2);

    // If it's a floor with three points (rotated floor)
    } else if (type == "floor" && wall.startLoc.size() > 3) {
        std::vector<int> cornerBackRight = wall.endLoc;
        std::vector<int> cornerFrontLeft = {wall.startLoc[0], wall.startLoc[1], wall.startLoc[2]};
        std::vector<int> cornerFrontRight = {wall.startLoc[3], wall.startLoc[4], wall.startLoc[5]};
        std::vector<int> cornerBackLeft(3, 0);
        cornerBackLeft[0] = cornerFrontLeft[0] + (cornerBackRight[0] - cornerFrontRight[0]);
        cornerBackLeft[1] = cornerBackRight[1] + (cornerFrontLeft[1] - cornerFrontRight[1]);
        cornerBackLeft[2] = cornerFrontLeft[2];
        //std::cout << "cornerFrontLeft = " << cornerFrontLeft[0] << " " << cornerFrontLeft[1] << " " << cornerFrontLeft[2] << std::endl;
        //std::cout << "cornerFrontRight = " << cornerFrontRight[0] << " " << cornerFrontRight[1] << " " << cornerFrontRight[2] << std::endl;
        //std::cout << "cornerBackRight = " << cornerBackRight[0] << " " << cornerBackRight[1] << " " << cornerBackRight[2] << std::endl;
        //std::cout << "cornerBackLeft = " << cornerBackLeft[0] << " " << cornerBackLeft[1] << " " << cornerBackLeft[2] << std::endl;
        addLine(cornerFrontLeft, cornerFrontRight);
        addLine(cornerFrontRight, cornerBackRight);
        addLine(cornerBackRight, cornerBackLeft);
        addLine(cornerBackLeft, cornerFrontLeft);

    // If it's a floor
    } else if (type == "floor") {
        std::vector<int> cornerFrontLeft = wall.startLoc;
        std::vector<int> cornerBackRight = wall.endLoc;
        std::vector<int> cornerBackLeft = {cornerFrontLeft[0], cornerBackRight[1], cornerBackRight[2]};
        std::vector<int> cornerFrontRight = {cornerBackRight[0], cornerFrontLeft[1], cornerFrontLeft[2]};
        addLine(cornerFrontLeft, cornerFrontRight);
        addLine(cornerFrontRight, cornerBackRight);
        addLine(cornerBackRight, cornerBackLeft);
        addLine(cornerBackLeft, cornerFrontLeft);

    // If it's a button
    } else if (type == "button") {

        std::vector<int> cornerTopLeft = wall.startLoc;
        std::vector<int> cornerBottomRight = wall.endLoc;
        std::vector<int> cornerTopRight = {cornerBottomRight[0], cornerBottomRight[1], cornerTopLeft[2]};
        std::vector<int> cornerBottomLeft = {cornerTopLeft[0], cornerTopLeft[1], cornerBottomRight[2]};

        double leftRatio = 0.2;
        double rightRatio = 0.55;
        double topRatio = 0.1;
        double middleRatio = 0.43;
        std::vector<int> cornerInterior1TopLeft = {roundInt((1-leftRatio)*cornerTopLeft[0] + leftRatio*cornerTopRight[0]), roundInt((1-leftRatio)*cornerTopLeft[1] + leftRatio*cornerTopRight[1]), roundInt((1-topRatio)*cornerTopLeft[2] + topRatio*cornerBottomRight[2])};
        std::vector<int> cornerInterior1BottomRight = {roundInt((1-rightRatio)*cornerTopLeft[0] + rightRatio*cornerTopRight[0]), roundInt((1-rightRatio)*cornerTopLeft[1] + rightRatio*cornerTopRight[1]), roundInt((1-middleRatio)*cornerTopLeft[2] + middleRatio*cornerBottomRight[2])};
        std::vector<int> cornerInterior1TopRight = {cornerInterior1BottomRight[0], cornerInterior1BottomRight[1], cornerInterior1TopLeft[2]};
        std::vector<int> cornerInterior1BottomLeft = {cornerInterior1TopLeft[0], cornerInterior1TopLeft[1], cornerInterior1BottomRight[2]};
        std::vector<int> cornerInterior2BottomRight = {cornerInterior1BottomRight[0], cornerInterior1BottomRight[1], roundInt(topRatio*cornerTopLeft[2] + (1-topRatio)*cornerBottomRight[2])};
        std::vector<int> cornerInterior2TopLeft = {cornerInterior1TopLeft[0], cornerInterior1TopLeft[1], roundInt(middleRatio*cornerTopLeft[2] + (1-middleRatio)*cornerBottomRight[2])};
        std::vector<int> cornerInterior2TopRight = {cornerInterior2BottomRight[0], cornerInterior2BottomRight[1], cornerInterior2TopLeft[2]};
        std::vector<int> cornerInterior2BottomLeft = {cornerInterior2TopLeft[0], cornerInterior2TopLeft[1], cornerInterior2BottomRight[2]};

        double lineRatio = 0.75;
        double lineTopRatio = 0.20;
        std::vector<int> lineTop = {roundInt((1-lineRatio)*cornerTopLeft[0] + lineRatio*cornerTopRight[0]), roundInt((1-lineRatio)*cornerTopLeft[1] + lineRatio*cornerTopRight[1]), roundInt((1-lineTopRatio)*cornerTopLeft[2] + lineTopRatio*cornerBottomRight[2])};
        std::vector<int> lineBottom = {roundInt((1-lineRatio)*cornerTopLeft[0] + lineRatio*cornerTopRight[0]), roundInt((1-lineRatio)*cornerTopLeft[1] + lineRatio*cornerTopRight[1]), roundInt(lineTopRatio*cornerTopLeft[2] + (1-lineTopRatio)*cornerBottomRight[2])};

        addLine(cornerTopLeft, cornerTopRight);
        addLine(cornerTopRight, cornerBottomRight);
        addLine(cornerBottomRight, cornerBottomLeft);
        addLine(cornerBottomLeft, cornerTopLeft);
        addLine(cornerInterior1TopLeft, cornerInterior1TopRight);
        addLine(cornerInterior1TopRight, cornerInterior1BottomRight);
        addLine(cornerInterior1BottomRight, cornerInterior1BottomLeft);
        addLine(cornerInterior1BottomLeft, cornerInterior1TopLeft);
        addLine(cornerInterior2TopLeft, cornerInterior2TopRight);
        addLine(cornerInterior2TopRight, cornerInterior2BottomRight);
        addLine(cornerInterior2BottomRight, cornerInterior2BottomLeft);
        addLine(cornerInterior2BottomLeft, cornerInterior2TopLeft);
        addLine(lineTop, lineBottom);

    // 3-point wall
    } else if (wall.startLoc.size() > 3) {
        std::vector<int> corner1 = wall.startLoc;
        std::vector<int> corner2 = {wall.startLoc[3], wall.startLoc[4], wall.startLoc[5]};
        std::vector<int> corner3 = wall.endLoc;
        if (type == "both") {
            addLine(corner1, corner2);
        }
        addLine(corner2, corner3);
        addLine(corner1, corner3);

    // If it's a normal wall
    } else {
        std::vector<int> cornerTopLeft = wall.startLoc;
        std::vector<int> cornerBottomRight = wall.endLoc;
        std::vector<int> cornerBottomLeft = {cornerTopLeft[0], cornerTopLeft[1], cornerBottomRight[2]};
        std::vector<int> cornerTopRight = {cornerBottomRight[0], cornerBottomRight[1], cornerTopLeft[2]};
        addLine(cornerTopLeft, cornerTopRight);
        addLine(cornerBottomRight, cornerBottomLeft);
        if (type == "left" || type == "both") {
            addLine(cornerBottomLeft, cornerTopLeft);
        }
        if (type == "right" || type == "both") {
            addLine(cornerTopRight, cornerBottomRight);
        }
    }

    return lines;
}

// Function that renders a room
void functionRenderRoom(Room room) {

    // Start the function
    ancillaRelease("renderRoom");
    startPeakAncilla();
    beginSubroutine("renderRoom" + std::to_string(room.id));

        // Get the location of the origin relative to the player, everything is then based on this
        int recLines = startRecording();
        startRenderingLines();
        stopRecording(recLines);

        // For each core, split everything
        beginParallel();
        for (int core=0; core<numCores; core++) {

            // For each wall
            int startWall = core * (room.walls.size() / numCores);
            int endWall = (core+1) * (room.walls.size() / numCores);
            if (core == numCores-1) {
                endWall = room.walls.size();
            }
            std::vector<LineToRender> lines;
            for (int i=startWall; i<endWall; i++) {

                // If not visible, skip it
                if (!walls[room.walls[i]].visible) {
                    continue;
                }

                // Debug output
                if (debugRender) {
                    outputReg("Rendering wall " + std::to_string(room.walls[i]));
                }

                // Add all the lines of this wall
                std::vector<LineToRender> wallLines = getWallLines(walls[room.walls[i]]);
                lines.insert(lines.end(), wallLines.begin(), wallLines.end());

            }

            renderLines(lines);

            // For each enemy
            if (!simpleRooms) {
                int startEnemy = core * (room.enemies.size() / numCores);
                int endEnemy = (core+1) * (room.enemies.size() / numCores);
                if (core == numCores-1) {
                    endEnemy = room.enemies.size();
                }
                std::string actionCheck = ancillaLock(1, "ancillaActionCheck");
                std::string isDead = ancillaLock(1, "ancillaIsDead");
                for (int i=startEnemy; i<endEnemy; i++) {
                    std::string id = "enemy" + std::to_string(room.enemies[i]);

                    // Copy the location and action
                    int rec = startRecording();
                    copyTC(id+"X", "enemyDrawX");
                    copyTC(id+"Y", "enemyDrawY");
                    copyTC(id+"Z", "enemyDrawZ");

                    // If it's dead then the action just depends on if we've picked up its ammo
                    flipIfEqual(isDead, id+"Health", 0);
                    setValIfAnd("enemyDrawAction", 5, {isDead, id+"PickedUp"});
                    x(id+"PickedUp");
                    setValIfAnd("enemyDrawAction", 6, {isDead, id+"PickedUp"});
                    x(id+"PickedUp");
                    x(isDead);
                    copyIf(id+"State", "enemyDrawAction", isDead);
                    x(isDead);

                    // Choice of frame counter depends how many frames for this action, or if dead then 
                    // the state is instead the animation frame
                    copyIf(subreg(id+"State", 0, qubitList[id+"State"].amount-frameDuplication), "enemyDrawFrame", isDead);
                    std::string enemyName = enemies[room.enemies[i]].name;
                    for (size_t j=0; j<framesPerAction[enemyName].size(); j++) {
                        if (j == 5 || j == 6) {
                            continue;
                        }
                        int frameCountNum = std::log2(framesPerAction[enemyName][j]);
                        std::string regName = "frameCounter"+std::to_string(frameCountNum);
                        std::string frameCountSubreg = subreg(regName, 0, qubitList[regName].amount-frameDuplication);
                        flipIfEqual(actionCheck, "enemyDrawAction", j);
                        copyIf(frameCountSubreg, "enemyDrawFrame", actionCheck);
                        flipIfEqual(actionCheck, "enemyDrawAction", j);
                    }

                    // Render the enemy, uncomputing afterwards
                    stopRecording(rec);
                    //outputReg("Draw action ", "enemyDrawAction");
                    //outputReg("Draw frame ", "enemyDrawFrame");
                    renderEnemy(enemies[room.enemies[i]].name, "enemyDrawAction", "enemyDrawFrame");
                    uncomputeRecording(rec);

                }
                ancillaFree(actionCheck);
                ancillaFree(isDead);
            }

            // For each pickup
            if (!simpleRooms) {
                int startPickup = core * (room.pickups.size() / numCores);
                int endPickup = (core+1) * (room.pickups.size() / numCores);
                if (core == numCores-1) {
                    endPickup = room.pickups.size();
                }
                for (int i=startPickup; i<endPickup; i++) {
                    std::string id = "pickup" + std::to_string(room.pickups[i]);
                    int xLoc = pickups[room.pickups[i]].loc[0];
                    int yLoc = pickups[room.pickups[i]].loc[1];
                    int zLoc = pickups[room.pickups[i]].loc[2];
                    setValTC("enemyDrawX", xLoc);
                    setValTC("enemyDrawY", yLoc);
                    setValTC("enemyDrawZ", zLoc);
                    std::string pickupCollected = "pickup" + std::to_string(room.pickups[i]) + "Collected";
                    x(pickupCollected);
                    renderSpriteIf(pickupNames[pickups[room.pickups[i]].name], pickupCollected);
                    x(pickupCollected);
                    setValTC("enemyDrawX", xLoc);
                    setValTC("enemyDrawY", yLoc);
                    setValTC("enemyDrawZ", zLoc);
                }
            }

            // Finish this core's work
            sectionParallel();

        }

        // Finish the parallel block
        endParallel();
        uncomputeRecording(recLines);

    endSubroutine();

    // Reserve ancillas
    int ancillasUsedInFunc = stopPeakAncilla();
    std::cout << "Peak ancillas used in render room: " << ancillasUsedInFunc << std::endl;
    ancillaReserve("renderRoom");

}



