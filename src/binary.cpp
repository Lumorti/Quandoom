#include "binary.h"
#include "gates.h"
#include "registers.h"
#include "debug.h"
#include <set>
#include <map>

// ------------------------------------------
//               CONVERTERS
// ------------------------------------------

// Convert to a binary array e.g. 32 = {1, 0, 0, 0, 0}
std::vector<int> toBinary(int val, int bits) {
    if (val < 0) {
        std::cout << "ERROR: Value " << val << " is negative, use a TC routine instead" << std::endl;
        exit(1);
    }
    if (val > pow(2, bits)) {
        std::cout << "ERROR: Value " << val << " too large for " << bits << " bits" << std::endl;
        exit(1);
    }
	std::vector<int> binaryVal;
	while (val > 0) {
		binaryVal.push_back(val % 2);
		val /= 2;
	}
	while (int(binaryVal.size()) < bits) {
		binaryVal.push_back(0);
	}
	std::reverse(binaryVal.begin(), binaryVal.end());
	return binaryVal;
}

// Convert to a denary value from a binary array, two's complement
int toDenaryTC(std::vector<int> val) {
	int denaryVal= 0;
    for (size_t i = 0; i < val.size(); i++) {
        if (i == 0) {
            denaryVal -= val[i] * pow(2, val.size()-i-1);
        } else {
            denaryVal += val[i] * pow(2, val.size()-i-1);
        }
    }
	return denaryVal;
}

// Convert to a binary array in two's complement e.g. -16 = {1, 1, 0, 0, 0}
std::vector<int> toBinaryTC(int val, int bits) {
    if (val > pow(2, bits-1) || val < -pow(2, bits-1)) {
        std::cout << "ERROR: Value " << val << " too large for " << bits << " bits" << std::endl;
        exit(1);
    }
	std::vector<int> binaryVal;
    bool isNeg = val < 0;
    if (isNeg) {
        val += pow(2, bits-1);
    }
	while (val > 0) {
		binaryVal.push_back(val % 2);
		val /= 2;
	}
    if (isNeg) {
        while (int(binaryVal.size()) < bits-1) {
            binaryVal.push_back(0);
        }
        binaryVal.push_back(1);
    } else {
        while (int(binaryVal.size()) < bits) {
            binaryVal.push_back(0);
        }
    }
	std::reverse(binaryVal.begin(), binaryVal.end());
	return binaryVal;
}

// Convert to a denary array e.g. 32 = {10, 10, 3, 2} (10 is used as padding)
std::vector<int> toDenary(int val, int bits) {
	std::vector<int> denaryVal;
	while (val > 0) {
		denaryVal.push_back(val % 10);
		val /= 10;
	}
	if (denaryVal.size() == 0) {
		denaryVal.push_back(0);
	}
	while (int(denaryVal.size()) < bits) {
		denaryVal.push_back(10);
	}
	std::reverse(denaryVal.begin(), denaryVal.end());
	return denaryVal;
}

// Convert to a denary array e.g. 32 = {3, 2} (no padding)
std::vector<int> toDenary(int val) {
	std::vector<int> denaryVal;
	while (val > 0) {
		denaryVal.push_back(val % 10);
		val /= 10;
	}
	if (denaryVal.size() == 0) {
		denaryVal.push_back(0);
	}
	std::reverse(denaryVal.begin(), denaryVal.end());
	return denaryVal;
}

// Convert to a denary value from a binary array
int toDenary(std::vector<int> val) {
	int denaryVal= 0;
    for (size_t i = 0; i < val.size(); i++) {
        denaryVal += val[i] * pow(2, val.size()-i-1);
    }
	return denaryVal;
}

// ------------------------------------------
//                   CORE
// ------------------------------------------

// Everything here takes lists of qubits starting from the least significant, whilst registers 
// are stored starting from the most significant
static std::vector<int> lowToHigh(const std::string& reg) {
    std::vector<int> qubits;
    for (int i = qubitList[reg].end-1; i >= qubitList[reg].start; i--) {
        qubits.push_back(i);
    }
    return qubits;
}

// The same, but if a register is known to just be repeating its sign then only get one of those,
// for use with anything that can extend the sign
static std::vector<int> lowToHighSigned(const std::string& reg) {
    std::vector<int> qubits = lowToHigh(reg);
    int signedBits = qubitList[reg].signedBits;
    if (signedBits > 0 && signedBits < int(qubits.size())) {
        qubits.resize(signedBits);
    }
    return qubits;
}

// Combine two lists of qubits
static std::vector<int> join(std::vector<int> a, const std::vector<int>& b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
}

// Get the first few qubits of a list
static std::vector<int> firstFew(const std::vector<int>& a, int num) {
    return std::vector<int>(a.begin(), a.begin() + num);
}

// Get everything after the first few qubits of a list
static std::vector<int> afterFirst(const std::vector<int>& a, int num) {
    return std::vector<int>(a.begin() + num, a.end());
}

// Add one to a register if all of the controls are true
static void incrementCore(const std::vector<int>& b, const std::vector<int>& controls) {
    for (int i = int(b.size())-1; i >= 0; i--) {
        cx(join(controls, firstFew(b, i)), b[i]);
    }
}

// Subtract one from a register if all of the controls are true
static void decrementCore(const std::vector<int>& b, const std::vector<int>& controls) {
    for (int i = 0; i < int(b.size()); i++) {
        cx(join(controls, firstFew(b, i)), b[i]);
    }
}

// The first half of an adder. Afterwards each a[i] (other than a[0]) contains the carry into 
// that bit xor its original value, whilst each b[i] contains a[i] xor b[i]
// Based on Takahashi, Tani and Kunihiro, https://arxiv.org/abs/0910.2530
// but combining gates that have the same control
static void carryForwards(const std::vector<int>& a, const std::vector<int>& b) {
    int n = a.size();
    for (int i = n-1; i >= 1; i--) {
        if (i < n-1) {
            cx(a[i], std::vector<int>{b[i], a[i+1]});
        } else {
            cx(a[i], b[i]);
        }
    }
    for (int i = 0; i < n-1; i++) {
        cx(std::vector<int>{a[i], b[i]}, a[i+1]);
    }
}

// Flip some qubits if there's a carry out of the last bit, which happens in two parts. The first
// needs a to be unchanged, whilst the second needs the state left by carryForwards
static void flipIfCarryStart(const std::vector<int>& a, const std::vector<int>& controls, const std::vector<int>& toFlip) {
    if (a.size() > 1) {
        cx(join(controls, {a.back()}), toFlip);
    }
}
static void flipIfCarryEnd(const std::vector<int>& a, const std::vector<int>& b, const std::vector<int>& controls, const std::vector<int>& toFlip) {
    cx(join(controls, {a.back(), b[a.size()-1]}), toFlip);
}

// The second half of an adder, putting a back to how it was. If all of the controls are true then
// b becomes a + b, otherwise it goes back to how it was
static void carryBackwards(const std::vector<int>& a, const std::vector<int>& b, const std::vector<int>& controls) {
    int n = a.size();
    for (int i = n-1; i >= 1; i--) {
        cx(join(controls, {a[i]}), b[i]);
        cx(std::vector<int>{a[i-1], b[i-1]}, a[i]);
    }
    cx(join(controls, {a[0]}), b[0]);
    for (int i = 1; i < n; i++) {
        if (i < n-1) {
            cx(a[i], std::vector<int>{b[i], a[i+1]});
        } else {
            cx(a[i], b[i]);
        }
    }
}

// Undo carryForwards without having added anything
static void carryUndo(const std::vector<int>& a, const std::vector<int>& b) {
    int n = a.size();
    for (int i = n-2; i >= 0; i--) {
        cx(std::vector<int>{a[i], b[i]}, a[i+1]);
    }
    for (int i = 1; i < n; i++) {
        if (i < n-1) {
            cx(a[i], std::vector<int>{b[i], a[i+1]});
        } else {
            cx(a[i], b[i]);
        }
    }
}

// Add a to b if all of the controls are true. If a has fewer bits then the rest are assumed to be 
// zero, or the same as the top bit of a if signExtend is given
static void addCore(const std::vector<int>& a, const std::vector<int>& b, const std::vector<int>& controls, bool signExtend = false) {
    int m = a.size();
    int n = b.size();
    if (m > n) {
        std::cout << "ERROR: Adding a register of size " << m << " to one of size " << n << std::endl;
        exit(1);
    }
    std::vector<int> high = afterFirst(b, m);

    // For very small registers it's cheaper to do repeated incrementing
    int costRepeated = 0;
    for (int i = 0; i < m; i++) {
        costRepeated += n - i;
    }
    int costRipple = 5*m - 4 + (n > m ? 4 + (n - m) : 0);
    if (costRepeated <= costRipple) {
        for (int i = 0; i < m; i++) {
            incrementCore(afterFirst(b, i), join(controls, {a[i]}));
        }

    // If they're the same size it's just a normal adder
    } else if (n == m) {
        carryForwards(a, b);
        carryBackwards(a, b, controls);
        return;

    // Otherwise the carry out increments the remaining bits
    } else {
        std::string carryReg = ancillaLock(1, "addCarry");
        int carry = qubitList[carryReg].start;
        flipIfCarryStart(a, {}, {carry});
        carryForwards(a, b);
        flipIfCarryEnd(a, b, {}, {carry});
        incrementCore(high, join(controls, {carry}));
        flipIfCarryEnd(a, b, {}, {carry});
        carryBackwards(a, b, controls);
        flipIfCarryStart(a, {}, {carry});
        ancillaFree(carryReg);
    }

    // If a is negative then all the bits above are one, which is the same as taking one away 
    if (signExtend && n > m) {
        decrementCore(high, join(controls, {a[m-1]}));
    }

}

// Subtract a from b if all of the controls are true, by doing the addition backwards
static void subtractCore(const std::vector<int>& a, const std::vector<int>& b, const std::vector<int>& controls, bool signExtend = false) {
    size_t start = output.size();
    addCore(a, b, controls, signExtend);
    Circuit addition = output.splitFrom(start);
    output.appendReversed(addition);
}

// Write a number as a sum of positive and negative powers of two, avoiding any runs of ones.
// Overflow beyond a certain number of bits is ignored
static std::vector<int> toSignedDigits(long val, int bits) {
    std::vector<int> digits(bits, 0);
    unsigned long remaining = (unsigned long)(val) & ((1UL << bits) - 1);
    for (int i = 0; i < bits; i++) {
        if (remaining & 1) {
            digits[i] = (i < bits-1 && (remaining & 3) == 3) ? -1 : 1;
            remaining -= digits[i];
        }
        remaining >>= 1;
    }
    return digits;
}

// Add a fixed value to a register if all of the controls are true
static void addCore(const std::vector<int>& b, long val, const std::vector<int>& controls) {
    int n = b.size();
    unsigned long mask = (1UL << n) - 1;
    unsigned long unsignedVal = (unsigned long)(val) & mask;
    if (unsignedVal == 0) {
        return;
    }

    // Either just use the binary, or write a run of ones like 0111 as 1000 - 1
    std::vector<int> digitsBinary(n, 0);
    for (int i = 0; i < n; i++) {
        digitsBinary[i] = (unsignedVal >> i) & 1;
    }
    std::vector<int> digitsSigned = toSignedDigits(val, n);
    auto getCost = [&](const std::vector<int>& digits) {
        int cost = 0;
        for (int i = 0; i < n; i++) {
            cost += (digits[i] != 0) ? n - i : 0;
        }
        return cost;
    };
    std::vector<int> digits = getCost(digitsBinary) <= getCost(digitsSigned) ? digitsBinary : digitsSigned;

    // If there are lots of digits then it's cheaper to load it into a register and add that
    int lowest = 0;
    while (lowest < n && digitsBinary[lowest] == 0) {
        lowest++;
    }
    if (getCost(digits) > 5*(n - lowest) - 4 + 2) {
        std::string valReg = ancillaLock(n - lowest, "addValue");
        std::vector<int> valQubits = lowToHigh(valReg);
        std::vector<int> toFlip;
        for (int i = lowest; i < n; i++) {
            if (digitsBinary[i]) {
                toFlip.push_back(valQubits[i-lowest]);
            }
        }
        cx(controls, toFlip);
        addCore(valQubits, afterFirst(b, lowest), {});
        cx(controls, toFlip);
        ancillaFree(valReg);
        return;
    }

    // Otherwise just add/subtract each power
    for (int i = 0; i < n; i++) {
        if (digits[i] == 1) {
            incrementCore(afterFirst(b, i), controls);
        } else if (digits[i] == -1) {
            decrementCore(afterFirst(b, i), controls);
        }
    }

}

// Flip a register if (a < b), where a and b have the same size and are unsigned
static void flipIfLessCore(const std::string& regToFlip, const std::vector<int>& a, const std::vector<int>& b) {
    if (a.size() == 0) {
        return;
    }

    // There's only a carry when adding (-a-1) and b if b is bigger
    x(a);
    flipIfCarryStart(b, {}, lowToHigh(regToFlip));
    carryForwards(b, a);
    flipIfCarryEnd(b, a, {}, lowToHigh(regToFlip));
    carryUndo(b, a);
    x(a);

}

// Flip a register if a register is less than a fixed value
static void flipIfLessCore(const std::vector<int>& toFlip, const std::string& regToCheck, long val, bool isTC) {
    std::vector<int> a = lowToHigh(regToCheck);
    int n = a.size();

    // For signed values, flipping the sign bit is the same as adding half of the range
    if (isTC) {
        val += (1L << (n-1));
    }
    if (val <= 0) {
        return;
    } else if (val >= (1L << n)) {
        x(toFlip);
        return;
    }

    // Flip things such that each qubit is on if it matches the value
    std::vector<int> toInvert;
    for (int i = 0; i < n; i++) {
        bool bit = (val >> i) & 1;
        if (bit == (isTC && i == n-1)) {
            toInvert.push_back(a[i]);
        }
    }
    x(toInvert);

    // It's less if the first difference is somewhere that the value has a one. For a run of ones
    // this is whether everything before the run matches but everything including the run doesn't
    for (int i = n-1; i >= 0; i--) {
        bool bit = (val >> i) & 1;
        bool bitAbove = (i < n-1) && ((val >> (i+1)) & 1);
        bool bitBelow = (i > 0) && ((val >> (i-1)) & 1);
        if (bit && !bitAbove) {
            cx(afterFirst(a, i+1), toFlip);
        }
        if (bit && !bitBelow) {
            cx(afterFirst(a, i), toFlip);
        }
    }
    x(toInvert);

}

static void flipIfLessCore(const std::string& regToFlip, const std::string& regToCheck, long val, bool isTC) {
    flipIfLessCore(lowToHigh(regToFlip), regToCheck, val, isTC);
}

// Divide one register by another, with the remainder register starting as the thing to divide.
// If topIsZero then neither input ever uses their top bit. If the result is known to always fit in
// a certain number of bits then the rest can be skipped
static void divideCore(const std::vector<int>& remainder, const std::vector<int>& byThis, const std::vector<int>& result, bool topIsZero, int resultBits) {
    int n = remainder.size();
    int firstStep = n - resultBits;

    // Long division: at each step see if we can take byThis from the top part of the remainder.
    // Using (r - d) = -((-r-1) + d)-1, the carry from this addition is on if d is bigger than r,
    // so we can work out the carry, flip the result bit, then do the rest of the addition based on
    // that. The bits of d that would be above the top of r also need to be zero.
    x(remainder);
    x(afterFirst(byThis, topIsZero ? std::max(firstStep-1, 0) : firstStep));
    for (int i = firstStep; i < n; i++) {
        int width = topIsZero ? i : i+1;
        if (width > 0) {
            x(byThis[width-1]);
        }
        std::vector<int> r(remainder.begin() + n-1-i, remainder.begin() + n-1-i + width);
        std::vector<int> d = firstFew(byThis, width);
        std::vector<int> above = afterFirst(byThis, width);
        int resultBit = result[n-1-i];
        cx(above, resultBit);
        if (width > 0) {
            flipIfCarryStart(d, above, {resultBit});
            carryForwards(d, r);
            flipIfCarryEnd(d, r, above, {resultBit});
            carryBackwards(d, r, {resultBit});
        }
    }
    if (topIsZero) {
        x(byThis[n-1]);
    }
    x(remainder);

}

// ------------------------------------------
//           SETTERS / FLIPPERS
// ------------------------------------------

// Set a blank register to a certain value
void setVal(std::string destQubit, int val) {
	std::vector<int> binaryVal = toBinary(val, qubitList[destQubit].amount);
    std::vector<int> qubits = {};
	for (size_t i = 0; i < binaryVal.size(); i++) {
		if (binaryVal[i] == 1) {
            qubits.push_back(qubitList[destQubit].start + i);
		}
	}
    x(qubits);
}

// Set a blank register to a certain value, two's complement
void setValTC(std::string destQubit, int val) {
	std::vector<int> binaryVal = toBinaryTC(val, qubitList[destQubit].amount);
    std::vector<int> qubits = {};
	for (size_t i = 0; i < binaryVal.size(); i++) {
		if (binaryVal[i] == 1) {
            qubits.push_back(qubitList[destQubit].start + i);
		}
	}
    x(qubits);
}

// Flip an entire register if a register is all ones
void flipIf(std::string regToFlip, std::string regToCheck) {
	cx(regToCheck, regToFlip);
}

// Flip an entire register if several registers are all ones
void flipIfAnd(std::string regToFlip, std::vector<std::string> regsToCheck) {
	cx(regsToCheck, regToFlip);
}

// Flip an entire register if several registers are non-zero
void flipIfOr(std::string regToFlip, std::vector<std::string> regsToCheck) {
	x(regsToCheck);
    cx(regsToCheck, regToFlip);
    x(regsToCheck);
    x(regToFlip);
}

// Flip an entire register if a register has a certain value
void flipIfEqual(std::string regToFlip, std::string regToCheck, int checkVal) {
	std::vector<int> binaryVal = toBinary(checkVal, qubitList[regToCheck].amount);
    std::vector<int> qubits = {};
	for (size_t i = 0; i < binaryVal.size(); i++) {
		if (binaryVal[i] == 0) {
            qubits.push_back(qubitList[regToCheck].start + i);
		}
	}
    x(qubits);
	cx(regToCheck, regToFlip);
    x(qubits);
}

// Flip an entire register if a register has a certain value, if another reg is all true
void flipIfEqualIf(std::string regToFlip, std::string regToCheck, int checkVal, std::string regIf) {
	std::vector<int> binaryVal = toBinary(checkVal, qubitList[regToCheck].amount);
    std::vector<int> qubits = {};
	for (size_t i = 0; i < binaryVal.size(); i++) {
		if (binaryVal[i] == 0) {
            qubits.push_back(qubitList[regToCheck].start + i);
		}
	}
    std::vector<int> controls = {};
    for (int i = qubitList[regIf].start; i < qubitList[regIf].end; i++) {
        controls.push_back(i);
    }
    for (int i = qubitList[regToCheck].start; i < qubitList[regToCheck].end; i++) {
        controls.push_back(i);
    }
    x(qubits);
	cx(controls, regToFlip);
    x(qubits);
}

// Flip an entire register if two registers have the same value
void flipIfEqual(std::string regToFlip, std::string regToCheck, std::string regToCheck2) {
    std::vector<int> bigger = lowToHigh(regToCheck);
    std::vector<int> smaller = lowToHigh(regToCheck2);
    if (smaller.size() > bigger.size()) {
        std::swap(bigger, smaller);
    }

    // Take the difference in place, then we just need to check that it's all zero
    for (size_t i = 0; i < smaller.size(); i++) {
        cx(smaller[i], bigger[i]);
    }
    x(bigger);
    cx(bigger, regToFlip);
    x(bigger);
    for (size_t i = 0; i < smaller.size(); i++) {
        cx(smaller[i], bigger[i]);
    }
}

// Flip an entire register if a register has a value less than another register
void flipIfLessOrEqual(std::string regToFlip, std::string regToCheck, std::string regToCheck2) {
    std::vector<int> a = lowToHigh(regToCheck);
    std::vector<int> b = lowToHigh(regToCheck2);
    int extra = std::abs(int(a.size()) - int(b.size()));
    std::string padding = "";
    if (extra > 0) {
        padding = ancillaLock(extra, "comparePadding");
        std::vector<int> paddingQubits = lowToHigh(padding);
        std::vector<int>& smaller = (a.size() < b.size()) ? a : b;
        smaller.insert(smaller.end(), paddingQubits.begin(), paddingQubits.end());
    }
    x(regToFlip);
    flipIfLessCore(regToFlip, b, a);
    if (extra > 0) {
        ancillaFree(padding);
    }
}

// Flip a register if another register has a value less than a value
void flipIfLessOrEqualTC(std::string regToFlip, std::string regToCheck, int checkVal) {
    flipIfLessCore(regToFlip, regToCheck, long(checkVal)+1, true);
}

// Flip a register if another register has a value greater than a value
void flipIfGreaterOrEqualTC(std::string regToFlip, std::string regToCheck, int checkVal) {
    flipIfLessCore(regToFlip, regToCheck, checkVal, true);
    x(regToFlip);
}

// Flip a register if another register has a value less than a value
void flipIfLessOrEqual(std::string regToFlip, std::string regToCheck, int checkVal) {
    flipIfLessCore(regToFlip, regToCheck, long(checkVal)+1, false);
}

// Flip a register if another register has a value greater than a value
void flipIfGreaterOrEqual(std::string regToFlip, std::string regToCheck, int checkVal) {
    flipIfLessCore(regToFlip, regToCheck, checkVal, false);
    x(regToFlip);
}

// Convert to how a value is stored in a register, given its base and scale. If it's between two 
// values then this rounds up, so (register < val) is the same as (stored < toStored(val))
int toStored(const std::string& reg, int val) {
    return std::ceil(double(val - qubitList[reg].base) / qubitList[reg].scale);
}

// Flip a register if another register (unsigned) is within some range (inclusive)
void flipIfInRange(std::string regToFlip, std::string regToCheck, int minVal, int maxVal) {
    flipIfLessCore(regToFlip, regToCheck, toStored(regToCheck, minVal), false);
    flipIfLessCore(regToFlip, regToCheck, toStored(regToCheck, maxVal+1), false);
}

// Set a blank register to i if another register (unsigned) is in the ith range (inclusive), assuming 
// the ranges don't overlap, otherwise leaving it as zero
void setValFromRanges(std::string regToSet, std::string regToCheck, const std::vector<std::pair<int, int>>& ranges) {

    // Being in a range is the same as being less than the end xor being less than the start, so 
    // when the end of one range is the start of the next we only need to do one comparison
    std::map<int, int> toFlip;
    for (size_t i = 0; i < ranges.size(); i++) {
        toFlip[ranges[i].first] ^= i;
        toFlip[ranges[i].second+1] ^= i;
    }
    for (auto const& [limit, val] : toFlip) {
        if (val != 0) {
            flipIfLessCore(qubitsForValue(regToSet, val), regToCheck, toStored(regToCheck, limit), false);
        }
    }
}

// Flip a register if a value is negative
void flipIfNegTC(std::string toFlip, std::string toCheck) {
    std::string isNeg = subreg(toCheck, 0, 1);
    flipIf(toFlip, isNeg);
}

// Set a blank register to a certain value if another register is all ones
void setValIf(std::string regToSet, int newVal, std::string regToCheck) {
	std::vector<int> binaryValToSet = toBinary(newVal, qubitList[regToSet].amount);
    std::vector<int> qubits = {};
	for (size_t i = 0; i < binaryValToSet.size(); i++) {
		if (binaryValToSet[i] == 1) {
            qubits.push_back(qubitList[regToSet].start + i);
		}
	}
    cx(regToCheck, qubits);
}

// Set a blank register to a certain value if several registers are all ones
void setValIfAnd(std::string regToSet, int newVal, std::vector<std::string> regsToCheck) {
	std::vector<int> binaryValToSet = toBinary(newVal, qubitList[regToSet].amount);
    std::vector<int> qubits = {};
	for (size_t i = 0; i < binaryValToSet.size(); i++) {
		if (binaryValToSet[i] == 1) {
            qubits.push_back(qubitList[regToSet].start + i);
		}
	}
    std::vector<int> controls = {};
    for (size_t i = 0; i < regsToCheck.size(); i++) {
        for (int j = qubitList[regsToCheck[i]].start; j < qubitList[regsToCheck[i]].end; j++) {
            controls.push_back(j);
        }
    }
    cx(controls, qubits);
}

// Set a blank register to a certain value if another register has a certain value
void setValIfEqual(std::string regToSet, int newVal, std::string regToCheck, int checkVal) {
	std::vector<int> binaryVal = toBinary(checkVal, qubitList[regToCheck].amount);
	std::vector<int> binaryValToSet = toBinary(newVal, qubitList[regToSet].amount);
    std::vector<int> qubitsToCheck = {};
    std::vector<int> qubitsToSet = {};
	for (size_t i = 0; i < binaryVal.size(); i++) {
		if (binaryVal[i] == 0) {
            qubitsToCheck.push_back(qubitList[regToCheck].start + i);
		}
	}
	for (size_t i = 0; i < binaryValToSet.size(); i++) {
		if (binaryValToSet[i] == 1) {
            qubitsToSet.push_back(qubitList[regToSet].start + i);
		}
	}
    x(qubitsToCheck);
    cx(regToCheck, qubitsToSet);
    x(qubitsToCheck);
}

// Set a blank register to a certain TC value if another register has a certain value
void setValTCIfEqual(std::string regToSet, int newVal, std::string regToCheck, int checkVal) {
	std::vector<int> binaryVal = toBinary(checkVal, qubitList[regToCheck].amount);
	std::vector<int> binaryValToSet = toBinaryTC(newVal, qubitList[regToSet].amount);
    std::vector<int> qubitsToCheck = {};
    std::vector<int> qubitsToSet = {};
	for (size_t i = 0; i < binaryVal.size(); i++) {
		if (binaryVal[i] == 0) {
            qubitsToCheck.push_back(qubitList[regToCheck].start + i);
		}
	}
	for (size_t i = 0; i < binaryValToSet.size(); i++) {
		if (binaryValToSet[i] == 1) {
            qubitsToSet.push_back(qubitList[regToSet].start + i);
		}
	}
    x(qubitsToCheck);
    cx(regToCheck, qubitsToSet);
    x(qubitsToCheck);
}

// Set a blank register to a certain TC value if another register is true
void setValTCIf(std::string regToSet, int newVal, std::string regToCheck) {
	std::vector<int> binaryValToSet = toBinaryTC(newVal, qubitList[regToSet].amount);
    std::vector<int> qubitsToCheck = {};
    std::vector<int> qubitsToSet = {};
    for (int j = qubitList[regToCheck].start; j < qubitList[regToCheck].end; j++) {
        qubitsToCheck.push_back(j);
    }
	for (size_t i = 0; i < binaryValToSet.size(); i++) {
		if (binaryValToSet[i] == 1) {
            qubitsToSet.push_back(qubitList[regToSet].start + i);
		}
	}
    cx(qubitsToCheck, qubitsToSet);
}

// Set a blank register to a certain TC value if some other registers are true
void setValTCIfAnd(std::string regToSet, int newVal, std::vector<std::string> regsToCheck) {
	std::vector<int> binaryValToSet = toBinaryTC(newVal, qubitList[regToSet].amount);
    std::vector<int> qubitsToCheck = {};
    std::vector<int> qubitsToSet = {};
	for (size_t i = 0; i < regsToCheck.size(); i++) {
        for (int j = qubitList[regsToCheck[i]].start; j < qubitList[regsToCheck[i]].end; j++) {
            qubitsToCheck.push_back(j);
        }
	}
	for (size_t i = 0; i < binaryValToSet.size(); i++) {
		if (binaryValToSet[i] == 1) {
            qubitsToSet.push_back(qubitList[regToSet].start + i);
		}
	}
    cx(qubitsToCheck, qubitsToSet);
}

// Copy from one register to a blank
void copy(std::string regToCopy, std::string regToSet) {
    int minAmount = std::min(qubitList[regToCopy].amount, qubitList[regToSet].amount);
    for (int i = 0; i < minAmount; i++) {
        cx(qubitList[regToCopy].end - i - 1, qubitList[regToSet].end - i - 1);
    }
}

// Copy from one register to a blank, if another register is all true
void copyIf(std::string regToCopy, std::string regToSet, std::string regIf) {
    std::vector<int> controls = {};
    for (int i = qubitList[regIf].start; i < qubitList[regIf].end; i++) {
        controls.push_back(i);
    }
    int minAmount = std::min(qubitList[regToCopy].amount, qubitList[regToSet].amount);
    for (int i = 0; i < minAmount; i++) {
        std::vector<int> qubits = controls;
        qubits.push_back(qubitList[regToCopy].end - i - 1);
        cx(qubits, qubitList[regToSet].end - i - 1);
    }
}

// Copy from one register to a blank, if the left bit is one then extend the sign
void copyTC(std::string regToCopy, std::string regToSet) {
    int minAmount = std::min(qubitList[regToCopy].amount, qubitList[regToSet].amount);
    for (int i = 0; i < minAmount-1; i++) {
        cx(qubitList[regToCopy].end - i - 1, qubitList[regToSet].end - i - 1);
    }
    for (int i = minAmount-1; i < qubitList[regToSet].amount; i++) {
        cx(qubitList[regToCopy].start, qubitList[regToSet].end - i - 1);
    }
}

// Copy from one register to a blank, dealing with TC, if another register is all true
void copyTCIf(std::string regToCopy, std::string regToSet, std::string regIf) {
    std::vector<int> controls = {};
    for (int i = qubitList[regIf].start; i < qubitList[regIf].end; i++) {
        controls.push_back(i);
    }
    int minAmount = std::min(qubitList[regToCopy].amount, qubitList[regToSet].amount);
    for (int i = 0; i < minAmount-1; i++) {
        std::vector<int> qubits = controls;
        qubits.push_back(qubitList[regToCopy].end - i - 1);
        cx(qubits, qubitList[regToSet].end - i - 1);
    }
    for (int i = minAmount-1; i < qubitList[regToSet].amount; i++) {
        std::vector<int> qubits = controls;
        qubits.push_back(qubitList[regToCopy].start);
        cx(qubits, qubitList[regToSet].end - i - 1);
    }
}

// Copy from one TC reg, taking the absolute value
void copyAbs(std::string regToCopy, std::string regToSet) {
    std::string isNeg = subreg(regToCopy, 0, 1);
    copy(regToCopy, regToSet);
    negIf(regToSet, isNeg);
}

// Copy the sign from a reg
void copySign(std::string regToCopy, std::string regToSet) {
    std::string signBit = subreg(regToCopy, 0, 1);
    setValTCIf(regToSet, -1, signBit);
    x(signBit);
    setValTCIf(regToSet, 1, signBit);
    x(signBit);
}

// Copy the sign from a reg, if another reg is all true
void copySignIf(std::string regToCopy, std::string regToSet, std::string regIf) {
    std::string signBit = subreg(regToCopy, 0, 1);
    setValTCIfAnd(regToSet, -1, {signBit, regIf});
    x(signBit);
    setValTCIfAnd(regToSet, 1, {signBit, regIf});
    x(signBit);
}

// ------------------------------------------
//                ARITHMETIC
// ------------------------------------------

// Given a register, add a fixed value to it
void add(std::string reg, int val) {
    addCore(lowToHigh(reg), val, {});
}

// Given a register, add a fixed value to it
void addTC(std::string reg, int val) {
    addCore(lowToHigh(reg), val, {});
}

// Given a register, add a fixed value to it if another register is all ones
void addIf(std::string reg, int val, std::string regIf) {
    addCore(lowToHigh(reg), val, lowToHigh(regIf));
}

// Make sure that two registers have the same size
static void checkSameSize(const std::string& reg1, const std::string& reg2) {
    if (qubitList[reg1].amount != qubitList[reg2].amount) {
        std::cout << "ERROR: Registers have different sizes " << qubitList[reg1].amount << " / " << qubitList[reg2].amount << std::endl;
        exit(1);
    }
}

// Given two registers, add the latter to the former
void add(std::string reg1, std::string reg2) {
    checkSameSize(reg1, reg2);
    addCore(lowToHighSigned(reg2), lowToHigh(reg1), {}, true);
}

// Given two registers, add the latter to the former (TC with diff)
void addTC(std::string reg1, std::string reg2) {
    addCore(lowToHigh(reg2), lowToHigh(reg1), {}, true);
}

// Given two registers, add the latter to the former, controlled
void addIf(std::string reg1, std::string reg2, std::string control) {
    checkSameSize(reg1, reg2);
    addCore(lowToHighSigned(reg2), lowToHigh(reg1), lowToHigh(control), true);
}

// Combine the qubits of several registers
static std::vector<int> allQubits(const std::vector<std::string>& regs) {
    std::vector<int> qubits;
    for (auto& reg : regs) {
        qubits = join(qubits, lowToHigh(reg));
    }
    return qubits;
}

// Given a register, add a fixed value to it if several registers are all ones
void addIfAnd(std::string reg, int val, std::vector<std::string> regsToCheck) {
    addCore(lowToHigh(reg), val, allQubits(regsToCheck));
}

// Given two registers, add the latter (signed, can be smaller) to the former if several registers 
// are all ones
void addIfAnd(std::string reg1, std::string reg2, std::vector<std::string> regsToCheck) {
    addCore(lowToHighSigned(reg2), lowToHigh(reg1), allQubits(regsToCheck), true);
}
void subtractIfAnd(std::string reg1, std::string reg2, std::vector<std::string> regsToCheck) {
    subtractCore(lowToHighSigned(reg2), lowToHigh(reg1), allQubits(regsToCheck), true);
}

// Given two registers, subtract the actual value of the latter (i.e. including base and scale)
void subtractStored(std::string reg1, std::string reg2) {
    int shift = std::round(std::log2(qubitList[reg2].scale));
    if ((1 << shift) != qubitList[reg2].scale) {
        std::cout << "ERROR: Scale of " << reg2 << " is not a power of two" << std::endl;
        exit(1);
    }
    std::vector<int> b = afterFirst(lowToHigh(reg1), shift);
    std::vector<int> a = lowToHigh(reg2);
    subtractCore(firstFew(a, std::min(a.size(), b.size())), b, {});
    subtract(reg1, qubitList[reg2].base);
}

// Multiply an unsigned register by an int, adding to a second which can be any size
void multiplyAddUnsigned(std::string reg1, int val, std::string reg2) {
    std::vector<int> a = lowToHigh(reg1);
    std::vector<int> result = lowToHigh(reg2);
    int n = result.size();
    std::vector<int> digits = toSignedDigits(val, n);
    for (int i = 0; i < n; i++) {
        std::vector<int> aPart = firstFew(a, std::min(int(a.size()), n-i));
        if (digits[i] == 1) {
            addCore(aPart, afterFirst(result, i), {});
        } else if (digits[i] == -1) {
            subtractCore(aPart, afterFirst(result, i), {});
        }
    }
}

// Multiply the lowest bits of two registers (both signed) and an int, adding to a third. The third
// can be any size, with overflow being ignored
void multiplyAddLow(std::string reg1, int bits1, std::string reg2, int bits2, int val, std::string reg3) {
    std::vector<int> a = firstFew(lowToHigh(reg1), bits1);
    std::vector<int> b = firstFew(lowToHigh(reg2), bits2);
    std::vector<int> result = lowToHigh(reg3);
    int n = result.size();
    std::vector<int> digits = toSignedDigits(val, n);
    for (int i = 0; i < bits2; i++) {
        for (int j = 0; i+j < n; j++) {

            // The top bit of a signed number counts as negative
            int sign = (i == bits2-1) ? -digits[j] : digits[j];
            std::vector<int> aPart = firstFew(a, std::min(bits1, n-i-j));
            if (sign == 1) {
                addCore(aPart, afterFirst(result, i+j), {b[i]}, true);
            } else if (sign == -1) {
                subtractCore(aPart, afterFirst(result, i+j), {b[i]}, true);
            }

        }
    }
}

// Given two registers, add the smaller latter to the former, assuming the rest is zero
void addSmaller(std::string reg1, std::string reg2) {
    addCore(lowToHigh(reg2), lowToHigh(reg1), {});
}

// Add a value to a register if another register is all ones, wrapped
void addWrappedIf(std::string reg, int val, std::string regIf, int minVal, int maxVal) {

    // Add if
    std::vector<int> controls = {};
    for (int i = qubitList[regIf].start; i < qubitList[regIf].end; i++) {
        controls.push_back(i);
    }
    addCore(lowToHigh(reg), val, controls);

    // If we've reached the max, go to the min
    std::string binIf = ancillaLock(2, "binIf");
    std::string regIfAllTrue = subreg(binIf, 0, 1);
    std::string regIsAtMax = subreg(binIf, 1, 2);
    cx(controls, regIfAllTrue);
    flipIfEqualIf(regIsAtMax, reg, maxVal, regIfAllTrue);
    setValIf(reg, maxVal, binIf);
    setValIf(reg, minVal+1, binIf);
    flipIfEqualIf(regIsAtMax, reg, minVal+1, regIfAllTrue);
    cx(controls, regIfAllTrue);
    ancillaFree(binIf);

}

// Take the negative of a register
void neg(std::string reg) {
    x(reg);
    add(reg, 1);
}

// Take the negative of a register, controlled
void negIf(std::string reg, std::string regIf) {
    cx(regIf, reg);
    addIf(reg, 1, regIf);
}

// Subtract a value from a register if another register is all ones
void subtractIf(std::string reg, int val, std::string regIf) {
    addCore(lowToHigh(reg), -val, lowToHigh(regIf));
}

// Subtract a value from a register if another register is all ones, wrapped
void subtractWrappedIf(std::string reg, int val, std::string regIf, int minVal, int maxVal) {

    // Subtract if
    std::vector<int> controls = {};
    for (int i = qubitList[regIf].start; i < qubitList[regIf].end; i++) {
        controls.push_back(i);
    }
    addCore(lowToHigh(reg), -val, controls);

    // If we've reached the min, go to the max
    std::string binIf = ancillaLock(2, "binIf");
    std::string regIfAllTrue = subreg(binIf, 0, 1);
    std::string regIsAtMin = subreg(binIf, 1, 2);
    cx(controls, regIfAllTrue);
    flipIfEqualIf(regIsAtMin, reg, minVal, regIfAllTrue);
    setValIf(reg, minVal, binIf);
    setValIf(reg, maxVal-1, binIf);
    flipIfEqualIf(regIsAtMin, reg, maxVal-1, regIfAllTrue);
    cx(controls, regIfAllTrue);
    ancillaFree(binIf);

}

// Multiply a register by another register, adding the result to a third (or subtracting)
static void multiplyCore(const std::string& reg1, const std::string& reg2, const std::string& reg3, bool resultIsZero, bool isNeg) {
    checkSameSize(reg1, reg2);
    checkSameSize(reg1, reg3);
    std::vector<int> a = lowToHigh(reg1);
    std::vector<int> b = lowToHighSigned(reg2);
    std::vector<int> result = lowToHigh(reg3);
    int n = a.size();
    for (int i = 0; i < int(b.size()); i++) {
        std::vector<int> aPart = firstFew(a, n-i);
        std::vector<int> resultPart = afterFirst(result, i);

        // If all the higher bits are just copies of the sign, they count as one negative power of two
        bool shouldSubtract = isNeg != (i == int(b.size())-1 && int(b.size()) < n);
        if (resultIsZero && i == 0 && !shouldSubtract) {
            for (int j = 0; j < n; j++) {
                cx(std::vector<int>{b[0], a[j]}, result[j]);
            }
        } else if (shouldSubtract) {
            subtractCore(aPart, resultPart, {b[i]});
        } else {
            addCore(aPart, resultPart, {b[i]});
        }
    }
}

// Multiply a register by another register, storing in a third (which must be zero)
void multiply(std::string reg1, std::string reg2, std::string reg3) {
    multiplyCore(reg1, reg2, reg3, true, false);
}

// Multiply a register by another register, adding to a third
void multiplyAdd(std::string reg1, std::string reg2, std::string reg3) {
    multiplyCore(reg1, reg2, reg3, false, false);
}

// Multiply a register by another register, subtracting from a third
void multiplySubtract(std::string reg1, std::string reg2, std::string reg3) {
    multiplyCore(reg1, reg2, reg3, false, true);
}

// Multiply a register by an int, adding to a second
void multiplyAdd(std::string reg1, int val, std::string reg2) {
    std::vector<int> a = lowToHighSigned(reg1);
    std::vector<int> result = lowToHigh(reg2);
    int n = result.size();
    std::vector<int> digits = toSignedDigits(val, n);
    for (int i = 0; i < n; i++) {
        std::vector<int> aPart = firstFew(a, std::min(int(a.size()), n-i));
        if (digits[i] == 1) {
            addCore(aPart, afterFirst(result, i), {}, true);
        } else if (digits[i] == -1) {
            subtractCore(aPart, afterFirst(result, i), {}, true);
        }
    }
}

// Roughly how expensive the above is, i.e. how many additions are needed
int multiplyAddCost(int val) {
    int cost = 0;
    for (int digit : toSignedDigits(val, 31)) {
        cost += digit != 0;
    }
    return cost;
}

// Multiply a register by an int, storing in a second (which must be zero)
void multiply(std::string reg1, int val, std::string reg2) {
    checkSameSize(reg1, reg2);
    std::vector<int> a = lowToHigh(reg1);
    std::vector<int> result = lowToHigh(reg2);
    int n = a.size();
    std::vector<int> digits = toSignedDigits(val, n);
    bool resultIsZero = true;
    for (int i = 0; i < n; i++) {
        std::vector<int> aPart = firstFew(a, n-i);
        std::vector<int> resultPart = afterFirst(result, i);
        if (digits[i] == 1 && resultIsZero) {
            for (int j = 0; j < n-i; j++) {
                cx(aPart[j], resultPart[j]);
            }
        } else if (digits[i] == 1) {
            addCore(aPart, resultPart, {});
        } else if (digits[i] == -1) {
            subtractCore(aPart, resultPart, {});
        }
        resultIsZero = resultIsZero && digits[i] == 0;
    }
}

// Multiply a register by an int, storing in a second (which must be zero)
void multiplyTC(std::string reg1, int val, std::string reg2) {
    multiply(reg1, val, reg2);
}

// Rotate a list of qubits, such that whatever is in qubits[i] ends up in qubits[i+shift]
static void rotateCore(const std::vector<int>& qubits, int shift) {

    // Follow where each qubit goes, so that each is only swapped once
    int n = qubits.size();
    std::vector<bool> done(n, false);
    for (int i = 0; i < n; i++) {
        int current = i;
        done[current] = true;
        while (true) {
            int from = ((current - shift) % n + n) % n;
            if (done[from]) {
                break;
            }
            swap(qubits[current], qubits[from]);
            done[from] = true;
            current = from;
        }
    }

}

// Shift a register left by a certain amount
void shiftLeft(std::string reg, int shift) {
    if (shift > qubitList[reg].amount - 1) {
        std::cout << "ERROR: Shifting left overflow " << shift << " / " << qubitList[reg].amount << std::endl;
        exit(1);
    }
    rotateCore(lowToHigh(reg), shift);
}

// Shift a register right by a certain amount
void shiftRight(std::string reg, int shift) {
    if (shift > qubitList[reg].amount - 1) {
        std::cout << "ERROR: Shifting right overflow " << shift << " / " << qubitList[reg].amount << std::endl;
        exit(1);
    }
    rotateCore(lowToHigh(reg), -shift);
}

// Shift a register left by a certain amount, but not the leftmost bit
void shiftLeftTC(std::string reg, int shift) {
    if (shift > qubitList[reg].amount - 2) {
        std::cout << "ERROR: Shifting left overflow " << shift << " / " << qubitList[reg].amount << std::endl;
        exit(1);
    }
    std::vector<int> qubits = lowToHigh(reg);
    int sign = qubits.back();
    qubits.pop_back();
    rotateCore(qubits, shift);
    cx(sign, firstFew(qubits, shift));
}

// Shift a register right by a certain amount, but not the leftmost bit
void shiftRightTC(std::string reg, int shift) {
    if (shift > qubitList[reg].amount - 2) {
        std::cout << "ERROR: Shifting right overflow " << shift << " / " << qubitList[reg].amount << std::endl;
        exit(1);
    }
    std::vector<int> qubits = lowToHigh(reg);
    int sign = qubits.back();
    qubits.pop_back();
    rotateCore(qubits, -shift);
    cx(sign, afterFirst(qubits, int(qubits.size()) - shift));
}

// Given a register, subtract a fixed value from it
void subtract(std::string reg, int val) {
    addCore(lowToHigh(reg), -long(val), {});
}

// Given a register, subtract a fixed value from it
void subtractTC(std::string reg, int val) {
    addCore(lowToHigh(reg), -long(val), {});
}

// Given two registers, subtract the latter from the former
void subtract(std::string reg1, std::string reg2, bool checkDiff) {
    if (checkDiff) {
        checkSameSize(reg1, reg2);
    }
    std::vector<int> a = lowToHigh(reg2);
    std::vector<int> b = lowToHigh(reg1);
    subtractCore(firstFew(a, std::min(a.size(), b.size())), b, {});
}

// Given two registers, subtract the latter from the former (TC with diff)
void subtractTC(std::string reg1, std::string reg2) {
    subtractCore(lowToHigh(reg2), lowToHigh(reg1), {}, true);
}

// Given two registers, subtract the latter from the former, controlled
void subtractIf(std::string reg1, std::string reg2, std::string controlReg) {
    checkSameSize(reg1, reg2);
    subtractCore(lowToHighSigned(reg2), lowToHigh(reg1), lowToHigh(controlReg), true);
}

// Divide a register by another register, storing in a third
void divide(std::string divideThis, std::string byThis, std::string result, std::string remainder, int resultBits) {
    checkSameSize(divideThis, byThis);
    checkSameSize(divideThis, result);
    checkSameSize(divideThis, remainder);
    copy(divideThis, remainder);
    divideCore(lowToHigh(remainder), lowToHigh(byThis), lowToHigh(result), false, resultBits > 0 ? resultBits : qubitList[result].amount);
}

// Flip a register if (reg1 - reg2) is negative, ignoring any overflow
static void flipIfDiffNeg(std::string regToFlip, std::string reg1, std::string reg2) {

    // If one is smaller, extend its sign
    std::vector<int> a = lowToHigh(reg1);
    std::vector<int> b = lowToHigh(reg2);
    std::vector<int>& smaller = (a.size() < b.size()) ? a : b;
    int extra = std::abs(int(a.size()) - int(b.size()));
    int signQubit = smaller.back();
    std::string padding = "";
    std::vector<int> paddingQubits;
    if (extra > 0) {
        padding = ancillaLock(extra, "comparePadding");
        paddingQubits = lowToHigh(padding);
        smaller.insert(smaller.end(), paddingQubits.begin(), paddingQubits.end());
        cx(signQubit, paddingQubits);
    }

    // The sign bit of the difference depends on both signs and the borrow from the lower bits
    int signA = a.back();
    int signB = b.back();
    a.pop_back();
    b.pop_back();
    cx(signA, regToFlip);
    cx(signB, regToFlip);
    flipIfLessCore(regToFlip, a, b);
    if (extra > 0) {
        cx(signQubit, paddingQubits);
        ancillaFree(padding);
    }

}

// Flip a register if another register has a value less than another register
void flipIfLessOrEqualTC(std::string regToFlip, std::string regToCheck, std::string regToCheck2) {
    flipIfDiffNeg(regToFlip, regToCheck2, regToCheck);
    x(regToFlip);
}

// Flip a register if another register has a value greater than another register
void flipIfGreaterOrEqualTC(std::string regToFlip, std::string regToCheck, std::string regToCheck2) {
    flipIfDiffNeg(regToFlip, regToCheck, regToCheck2);
    x(regToFlip);
}

// Divide a register by another register, storing in a third, dealing with negatives
void divideTC(std::string divideThis, std::string byThis, std::string result, std::string remainder) {
    checkSameSize(divideThis, byThis);
    checkSameSize(divideThis, result);
    checkSameSize(divideThis, remainder);
    std::string firstIsNeg = ancillaLock(1, "firstIsNeg");
    std::string secondIsNeg = ancillaLock(1, "secondIsNeg");
    std::string resultIsNeg = ancillaLock(1, "resultIsNeg");
    flipIfNegTC(firstIsNeg, divideThis);
    flipIfNegTC(secondIsNeg, byThis);
    cx(firstIsNeg, resultIsNeg);
    cx(secondIsNeg, resultIsNeg);
    negIf(divideThis, firstIsNeg);
    negIf(byThis, secondIsNeg);
    copy(divideThis, remainder);

    // Both are now positive, so the top bits are zero (ignoring the one number whose negative
    // doesn't fit in the register, i.e. -4194304 for 23 bits)
    divideCore(lowToHigh(remainder), lowToHigh(byThis), lowToHigh(result), true, qubitList[result].amount);

    negIf(result, resultIsNeg);
    negIf(byThis, secondIsNeg);
    negIf(divideThis, firstIsNeg);
    cx(secondIsNeg, resultIsNeg);
    cx(firstIsNeg, resultIsNeg);
    flipIfNegTC(secondIsNeg, byThis);
    flipIfNegTC(firstIsNeg, divideThis);
    ancillaFree(firstIsNeg);
    ancillaFree(secondIsNeg);
    ancillaFree(resultIsNeg);
}

// ------------------------------------------
//                GARBAGE
// ------------------------------------------

// Clear values by swapping them to garbage
int clear(std::string regToDelete) {
    int numInUse = countUsed("garbage");
    if (numInUse + qubitList[regToDelete].amount > qubitList["garbage"].amount) {
        std::cout << "ERROR: Garbage register overflow " << numInUse + qubitList[regToDelete].amount << " / " << qubitList["garbage"].amount << std::endl;
        exit(1);
    }
    for (int i = 0; i < qubitList[regToDelete].amount; i++) {
        swap(qubitList[regToDelete].start + i, qubitList["garbage"].start + numInUse + i);
    }
    setGarbageUsed(numInUse + qubitList[regToDelete].amount);
    return qubitList["garbage"].start + numInUse;
}

// Clear values by swapping them to garbage, if another register is all ones
int clearIf(std::string regToDelete, std::string regToCheck) {
    int numInUse = countUsed("garbage");
    if (numInUse + qubitList[regToDelete].amount > qubitList["garbage"].amount) {
        std::cout << "ERROR: Garbage register overflow " << numInUse + qubitList[regToDelete].amount << " / " << qubitList["garbage"].amount << std::endl;
        exit(1);
    }
    for (int i = 0; i < qubitList[regToDelete].amount; i++) {
        cswap(regToCheck, qubitList[regToDelete].start + i, qubitList["garbage"].start + numInUse + i);
    }
    setGarbageUsed(numInUse + qubitList[regToDelete].amount);
    return qubitList["garbage"].start + numInUse;
}

// Get some garbage qubits as a register, for things that can be put there directly
std::string garbageLock(int numRequired) {
    int numInUse = countUsed("garbage");
    if (numInUse + numRequired > qubitList["garbage"].amount) {
        std::cout << "ERROR: Garbage register overflow " << numInUse + numRequired << " / " << qubitList["garbage"].amount << std::endl;
        exit(1);
    }
    setGarbageUsed(numInUse + numRequired);
    return subreg("garbage", numInUse, numInUse + numRequired);
}

// How much garbage has been used. This can be set back to an earlier value so that things which never 
// both happen in the same frame can use the same qubits
int getGarbageUsed() {
    return countUsed("garbage");
}
void setGarbageUsed(int numUsed) {
    std::vector<bool>& used = qubitList["garbage"].used;
    for (size_t i = 0; i < used.size(); i++) {
        used[i] = int(i) < numUsed;
    }
    peakGarbageUsed = std::max(peakGarbageUsed, numUsed);
}

// ------------------------------------------
//                 TRIG
// ------------------------------------------

// Flip various qubits depending on the value of a register, given a list for each possible value.
// If the list is shorter than the number of values then it's assumed that the rest never happen
void flipFromTable(std::string regToCheck, const std::vector<std::vector<int>>& toFlip) {
    std::vector<int> a = lowToHigh(regToCheck);
    int numUsed = 0;
    for (auto& qubits : toFlip) {
        numUsed += qubits.size() > 0;
    }

    // Any function can be written as the xor of various ands, i.e. 1 ^ x1 ^ x0x1 ^ ...
    // Here ands[i] is what to flip if all of the bits which are on in i are true
    std::vector<std::set<int>> ands(toFlip.size());
    for (size_t i = 0; i < toFlip.size(); i++) {
        ands[i].insert(toFlip[i].begin(), toFlip[i].end());
    }
    for (size_t bit = 0; bit < a.size(); bit++) {
        for (size_t i = 0; i < ands.size(); i++) {
            if ((i >> bit) & 1) {
                for (int qubit : ands[i ^ (1 << bit)]) {
                    if (!ands[i].erase(qubit)) {
                        ands[i].insert(qubit);
                    }
                }
            }
        }
    }
    int numAnds = 0;
    for (auto& qubits : ands) {
        numAnds += qubits.size() > 0;
    }

    // This is normally better than checking each value, since that also needs some x gates
    if (numAnds <= 2*numUsed) {
        for (size_t i = 0; i < ands.size(); i++) {
            std::vector<int> controls;
            for (size_t bit = 0; bit < a.size(); bit++) {
                if ((i >> bit) & 1) {
                    controls.push_back(a[bit]);
                }
            }
            cx(controls, std::vector<int>(ands[i].begin(), ands[i].end()));
        }
    } else {
        for (size_t i = 0; i < toFlip.size(); i++) {
            if (toFlip[i].size() > 0) {
                std::vector<int> zeros;
                for (size_t bit = 0; bit < a.size(); bit++) {
                    if (!((i >> bit) & 1)) {
                        zeros.push_back(a[bit]);
                    }
                }
                x(zeros);
                cx(a, toFlip[i]);
                x(zeros);
            }
        }
    }

}

// Get which qubits need to be flipped to set a register to a value
std::vector<int> qubitsForValue(std::string reg, int val) {
    std::vector<int> qubits;
    std::vector<int> a = lowToHigh(reg);
    for (size_t i = 0; i < a.size(); i++) {
        if ((long(val) >> i) & 1) {
            qubits.push_back(a[i]);
        }
    }
    return qubits;
}

// Take the cosine and/or sine of an angle, each shifted by some number of bits. Either register can 
// be empty, and doing this again sets them back to zero
void setCosAndSin(std::string angle, std::string cosReg, std::string sinReg, int extraBits) {
    std::vector<std::vector<int>> toFlip(361);
    auto addToTable = [&](const std::string& reg, int i, double val) {
        if (reg != "") {
            std::vector<int> qubits = qubitsForValue(reg, int(pow(2, extraBits)*val));
            toFlip[i].insert(toFlip[i].end(), qubits.begin(), qubits.end());
        }
    };
    for (int i = 0; i < 361; i++) {
        double angleRad = i * M_PI / 180.0;
        addToTable(cosReg, i, cos(angleRad));
        addToTable(sinReg, i, sin(angleRad));
    }
    flipFromTable(angle, toFlip);
}

// ------------------------------------------
//                 RANDOM
// ------------------------------------------

// Use the random register to return true or false
void flipWithChance(std::string reg, double prob) {

    // Add random x gates to the random register
    std::vector<int> toInvert;
    for (int i = 0; i < qubitList["random"].amount; i++) {
        if (rand() % 2) {
            toInvert.push_back(qubitList["random"].start + i);
        }
    }
    x(toInvert);

    // Compare the random register to the probability
    int compareInt = int(prob * pow(2, qubitList["random"].amount) - pow(2, qubitList["random"].amount - 1));
    flipIfLessOrEqualTC(reg, "random", compareInt);
    x(toInvert);

}

// ------------------------------------------
//                 MISC
// ------------------------------------------

// Add offsets to each register (so that the zero state is the starting state)
void addOffsets() {
	for (auto& [key, value] : qubitList) {
		if (value.offset != 0) {
            if (value.isTC) {
                setValTC(key, value.offset);
            } else {
                setVal(key, value.offset);
            }
		}
	}
}

// Create a domregister of a register
std::string domreg(std::string regName, int newSize) {
    std::string newRegName = "ancillaDom" + regName + "to" + std::to_string(newSize);
    ancillaLock(newSize, newRegName);
    copyTC(regName, newRegName);
    return newRegName;
}

