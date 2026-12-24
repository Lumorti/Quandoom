#pragma once
#include "globals.h"

// The flags for whether the player is in the current room, these should be locked before creating any 
// of the functions and then freed at the end
void lockRoomFlags();
void freeRoomFlags();

// Check if the player is in a wall, assuming that they're in the given room
void flipIfInWall(std::string regToFlip, const Wall& wall, const Room& room);

// Function that moves the player, unless that would put them in a wall
void functionMovement(std::vector<Room> rooms);

// Function per room, given the register saying whether the player just fired
void functionRoomLogic(std::vector<Room> rooms, std::string hasFired);

// Given a room object, process it and then render it if the user is in it
void processRoomIfInside(Room room);

// How far a door can open
int getDoorMax(const Wall& wall);
