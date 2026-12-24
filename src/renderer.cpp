#include "renderer.h"
#include "globals.h"
#include "levels.h"
#include "registers.h"
#include "binary.h"
#include "draw.h"
#include <numeric>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>

// ------------------------------------------
//               INTEGER MATHS
// ------------------------------------------

// The circuit uses registers with a fixed number of qubits, so to get the same results we need to
// wrap around in the same way. This takes the lowest bits of a number as a signed value
static int wrap(int64_t val, int bits) {
    int64_t range = int64_t(1) << bits;
    val &= range - 1;
    return val >= range/2 ? val - range : val;
}
static int wrap(int64_t val) {
    return wrap(val, qubitsPer);
}

// Copying to a smaller register keeps the sign and then the lowest bits
static int shrink(int val, int bits) {
    int low = val & ((1 << (bits-1)) - 1);
    return val < 0 ? low - (1 << (bits-1)) : low;
}

// Rotate the bits of a number to the left
static int64_t rotate(int64_t val, int shift, int bits) {
    int64_t mask = (int64_t(1) << bits) - 1;
    val &= mask;
    return ((val << shift) | (val >> (bits - shift))) & mask;
}

// Shift left whilst keeping the sign, with anything that doesn't fit ending up at the bottom
static int shiftLeftSigned(int val, int shift) {
    int64_t low = rotate(val, shift, qubitsPer-1);
    if (val < 0) {
        low ^= (1 << shift) - 1;
        low |= int64_t(1) << (qubitsPer-1);
    }
    return wrap(low);
}

// Division rounding towards zero, with division by zero giving all ones. Whatever is already in the
// remainder is flipped with the thing being divided
static int divide(int val, int by, int& remainder) {
    int64_t top = std::abs(int64_t(val)) ^ remainder;
    int64_t bottom = std::abs(int64_t(by));
    int64_t result = (int64_t(1) << qubitsPer) - 1;
    if (bottom != 0) {
        result = top / bottom;
        top %= bottom;
    }
    remainder = top;
    return wrap((val < 0) != (by < 0) ? -result : result);
}
static int divide(int val, int by) {
    int remainder = 0;
    return divide(val, by, remainder);
}

// Comparing two registers looks at the sign of the difference, which can wrap
static bool lessOrEqual(int a, int b) {
    return wrap(int64_t(b) - a) >= 0;
}

// Project onto the screen
static int project(int val, int depth, int centre) {
    return wrap(int64_t(divide(wrap(int64_t(val) * eY), depth)) + centre);
}

// ------------------------------------------
//                  SETUP
// ------------------------------------------

Renderer::Renderer(const Simulator& simToUse) : sim(simToUse), screen(screenWidth*screenHeight, 0) {
    initLevel();
    checkLevel(false);
    initQubitList();
}

// Get the value of a register
int Renderer::get(const std::string& name) const {
    return sim.getRegister(currentState, name);
}

// Get a sprite, loading it if this is the first time
static const std::vector<std::vector<bool>>& getSprite(const std::string& name, const std::function<void()>& load) {
    if (spriteList.find(name) == spriteList.end()) {
        load();
    }
    return spriteList[name];
}

// ------------------------------------------
//             2D THINGS (e.g. UI)
// ------------------------------------------

// Everything is drawn by flipping pixels, such that things are visible on top of each other
void Renderer::flipPixel(int x, int y) {
    if (x >= 0 && x < screenWidth && y >= 0 && y < screenHeight) {
        screen[y*screenWidth + x] ^= 1;
    }
}

// Draw something at a fixed location, given the file relative to the sprites folder
void Renderer::drawStaticSprite(const std::string& name, int x, int y) {
    const auto& sprite = getSprite(name, [&]() {
        loadPPM("sprites/" + name + ".ppm", name);
    });
    for (size_t i = 0; i < sprite.size(); i++) {
        for (size_t j = 0; j < sprite[i].size(); j++) {
            if (sprite[i][j]) {
                flipPixel(x + i, y + j);
            }
        }
    }
}

// Draw the value of a register
void Renderer::drawRegister(const std::string& name, int x, int y, bool isBig) {

    // The range is as in the circuit, anything outside of it is shown as all zeros
    const qubitDescription& description = qubitList.at(name);
    int val = get(name);
    int numDigits = 3;
    std::vector<int> digits(numDigits, 0);
    if (val >= description.min && val < description.max) {
        digits = toDenary(val, numDigits);
    }
    int spacing = 1 + (isBig ? 8 : 3);
    for (int i = 0; i < numDigits; i++) {

        // Anything before the first digit is left blank
        if (digits[i] > 9) {
            continue;
        }
        std::string spriteName = "numbers-" + std::to_string(digits[i]) + (isBig ? "-0" : "-1");
        const auto& sprite = getSprite(spriteName, []() {
            loadPPMSheet("sprites/numbers/numbers.ppm", "numbers", 20, 20, 1);
        });
        for (size_t j = 0; j < sprite.size(); j++) {
            for (size_t k = 0; k < sprite[j].size(); k++) {
                if (sprite[j][k]) {
                    flipPixel(x + i*spacing + j, y + k);
                }
            }
        }
    }

}

// ------------------------------------------
//                  LINES
// ------------------------------------------

// Draw a line between two points on the screen, not including the ends
void Renderer::drawScreenLine(int x1, int y1, int x2, int y2) {
    const int shift = 5;
    bool isSteep = std::abs(x2 - x1) <= std::abs(y2 - y1);
    int length = isSteep ? std::abs(y2 - y1) : std::abs(x2 - x1);
    int gradient = ((isSteep ? std::abs(x2 - x1) : std::abs(y2 - y1)) << shift) / length;
    int stepLong = (isSteep ? y1 <= y2 : x1 <= x2) ? 1 : -1;
    int stepShort = (isSteep ? x1 <= x2 : y1 <= y2) ? gradient : -gradient;
    int posLong = isSteep ? y1 : x1;
    int posShort = (isSteep ? x1 : y1) << shift;
    for (int i = 1; i < length; i++) {
        posLong += stepLong;
        posShort += stepShort;
        int x = isSteep ? posShort >> shift : posLong;
        int y = isSteep ? posLong : posShort >> shift;
        if (y < screenHeight - barHeight) {
            flipPixel(x, y);
        }
    }
}

// Rotate a point to be relative to the player
Renderer::LineEnd Renderer::toCamera(const std::vector<int>& point, int extraZ) const {
    int64_t diffX = point[0] - playerX;
    int64_t diffY = point[1] - playerY;
    int64_t diffZ = playerZ - point[2] - extraZ;
    LineEnd end;
    end.x = wrap(diffX*cosTheta + diffY*sinTheta);
    end.y = wrap(diffY*cosTheta - diffX*sinTheta);
    end.z = wrap(diffZ * (1 << leftShift));
    end.zScaled = wrap(diffZ * 51); // 1.6 times bigger, since the screen is wider than it is tall
    return end;
}

// Clip a line against each side of the view
void Renderer::clipLine(LineEnd& p1, LineEnd& p2, bool outFar1, bool outFar2) const {
    const int clipShift = 5;
    const int64_t diffX = wrap(int64_t(p2.x) - p1.x);
    const int64_t diffY = wrap(int64_t(p2.y) - p1.y);
    const int64_t diffZ = wrap(int64_t(p2.z) - p1.z);
    const int64_t diffZScaled = wrap(int64_t(p2.zScaled) - p1.zScaled);

    // The remainder isn't cleared by the circuit between divisions, so here we also keep it
    int remainder = 0;

    // Move a point along the line by some fraction. The scaled z is only updated by the top and
    // bottom planes, since it's not needed after that
    auto move = [&](LineEnd& p, int sign, int64_t top, int64_t bottom, bool moveScaled) {
        int64_t t = divide(shiftLeftSigned(wrap(top), clipShift), wrap(bottom), remainder);
        auto moveBy = [&](int& val, int64_t diff) {
            val = wrap(val + sign * int64_t(wrap(diff*t) >> clipShift));
        };
        moveBy(p.x, diffX);
        moveBy(p.z, diffZ);
        if (moveScaled) {
            moveBy(p.zScaled, diffZScaled);
        }
    };

    // Top
    bool out1 = lessOrEqual(p1.zScaled, wrap(-int64_t(p1.y)));
    bool out2 = lessOrEqual(p2.zScaled, wrap(-int64_t(p2.y)));
    if (out1) {
        move(p1, 1, int64_t(p1.zScaled) + p1.y, -(diffZScaled + diffY), true);
        p1.y = wrap(-int64_t(p1.zScaled));
    }
    if (out2) {
        move(p2, -1, int64_t(p2.zScaled) + p2.y, diffZScaled + diffY, true);
        p2.y = wrap(-int64_t(p2.zScaled));
    }

    // Bottom
    out1 = lessOrEqual(p1.y, p1.zScaled);
    out2 = lessOrEqual(p2.y, p2.zScaled);
    if (out1) {
        move(p1, 1, int64_t(p1.y) - p1.zScaled, diffZScaled - diffY, true);
        p1.y = p1.zScaled;
    }
    if (out2) {
        move(p2, -1, int64_t(p2.y) - p2.zScaled, diffY - diffZScaled, true);
        p2.y = p2.zScaled;
    }

    // Near
    out1 = p1.y <= nearDist;
    out2 = p2.y <= nearDist;
    if (out1) {
        move(p1, 1, int64_t(nearDist) - p1.y, diffY, false);
        p1.y = nearDist;
    }
    if (out2) {
        move(p2, -1, int64_t(p2.y) - nearDist, diffY, false);
        p2.y = nearDist;
    }

    // Far, for which the circuit uses the checks from before any clipping
    if (outFar1) {
        move(p1, 1, int64_t(farDist) - p1.y, diffY, false);
        p1.y = farDist;
    }
    if (outFar2) {
        move(p2, -1, int64_t(p2.y) - farDist, diffY, false);
        p2.y = farDist;
    }

    // Right
    out1 = lessOrEqual(p1.y, p1.x);
    out2 = lessOrEqual(p2.y, p2.x);
    if (out1) {
        move(p1, 1, int64_t(p1.x) - p1.y, diffY - diffX, false);
        p1.y = p1.x;
    }
    if (out2) {
        move(p2, -1, int64_t(p2.x) - p2.y, diffX - diffY, false);
        p2.y = p2.x;
    }

    // Left
    out1 = lessOrEqual(p1.x, wrap(-int64_t(p1.y)));
    out2 = lessOrEqual(p2.x, wrap(-int64_t(p2.y)));
    if (out1) {
        move(p1, 1, -int64_t(p1.x) - p1.y, diffY + diffX, false);
        p1.y = wrap(-int64_t(p1.x));
    }
    if (out2) {
        move(p2, -1, int64_t(p2.x) + p2.y, diffY + diffX, false);
        p2.y = wrap(-int64_t(p2.x));
    }

}

// Draw a line given each end relative to the player
void Renderer::drawWorldLine(LineEnd p1, LineEnd p2) {

    // Check which sides of the view each end is outside of
    auto getOutside = [](const LineEnd& p) {
        int minusY = wrap(-int64_t(p.y));
        return std::vector<bool>{
            lessOrEqual(p.y, p.x), lessOrEqual(p.x, minusY),
            lessOrEqual(p.zScaled, minusY), lessOrEqual(p.y, p.zScaled),
            p.y <= nearDist, p.y >= farDist
        };
    };
    std::vector<bool> outside1 = getOutside(p1);
    std::vector<bool> outside2 = getOutside(p2);
    bool needsClipping = false;
    for (size_t i = 0; i < outside1.size(); i++) {
        if (outside1[i] && outside2[i]) {
            return;
        }
        needsClipping = needsClipping || outside1[i] || outside2[i];
    }
    if (needsClipping) {
        clipLine(p1, p2, outside1[5], outside2[5]);
    }

    // Convert to screen coordinates
    int x1 = shrink(project(p1.x, p1.y, eX), 10);
    int y1 = shrink(project(p1.z, p1.y, eZ), 10);
    int x2 = shrink(project(p2.x, p2.y, eX), 10);
    int y2 = shrink(project(p2.z, p2.y, eZ), 10);
    auto isValid = [](int x, int y) {
        return x >= 0 && x <= maxLineX && y >= 0 && y <= maxLineY;
    };
    if (isValid(x1, y1) && isValid(x2, y2) && (x1 != x2 || y1 != y2)) {
        drawScreenLine(x1, y1, x2, y2);
    }

}

// ------------------------------------------
//                 SPRITES
// ------------------------------------------

// Draw a sprite in the world, given e.g. sheet="imp" and pose="0-1"
void Renderer::drawWorldSprite(const std::string& sheet, const std::string& pose, int xCoord, int yCoord, int zCoord) {

    // Rotate and project, giving the centre as well as the top and bottom
    int64_t diffX = wrap(int64_t(xCoord) - playerX);
    int64_t diffY = wrap(int64_t(yCoord) - playerY);
    int64_t diffZ = wrap(int64_t(zCoord) - playerZ);
    int dX = wrap(diffX*cosTheta + diffY*sinTheta);
    int dY = wrap(diffY*cosTheta - diffX*sinTheta);
    int dZ = wrap(-rotate(diffZ, leftShift, qubitsPer));
    if (dY < 1) {
        return;
    }
    int x = project(dX, dY, eX);
    int bottom = project(dZ, dY, eZ);
    int top = project(wrap(int64_t(dZ) - spriteWorldHeight*(1 << leftShift)), dY, eZ);
    int size = wrap(int64_t(bottom) - top);
    if (x > screenWidth-10 || x < 10 || bottom < 10 || size < 1 || size > maxSpriteHeight) {
        return;
    }

    // There's a different version of the sprite for each size
    std::string sizeString = std::to_string(size);
    const auto& sprite = getSprite(sheet + "-" + pose + "-" + sizeString, [&]() {
        loadPPMSheet("sprites/" + sheet + "/" + sheet + "-" + sizeString + ".ppm", sheet + "-" + sizeString, size, size, 1);
    });
    int yRange = 1 << 10;
    for (size_t i = 0; i < sprite.size(); i++) {
        for (size_t j = 0; j < sprite[i].size(); j++) {
            int y = (top + int(j)) & (yRange - 1);
            if (sprite[i][j] && y < screenHeight - barHeight) {
                flipPixel(x - size/2 + int(i), y);
            }
        }
    }

}

// ------------------------------------------
//                 THE GAME
// ------------------------------------------

// Whether the player is on a floor, the same as in checkCollision
static bool isOnFloor(const Wall& wall, int playerX, int playerY) {

    // If it's a rectangle
    if (wall.startLoc.size() <= 3 || wall.startLoc[0] == wall.endLoc[0] || wall.startLoc[1] == wall.endLoc[1]) {
        return playerX >= std::min(wall.startLoc[0], wall.endLoc[0]) && playerX <= std::max(wall.startLoc[0], wall.endLoc[0])
            && playerY >= std::min(wall.startLoc[1], wall.endLoc[1]) && playerY <= std::max(wall.startLoc[1], wall.endLoc[1]);
    }

    // If it's rotated, check how far along and away from the line through the middle we are
    const std::vector<int>& s = wall.startLoc;
    int thickness = std::sqrt(std::pow(s[0]-s[3], 2) + std::pow(s[1]-s[4], 2)) / 2;
    int startX = (s[0] + s[3]) / 2;
    int startY = (s[1] + s[4]) / 2;
    int endX = startX + (wall.endLoc[0] - s[3]);
    int endY = startY + (wall.endLoc[1] - s[4]);
    int xDiff = startX - endX;
    int yDiff = endY - startY;
    int gcd = std::abs(std::gcd(xDiff, yDiff));
    xDiff /= gcd;
    yDiff /= gcd;
    int extra = thickness*std::sqrt(xDiff*xDiff + yDiff*yDiff);
    int distance = wrap(int64_t(playerX)*yDiff + int64_t(playerY)*xDiff) - (startX*yDiff + startY*xDiff);
    int along = wrap(int64_t(playerX)*xDiff - int64_t(playerY)*yDiff);
    int alongStart = startX*xDiff - startY*yDiff;
    int alongEnd = endX*xDiff - endY*yDiff;
    return std::abs(distance) <= extra && along <= alongStart && along >= alongEnd;

}

// Which height the player is at in this room, including the head bob
int Renderer::getPlayerZ(const Room& room) const {
    int z = playerStartZ;
    for (int id : room.walls) {
        if (walls[id].startLoc.size() > 0 && walls[id].type == "floor" && isOnFloor(walls[id], playerX, playerY)) {
            z += walls[id].startLoc[2];
            break;
        }
    }
    int headBob = get("headBob");
    int half = 1 << (qubitList.at("headBob").amount - 1);
    return z + (headBob >= half ? half - headBob : headBob);
}

// Draw everything in a room
void Renderer::drawRoom(const Room& room) {
    playerZ = getPlayerZ(room);

    // The walls, noting that doors can be partially open
    auto getExtra = [&](const std::string& name) {
        return name == "" ? 0 : get(name);
    };
    for (int id : room.walls) {
        if (walls[id].visible) {
            for (const LineToRender& line : getWallLines(walls[id])) {
                drawWorldLine(toCamera(line.start, getExtra(line.startAddZ)), toCamera(line.end, getExtra(line.endAddZ)));
            }
        }
    }
    if (simpleRooms) {
        return;
    }

    // The enemies, with the frame being based on either a global counter or how long it's been dead. If
    // there's no register for where one is then it never moves
    auto getLoc = [&](const std::string& name, int startLoc) {
        return sim.registers.count(name) ? get(name) : startLoc;
    };
    for (int id : room.enemies) {
        const Enemy& enemy = enemies[id];
        std::string idString = "enemy" + std::to_string(id);

        // If it's dead then the action just depends on if we've picked up its ammo
        int state = get(idString + "State");
        bool isDead = get(idString + "Health") == 0;
        int action = isDead ? (get(idString + "PickedUp") ? 5 : 6) : state;
        const std::vector<int>& frames = framesPerAction[enemy.name];
        if (action >= int(frames.size()) || action > maxAction) {
            continue;
        }
        int counter;
        if (isDead) {
            counter = state;
        } else if (action == 5 || action == 6) {
            counter = 0;
        } else {
            counter = get("frameCounter") % frames[action];
        }
        int frame = counter >> frameDuplication;
        if (frame <= maxFrame) {
            drawWorldSprite(enemy.name, std::to_string(frame) + "-" + std::to_string(action), getLoc(idString + "X", enemy.startLoc[0]), getLoc(idString + "Y", enemy.startLoc[1]), enemy.startLoc[2]);
        }
    }

    // The pickups. If there's no register for one then it can't be collected
    for (int id : room.pickups) {
        const Pickup& pickup = pickups[id];
        std::string reg = "pickup" + std::to_string(id) + "Collected";
        if (sim.registers.count(reg) == 0 || get(reg) == 0) {
            std::string pose = pickupNames[pickup.name].substr(std::string("pickups-").size());
            drawWorldSprite("pickups", pose, pickup.loc[0], pickup.loc[1], pickup.loc[2]);
        }
    }

}

// Draw the normal game screen
void Renderer::drawGame() {

    // Where the player is
    playerX = get("playerX");
    playerY = get("playerY");
    double angle = get("playerAngle") * M_PI / 180.0;
    cosTheta = int((1 << leftShift) * cos(angle));
    sinTheta = int((1 << leftShift) * sin(angle));

    // Draw whichever room they're in
    for (const Room& room : level) {
        if (playerX >= room.minX && playerX <= room.maxX && playerY >= room.minY && playerY <= room.maxY) {
            drawRoom(room);
        }
    }

    // The weapon
    std::string frame = std::to_string(get("weaponFrame") + 1);
    int weapon = get("currentWeapon");
    if (weapon == 0) {
        drawStaticSprite("weapons/fists/fists" + frame, 105, 126);
    } else if (weapon == 1) {
        drawStaticSprite("weapons/pistol/pistol" + frame, 135, 101);
    }

    // The status bar
    drawStaticSprite("ui/ui", 0, 169);
    drawRegister("ammoBullets", 37, 169, true);
    drawRegister("health", 72, 169, true);
    drawRegister("armor", 170, 169, true);
    drawRegister("ammoBullets", 235, 166, false);
    drawRegister("ammoShells", 235, 172, false);

}

// Draw everything, returning one byte per pixel (row by row)
const std::vector<uint8_t>& Renderer::draw(const std::vector<uint8_t>& state) {
    currentState = state;
    std::fill(screen.begin(), screen.end(), 0);

    // Pick between the different screens
    bool postIntro = get("postIntro");
    bool postMain = get("postMain");
    bool postLife = get("postLife");
    if (!postIntro && !postMain && !postLife) {
        drawStaticSprite("ui/intro", 0, 0);
    } else if (postIntro && !postMain && !postLife) {
        drawGame();
    } else if (postIntro && !postMain && postLife) {
        drawStaticSprite("ui/death", 0, 0);
    } else if (postIntro && postMain && !postLife) {

        // The ending is picked at "random"
        bool xIsOdd = get("playerX") & 1;
        bool yIsOdd = get("playerY") & 1;
        int ending = xIsOdd ? (yIsOdd ? 1 : 3) : (yIsOdd ? 2 : 4);
        drawStaticSprite("ui/endings/ending" + std::to_string(ending), 0, 0);

    }
    return screen;
}
