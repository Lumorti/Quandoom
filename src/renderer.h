#pragma once
#include "simulator.h"
#include <vector>
#include <cstdint>

struct Room;

// Draws the screen classically given the state of the game, for circuits which only do the logic.
// This uses the same integer maths as the circuit, so everything should be the same to the pixel
class Renderer {
public:

    // Load the level. The sprites are only loaded when needed, from the sprites folder
    Renderer(const Simulator& simToUse);

    // Draw everything, returning one byte per pixel (row by row)
    const std::vector<uint8_t>& draw(const std::vector<uint8_t>& state);

private:

    const Simulator& sim;
    std::vector<uint8_t> screen;
    std::vector<uint8_t> currentState;

    // Everything about where the player is looking from
    int playerX, playerY, playerZ;
    int cosTheta, sinTheta;

    // Get the value of a register
    int get(const std::string& name) const;

    // One end of a line, relative to the player
    struct LineEnd {
        int x, y, z, zScaled;
    };

    // The different things to draw
    void flipPixel(int x, int y);
    void drawStaticSprite(const std::string& name, int x, int y);
    void drawRegister(const std::string& name, int x, int y, bool isBig);
    void drawScreenLine(int x1, int y1, int x2, int y2);
    void drawWorldLine(LineEnd p1, LineEnd p2);
    void clipLine(LineEnd& p1, LineEnd& p2, bool outFar1, bool outFar2) const;
    LineEnd toCamera(const std::vector<int>& point, int extraZ) const;
    void drawWorldSprite(const std::string& sheet, const std::string& pose, int x, int y, int z);
    void drawRoom(const Room& room);
    void drawGame();

    // Which height the player is at in this room, including the head bob
    int getPlayerZ(const Room& room) const;

};
