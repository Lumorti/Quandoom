// Checks each of the arithmetic routines against normal integer arithmetic, making sure that
// everything not meant to change (including the ancillas) is left as it was

#include "../src/globals.h"
#include "../src/registers.h"
#include "../src/binary.h"
#include <functional>
#include <iostream>
#include <random>

static std::mt19937 rng(1);
static int numFailed = 0;

// Interpret a value as signed
static long toSigned(long val, int bits) {
    val &= (1L << bits) - 1;
    return (val >> (bits-1)) ? val - (1L << bits) : val;
}

// Run a routine on registers A, B, C, D (of the given sizes) and flag F
typedef std::vector<long> Vals;
static void check(std::string name, std::vector<int> sizes, std::function<void()> routine, std::function<void(Vals&)> expected, std::function<bool(const Vals&)> valid = [](const Vals&){return true;}, int numZero = 0) {
    std::vector<std::string> names = {"A", "B", "C", "D", "F"};
    sizes.push_back(1);
    while (sizes.size() < 5) {
        sizes.insert(sizes.end()-1, 1);
    }
    qubitList.clear();
    int pos = 0;
    for (size_t i = 0; i < names.size(); i++) {
        qubitList[names[i]] = {.saved = true, .start = pos, .end = pos + sizes[i], .amount = sizes[i]};
        pos += sizes[i];
    }
    qubitList["ancilla"] = {.saved = true, .start = pos, .end = pos + 300, .amount = 300};
    qubitList["ancilla"].used.resize(300, false);
    output = Circuit();
    routine();
    size_t numGates = output.size();
    if (getNumAncillaUsed() != 0) {
        std::cout << "FAILED " << name << ": ancillas not freed" << std::endl;
        numFailed++;
    }

    // Try it with lots of random values, more often picking the edge cases
    for (int test = 0; test < 3000; test++) {
        Vals vals;
        for (size_t i = 0; i < names.size(); i++) {
            long mask = (1L << sizes[i]) - 1;
            long val = rng() & mask;
            int style = rng() % 8;
            if (style == 0) {val = rng() % 4;}
            if (style == 1) {val = mask - rng() % 4;}
            if (style == 2) {val = (mask/2) + (rng() % 4) - 1;}
            if (style == 3 && i > 0) {val = vals[i-1];}
            vals.push_back(val & mask);
        }
        for (int i = 0; i < numZero; i++) {
            vals[3-i] = 0;
        }
        if (!valid(vals)) {
            continue;
        }
        std::vector<int> state(pos + 300, 0);
        auto forEachBit = [&](std::function<void(int, size_t, int)> func) {
            for (size_t i = 0; i < names.size(); i++) {
                for (int j = 0; j < sizes[i]; j++) {
                    func(qubitList[names[i]].end - 1 - j, i, j);
                }
            }
        };
        forEachBit([&](int qubit, size_t i, int j) {state[qubit] = (vals[i] >> j) & 1;});
        for (size_t i = 0; i < output.size(); i++) {
            GateView gate = output.get(i);
            bool allOn = true;
            for (int j = 0; j < gate.numControls; j++) {
                allOn = allOn && state[gate.controls[j]];
                for (int k = 0; k < gate.numTargets; k++) {
                    if (gate.controls[j] == gate.targets[k]) {
                        std::cout << "FAILED " << name << ": control is also a target" << std::endl;
                        numFailed++;
                        return;
                    }
                }
            }
            for (int j = 0; j < gate.numTargets && allOn; j++) {
                state[gate.targets[j]] ^= 1;
            }
        }
        Vals wanted = vals;
        expected(wanted);
        Vals got(names.size(), 0);
        forEachBit([&](int qubit, size_t i, int j) {got[i] |= long(state[qubit]) << j;});
        for (size_t i = 0; i < names.size(); i++) {
            wanted[i] &= (1L << sizes[i]) - 1;
        }
        int dirty = 0;
        for (int i = pos; i < pos + 300; i++) {
            dirty += state[i];
        }
        if (got != wanted || dirty) {
            std::cout << "FAILED " << name << ":";
            for (size_t i = 0; i < names.size(); i++) {
                std::cout << " " << names[i] << "=" << vals[i] << "->" << got[i] << " (wanted " << wanted[i] << ")";
            }
            std::cout << ", " << dirty << " ancillas left on" << std::endl;
            numFailed++;
            return;
        }
    }
    std::cout << "passed " << name << " (" << numGates << " gates)" << std::endl;
}

int main() {
    for (int n : {1, 2, 3, 5, 8, 10, 23}) {
        std::string size = " (" + std::to_string(n) + ")";
        int big = n + 4;
        auto s = [](long val, int bits) {return toSigned(val, bits);};

        // Addition and subtraction
        check("add" + size, {n, n}, [](){add("A", "B");}, [](Vals& v){v[0] += v[1];});
        check("addIf" + size, {n, n}, [](){addIf("A", "B", "F");}, [](Vals& v){v[0] += v[4]*v[1];});
        check("addSmaller" + size, {big, n}, [](){addSmaller("A", "B");}, [](Vals& v){v[0] += v[1];});
        check("addTC" + size, {big, n}, [](){addTC("A", "B");}, [=](Vals& v){v[0] += s(v[1], n);});
        check("subtract" + size, {n, n}, [](){subtract("A", "B");}, [](Vals& v){v[0] -= v[1];});
        check("subtract smaller" + size, {big, n}, [](){subtract("A", "B", false);}, [](Vals& v){v[0] -= v[1];});
        check("subtract larger" + size, {n, big}, [](){subtract("A", "B", false);}, [](Vals& v){v[0] -= v[1];});
        check("subtractTC" + size, {big, n}, [](){subtractTC("A", "B");}, [=](Vals& v){v[0] -= s(v[1], n);});
        check("subtractIf" + size, {n, n}, [](){subtractIf("A", "B", "F");}, [](Vals& v){v[0] -= v[4]*v[1];});
        check("neg" + size, {n}, [](){neg("A");}, [](Vals& v){v[0] = -v[0];});
        check("negIf" + size, {n}, [](){negIf("A", "F");}, [](Vals& v){v[0] = v[4] ? -v[0] : v[0];});

        // Versions with several controls or registers of different sizes
        check("addIfAnd" + size, {big, n}, [](){addIfAnd("A", "B", {"C", "F"});}, [=](Vals& v){v[0] += v[2]*v[4]*s(v[1], n);});
        check("subtractIfAnd" + size, {big, n}, [](){subtractIfAnd("A", "B", {"C", "F"});}, [=](Vals& v){v[0] -= v[2]*v[4]*s(v[1], n);});
        check("subtractStored" + size, {big, n}, [](){qubitList["B"].base = 13; qubitList["B"].scale = 2; subtractStored("A", "B");}, [](Vals& v){v[0] -= 13 + 2*v[1];});

        // Things with constants
        for (int rep = 0; rep < 12; rep++) {
            int val = rng() % (1 << n);
            if (rep == 0) {val = 0;}
            if (rep == 1) {val = 1;}
            if (rep == 2) {val = (1 << n) - 1;}
            int valTC = toSigned(val, n);
            std::string sizeVal = size + " with " + std::to_string(val);
            check("add" + sizeVal, {n}, [=](){add("A", val);}, [=](Vals& v){v[0] += val;});
            check("addTC" + sizeVal, {n}, [=](){addTC("A", valTC);}, [=](Vals& v){v[0] += valTC;});
            check("addIf" + sizeVal, {n}, [=](){addIf("A", val, "F");}, [=](Vals& v){v[0] += v[4]*val;});
            check("subtract" + sizeVal, {n}, [=](){subtract("A", val);}, [=](Vals& v){v[0] -= val;});
            check("subtractIf" + sizeVal, {n}, [=](){subtractIf("A", val, "F");}, [=](Vals& v){v[0] -= v[4]*val;});
            check("flipIfLessOrEqual" + sizeVal, {n}, [=](){flipIfLessOrEqual("F", "A", val);}, [=](Vals& v){v[4] ^= v[0] <= val;});
            check("flipIfGreaterOrEqual" + sizeVal, {n}, [=](){flipIfGreaterOrEqual("F", "A", val);}, [=](Vals& v){v[4] ^= v[0] >= val;});
            check("flipIfLessOrEqualTC" + sizeVal, {n}, [=](){flipIfLessOrEqualTC("F", "A", valTC);}, [=](Vals& v){v[4] ^= s(v[0], n) <= valTC;});
            check("flipIfGreaterOrEqualTC" + sizeVal, {n}, [=](){flipIfGreaterOrEqualTC("F", "A", valTC);}, [=](Vals& v){v[4] ^= s(v[0], n) >= valTC;});
            check("flipIfEqual" + sizeVal, {n}, [=](){flipIfEqual("F", "A", val);}, [=](Vals& v){v[4] ^= v[0] == val;});
            int end = std::min(val + int(rng() % 8), (1 << n) - 1);
            check("flipIfInRange" + sizeVal, {n}, [=](){flipIfInRange("F", "A", val, end);}, [=](Vals& v){v[4] ^= v[0] >= val && v[0] <= end;});
            check("flipIfInRange scaled" + sizeVal, {n}, [=](){qubitList["A"].base = 5; qubitList["A"].scale = 3; flipIfInRange("F", "A", val, end);}, [=](Vals& v){long a = 5 + 3*v[0]; v[4] ^= a >= val && a <= end;});
            check("multiplyAddUnsigned" + sizeVal, {n, big}, [=](){multiplyAddUnsigned("A", valTC, "B");}, [=](Vals& v){v[1] += v[0]*valTC;});
            check("multiplyAddUnsigned smaller" + sizeVal, {big, n}, [=](){multiplyAddUnsigned("A", valTC, "B");}, [=](Vals& v){v[1] += v[0]*valTC;});
            check("multiply" + sizeVal, {n, 1, 1, n}, [=](){multiply("A", val, "D");}, [=](Vals& v){v[3] = v[0]*val;}, [](const Vals&){return true;}, 1);
        }

        // Comparisons
        check("flipIfEqual" + size, {n, n}, [](){flipIfEqual("F", "A", "B");}, [](Vals& v){v[4] ^= v[0] == v[1];});
        check("flipIfEqual larger" + size, {n, big}, [](){flipIfEqual("F", "A", "B");}, [](Vals& v){v[4] ^= v[0] == v[1];});
        for (int m : {n, big}) {
            std::string sizes = " (" + std::to_string(n) + ", " + std::to_string(m) + ")";
            check("flipIfLessOrEqual" + sizes, {n, m}, [](){flipIfLessOrEqual("F", "A", "B");}, [](Vals& v){v[4] ^= v[0] <= v[1];});
            check("flipIfLessOrEqual swapped" + sizes, {m, n}, [](){flipIfLessOrEqual("F", "A", "B");}, [](Vals& v){v[4] ^= v[0] <= v[1];});
            check("flipIfLessOrEqualTC" + sizes, {n, m}, [](){flipIfLessOrEqualTC("F", "A", "B");}, [=](Vals& v){v[4] ^= s(s(v[1], m) - s(v[0], n), m) >= 0;});
            check("flipIfGreaterOrEqualTC swapped" + sizes, {m, n}, [](){flipIfGreaterOrEqualTC("F", "A", "B");}, [=](Vals& v){v[4] ^= s(s(v[0], m) - s(v[1], n), m) >= 0;});
        }

        // Shifts
        if (n > 3) {
            for (int shift : {1, 2, n-2}) {
                std::string sizeShift = size + " by " + std::to_string(shift);
                long mask = (1L << n) - 1, half = 1L << (n-1);
                check("shiftLeft" + sizeShift, {n}, [=](){shiftLeft("A", shift);}, [=](Vals& v){v[0] = (v[0] << shift) | ((v[0] & mask) >> (n-shift));});
                check("shiftRight" + sizeShift, {n}, [=](){shiftRight("A", shift);}, [=](Vals& v){v[0] = (v[0] >> shift) | (v[0] << (n-shift));});
                check("shiftLeftTC" + sizeShift, {n}, [=](){shiftLeftTC("A", shift);}, [=](Vals& v){
                    long low = v[0] & (half-1), sign = v[0] & half;
                    low = ((low << shift) | (low >> (n-1-shift))) & (half-1);
                    v[0] = sign | (sign ? low ^ ((1L << shift)-1) : low);
                });
                check("shiftLeftTC then shiftRightTC" + sizeShift, {n}, [=](){shiftLeftTC("A", shift); shiftRightTC("A", shift);}, [](Vals&){});
            }
        }
    }

    // Multiplication and division, needing the results to start as zero
    for (int n : {2, 3, 5, 8, 15}) {
        std::string size = " (" + std::to_string(n) + ")";
        long mask = (1L << n) - 1, half = 1L << (n-1);
        auto s = [=](long val) {return toSigned(val, n);};
        check("multiply" + size, {n, n, n}, [](){multiply("A", "B", "C");}, [](Vals& v){v[2] = v[0]*v[1];}, [](const Vals& v){return true;}, 2);
        if (n >= 8) {
            check("multiply signedBits" + size, {n, n, n}, [](){qubitList["B"].signedBits = 5; multiply("A", "B", "C");}, [](Vals& v){v[2] = v[0]*v[1];}, [=](const Vals& v){return s(v[1]) >= -16 && s(v[1]) < 16;}, 2);
        }
        for (int val : {1, 160, -62, 41}) {
            check("multiplyAddLow" + size + " with " + std::to_string(val), {n+3, n+1, 2*n+5}, [=](){multiplyAddLow("A", n, "B", n, val, "C");}, [=](Vals& v){v[2] += val*s(v[0])*s(v[1]);});
        }
        check("divide" + size, {n, n, n, n}, [](){divide("A", "B", "C", "D");}, [=](Vals& v){
            v[2] = v[1] ? v[0]/v[1] : mask;
            v[3] = v[1] ? v[0]%v[1] : v[0];
        }, [](const Vals& v){return true;}, 2);
        check("divideTC" + size, {n, n, n, n}, [](){divideTC("A", "B", "C", "D");}, [=](Vals& v){
            long a = std::labs(s(v[0])), b = std::labs(s(v[1]));
            long result = b ? a/b : mask;
            v[2] = ((s(v[0]) < 0) != (s(v[1]) < 0)) ? -result : result;
            v[3] = b ? a%b : a;
        }, [=](const Vals& v){return v[0] != half && v[1] != half;}, 2);
    }

    if (numFailed > 0) {
        std::cout << numFailed << " FAILED" << std::endl;
        return 1;
    }
    std::cout << "All passed" << std::endl;
    return 0;
}
