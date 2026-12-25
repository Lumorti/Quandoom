#!/usr/bin/env python3
"""Checks that a circuit only contains valid quantum operations.

Each gate should act on different qubits, all of which exist, and a controlled call shouldn't touch
the qubits controlling it. This is since the simulator would happily run such things.

    python3 tools/check_valid.py <circuit>
"""

import re
import sys


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    number = re.compile(r"\d+")
    num_qubits = 0
    main_function = -1
    current = main_function
    touched = {main_function: set()}
    children = {main_function: set()}
    calls = []
    problems = []
    with open(sys.argv[1]) as file:
        for line_number, line in enumerate(file, 1):
            if line.startswith("qreg"):
                num_qubits = int(number.search(line)[0])
            elif line.startswith("gate"):
                current = int(number.search(line)[0])
                touched[current] = set()
                children[current] = set()
            elif line.startswith("}"):
                current = main_function
            elif line.startswith(("ctrl", "x", "h", "G")):
                num_controls = line.count("ctrl @ ")
                gate = line[7 * num_controls:]
                qubits = [int(val) for val in number.findall(gate)]
                if gate[0] == "G":
                    function = qubits.pop(0)
                    children[current].add(function)
                    if num_controls > 0:
                        calls.append((line_number, function, qubits[:num_controls]))
                    qubits = qubits[:num_controls]
                if len(set(qubits)) != len(qubits):
                    problems.append(f"line {line_number}: the same qubit is used twice")
                if qubits and max(qubits) >= num_qubits:
                    problems.append(f"line {line_number}: uses a qubit which doesn't exist")
                touched[current].update(qubits)

    # For each function, which control qubits it or anything it calls uses, as a bitmask
    controls = {qubit for _, _, qubits in calls for qubit in qubits}
    bits = {qubit: 1 << i for i, qubit in enumerate(sorted(controls))}
    masks = {}

    def mask(function):
        if function not in masks:
            if function not in touched:
                problems.append(f"function G{function} is called but never defined")
                touched[function], children[function] = set(), set()
            total = 0
            for qubit in touched[function] & controls:
                total |= bits[qubit]
            for child in children[function]:
                total |= mask(child)
            masks[function] = total
        return masks[function]

    sys.setrecursionlimit(100000)
    for line_number, function, qubits in calls:
        if any(mask(function) & bits[qubit] for qubit in qubits):
            problems.append(f"line {line_number}: G{function} uses a qubit which controls it")
    mask(main_function)

    if num_qubits == 0 or not calls:
        problems.append("this doesn't look like a circuit")
    for problem in problems[:20]:
        print("PROBLEM:", problem)
    print(f"{sys.argv[1]}: {len(calls)} controlled calls, {len(problems)} problems")
    sys.exit(1 if problems else 0)


if __name__ == "__main__":
    main()
