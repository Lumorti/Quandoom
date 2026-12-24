#pragma once
#include <vector>
#include <string>
#include <iostream>
#include <algorithm>
#include <math.h>
#include "globals.h"

// ------------------------------------------
//               CONVERTERS
// ------------------------------------------

// Convert to a binary array e.g. 32 = {1, 0, 0, 0, 0}
std::vector<int> toBinary(int val, int bits);

// Convert to a denary value from a binary array, two's complement
int toDenaryTC(std::vector<int> val);

// Convert to a binary array in two's complement e.g. -16 = {1, 1, 0, 0, 0}
std::vector<int> toBinaryTC(int val, int bits);
    
// Convert to a denary array e.g. 32 = {10, 10, 3, 2} (10 is used as padding)
std::vector<int> toDenary(int val, int bits);

// Convert to a denary array e.g. 32 = {3, 2} (no padding)
std::vector<int> toDenary(int val);
	
// Convert to a denary value from a binary array
int toDenary(std::vector<int> val);
	
// ------------------------------------------
//           SETTERS / FLIPPERS
// ------------------------------------------

// Set a blank register to a certain value
void setVal(std::string destQubit, int val);

// Set a blank register to a certain value, two's complement
void setValTC(std::string destQubit, int val);

// Set a blank register to a certain value, two's complement, if another register is true
void setValTCIfAnd(std::string regToSet, int newVal, std::string regToCheck);

// Set a blank register to a certain value, two's complement, if another register is all ones
void setValTCIfAnd(std::string regToSet, int newVal, std::vector<std::string> regsToCheck);

// Flip an entire register if a register is all ones
void flipIf(std::string regToFlip, std::string regToCheck);

// Flip an entire register if several registers are all ones
void flipIfAnd(std::string regToFlip, std::vector<std::string> regsToCheck);

// Flip an entire register if several registers are non-zero
void flipIfOr(std::string regToFlip, std::vector<std::string> regsToCheck);

// Flip an entire register if a register has a certain value
void flipIfEqual(std::string regToFlip, std::string regToCheck, int checkVal);

// Flip an entire register if a register has a certain value, if another reg is all true
void flipIfEqualIf(std::string regToFlip, std::string regToCheck, int checkVal, std::string regIf);

// Flip an entire register if two registers have the same value
void flipIfEqual(std::string regToFlip, std::string regToCheck, std::string regToCheck2);

// Flip an entire register if a register has a value less than another register
void flipIfLessOrEqual(std::string regToFlip, std::string regToCheck, std::string regToCheck2);
    
// Convert to how a value is stored in a register, given its base and scale. If it's between two 
// values then this rounds up, so (register < val) is the same as (stored < toStored(val))
int toStored(const std::string& reg, int val);

// Flip a register if another register (unsigned) is within some range (inclusive)
void flipIfInRange(std::string regToFlip, std::string regToCheck, int minVal, int maxVal);

// Set a blank register to i if another register (unsigned) is in the ith range (inclusive), assuming 
// the ranges don't overlap, otherwise leaving it as zero
void setValFromRanges(std::string regToSet, std::string regToCheck, const std::vector<std::pair<int, int>>& ranges);

// Flip a register if a value is negative
void flipIfNegTC(std::string toFlip, std::string toCheck);

// Set a blank register to a certain value if another register is all ones
void setValIf(std::string regToSet, int newVal, std::string regToCheck);

// Set a blank register to a certain value if several registers are all ones
void setValIfAnd(std::string regToSet, int newVal, std::vector<std::string> regsToCheck);

// Set a blank register to a certain value if another register has a certain value
void setValIfEqual(std::string regToSet, int newVal, std::string regToCheck, int checkVal);

// Set a blank register to a certain TC value if another register has a certain value
void setValTCIfEqual(std::string regToSet, int newVal, std::string regToCheck, int checkVal);
	
// Copy from one register to a blank
void copy(std::string regToCopy, std::string regToSet);
    
// Copy from one register to a blank, if another register is all true
void copyIf(std::string regToCopy, std::string regToSet, std::string regIf);
    
// Copy from one register to a blank, if the left bit is one then extend the sign
void copyTC(std::string regToCopy, std::string regToSet);
    
// Copy from one register to a blank, dealing with TC, if another register is all true
void copyTCIf(std::string regToCopy, std::string regToSet, std::string regIf);
    
// Copy from one TC reg, taking the absolute value
void copyAbs(std::string regToCopy, std::string regToSet);

// Copy the sign from a reg
void copySign(std::string regToCopy, std::string regToSet);

// Copy the sign from a reg, if another reg is all true
void copySignIf(std::string regToCopy, std::string regToSet, std::string regIf);

// ------------------------------------------
//                ARITHMETIC
// ------------------------------------------

// Given a register, add a fixed value to it
void add(std::string reg, int val);
    
// Given a register, add a fixed value to it
void addTC(std::string reg, int val);
    
// Given a register, add a fixed value to it if another register is all ones
void addIf(std::string reg, int val, std::string regIf);
    
// Given two registers, add the latter to the former
void add(std::string reg1, std::string reg2);
    
// Given two registers, add the latter to the former (TC with diff)
void addTC(std::string reg1, std::string reg2);

// Given two registers, add the latter to the former, controlled
void addIf(std::string reg1, std::string reg2, std::string control);
    
// Given two registers, add the smaller latter to the former, assuming the rest is zero
void addSmaller(std::string reg1, std::string reg2);

// Add a value to a register if another register is all ones, wrapped
void addWrappedIf(std::string reg, int val, std::string regIf, int minVal, int maxVal);

// Take the negative of a register
void neg(std::string reg);

// Take the negative of a register, controlled
void negIf(std::string reg, std::string regIf);

// Subtract a value from a register if another register is all ones
void subtractIf(std::string reg, int val, std::string regIf);

// Subtract a value from a register if another register is all ones, wrapped
void subtractWrappedIf(std::string reg, int val, std::string regIf, int minVal, int maxVal);
    
// Multiply a register by another register, storing in a third (which must be zero)
void multiply(std::string reg1, std::string reg2, std::string reg3);

// Multiply a register by another register, adding to/subtracting from a third
void multiplyAdd(std::string reg1, std::string reg2, std::string reg3);
void multiplySubtract(std::string reg1, std::string reg2, std::string reg3);

// Multiply a register by an int, storing in a second (which must be zero)
void multiply(std::string reg1, int val, std::string reg2);
void multiplyTC(std::string reg1, int val, std::string reg2);

// Multiply a register by an int, adding to a second
void multiplyAdd(std::string reg1, int val, std::string reg2);

// Roughly how expensive the above is, i.e. how many additions are needed
int multiplyAddCost(int val);
    
// Shift a register left by a certain amount
void shiftLeft(std::string reg, int shift);
    
// Shift a register left by a certain amount, but not the leftmost bit
void shiftLeftTC(std::string reg, int shift);
    
// Shift a register right by a certain amount
void shiftRight(std::string reg, int shift);
    
// Shift a register right by a certain amount, but not the rightmost bit
void shiftRightTC(std::string reg, int shift);
    
// Given a register, subtract a fixed value from it
void subtract(std::string reg, int val);
   
// Given a register, subtract a fixed value from it
void subtractTC(std::string reg, int val);
    
// Given two registers, subtract the latter from the former
void subtract(std::string reg1, std::string reg2, bool checkDiff = true);
    
// Given a register, add a fixed value to it if several registers are all ones
void addIfAnd(std::string reg, int val, std::vector<std::string> regsToCheck);

// Given two registers, add the latter (signed, can be smaller) to the former if several registers 
// are all ones
void addIfAnd(std::string reg1, std::string reg2, std::vector<std::string> regsToCheck);
void subtractIfAnd(std::string reg1, std::string reg2, std::vector<std::string> regsToCheck);

// Given two registers, subtract the actual value of the latter (i.e. including base and scale)
void subtractStored(std::string reg1, std::string reg2);

// Multiply an unsigned register by an int, adding to a second which can be any size
void multiplyAddUnsigned(std::string reg1, int val, std::string reg2);

// Multiply the lowest bits of two registers (both signed) and an int, adding to a third. The third
// can be any size, with overflow being ignored
void multiplyAddLow(std::string reg1, int bits1, std::string reg2, int bits2, int val, std::string reg3);

// Given two registers, subtract the latter from the former (TC with diff)
void subtractTC(std::string reg1, std::string reg2);

// Given two registers, subtract the latter from the former, controlled
void subtractIf(std::string reg1, std::string reg2, std::string controlReg);
    
// Divide a register by another register, storing in a third
void divide(std::string divideThis, std::string byThis, std::string result, std::string remainder, int resultBits = 0);
    
// Flip a register if another register has a value less than another register
void flipIfLessOrEqualTC(std::string regToFlip, std::string regToCheck, std::string regToCheck2);
    
// Flip a register if another register has a value less than a value
void flipIfLessOrEqual(std::string regToFlip, std::string regToCheck, int checkVal);

// Flip a register if another register has a value greater than another register
void flipIfGreaterOrEqualTC(std::string regToFlip, std::string regToCheck, std::string regToCheck2);
    
// Flip a register if another register has a value less than a value
void flipIfGreaterOrEqual(std::string regToFlip, std::string regToCheck, int checkVal);

// Divide a register by another register, storing in a third, dealing with negatives
void divideTC(std::string divideThis, std::string byThis, std::string result, std::string remainder);
    
// ------------------------------------------
//                GARBAGE
// ------------------------------------------

// Clear values by swapping them to garbage
int clear(std::string regToDelete);
   
// Clear values by swapping them to garbage, if another register is all ones
int clearIf(std::string regToDelete, std::string regToCheck);

// Get some garbage qubits as a register, for things that can be put there directly
std::string garbageLock(int numRequired);

// How much garbage has been used. This can be set back to an earlier value so that things which never 
// both happen in the same frame can use the same qubits
int getGarbageUsed();
void setGarbageUsed(int numUsed);
    
// ------------------------------------------
//                 TRIG
// ------------------------------------------

// Flip various qubits depending on the value of a register, given a list for each possible value.
// If the list is shorter than the number of values then it's assumed that the rest never happen
void flipFromTable(std::string regToCheck, const std::vector<std::vector<int>>& toFlip);

// Get which qubits need to be flipped to set a register to a value
std::vector<int> qubitsForValue(std::string reg, int val);

// Take the cosine and/or sine of an angle, each shifted by some number of bits. Either register can 
// be empty, and doing this again sets them back to zero
void setCosAndSin(std::string angle, std::string cosReg, std::string sinReg, int extraBits);

// ------------------------------------------
//                 RANDOM
// ------------------------------------------

// Use the random register to return true or false
void flipWithChance(std::string reg, double prob);

// ------------------------------------------
//                 MISC
// ------------------------------------------

// Flip a register if another register has a value less than a value
void flipIfLessOrEqualTC(std::string regToFlip, std::string regToCheck, int checkVal);
   
// Flip a register if another register has a value greater than a value
void flipIfGreaterOrEqualTC(std::string regToFlip, std::string regToCheck, int checkVal);
    
// Add offsets to each register (so that the zero state is the starting state)
void addOffsets();
	
// Create a domregister of a register
std::string domreg(std::string regName, int newSize);
