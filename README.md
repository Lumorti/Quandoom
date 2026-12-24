Edit 24/12/2026: I got access to Opus 5.6 and told it to optimize this, so now the qubit count is down from 72,376 to 66,435 and the gate count is down from 82.6 million to 3.9 million. There is also now a "partial" mode, in which only the logic is done as quantum and the line drawing is done classically, which cuts the qubit count down to 319 and gate count down to 407,000.

-----------

## Quandoom

It is a well-known fact that all useful computational devices ever created are [capable of running DOOM](https://www.reddit.com/r/itrunsdoom/). Despite decades of active research, there is yet to be developed a single practical use for quantum computers. This changes today, with the release of Quandoom, a port of the first level of DOOM designed for a quantum computer, given as a single QASM file, using a mere 66,000 qubits and 4 million gates. Although such a quantum computer doesn't exist right now, Quandoom is efficiently simulatable on a classical computer, capable of running at 20 fps on my laptop using the accompanying lightweight QASM simulator. This repository contains both the simulator and the code used to generate the circuit. There is also an arXiv document explaining things [here](https://arxiv.org/abs/2412.12162v1).

The game loop is as follows:
1) the user pressing a key sets the value of one of the input qubits
2) the QASM file containing all of the quantum gates is applied to the entire state
3) the last 64,000 qubits are measured and displayed as a 320 x 200 screen of binary pixels
4) the screen and input qubits are reset and the process repeats

There is also a "partial" mode in which the game logic is still handled as a quantum circuit, but the final rendering is done classically, which instead needs only 319 qubits.

![Gif of Quandoom](example.gif)

### How To Play It

First, download the latest release for your system from [here](https://github.com/Lumorti/Quandoom/releases/latest) and unzip it. Each one contains both the full circuit and the partial circuit (see [below](#full-and-partial)), as well as a simulator for each.

Windows: run the quantum circuit (quandoom_full.qasm) with the simulator by dragging it onto run_full.exe

Linux: open a terminal in the folder and run `./run_full quandoom_full.qasm`

macOS (Apple silicon): open a terminal in the folder, run `xattr -dr com.apple.quarantine .` to allow the unsigned executables, and then run `./run_full quandoom_full.qasm`

For the partial version, do the same but with quandoom_partial.qasm and run_partial.

### Changes Versus The Original

Alright, so after like a year of working on this I got bored, so it doesn't have all the features from the original DOOM. More specifically:

- it's only the first level, more could be added, it's just a matter of mapping them
- everything is x-ray due to reversibility shenanigans
- no color because it'd make rendering a lot harder and the x-ray would look weirder
- no music or sound
- no level secrets, although again it's just a matter of mapping
- enemies can't travel between rooms
- no automap, because eh
- imp fireball is hitscan rather than a projectile
- minor tweaks regarding armor/health/damage to make it more reversible-friendly

### Compiling

If the distributed executable doesn't work for you (or you don't trust my binaries), or you want to generate the circuit yourself, you can compile everything on Linux using:
```bash
sudo apt-get install g++ make libsdl2-dev libomp-dev -y
git clone https://github.com/Lumorti/Quandoom
cd Quandoom
make
```

Or on macOS using:
```bash
brew install libomp sdl2
git clone https://github.com/Lumorti/Quandoom
cd Quandoom
make macos
```

This makes two types of executable: **run** (the simulator) and **gen** (the code generating the circuit). The simulator needs SDL and OpenMP, whilst the generator doesn't have any non-standard dependencies, it's pure C++.

If you wanna use this code to try to make your own 3D quantum game, be my guest, I would love to see it. Or maybe better would be actually turn this into a more portable/versatile game engine to make it even easier for people to do stuff like this as a quantum circuit.

### Full and Partial

There are two versions of the circuit:
- **full** (`make full`, giving `gen_full` and `run_full`): everything happens in the circuit, including drawing the screen. This needs about 66k qubits, most of which are the pixels.
- **partial** (`make partial`, giving `gen_partial` and `run_partial`): the circuit only does the game logic (movement, collisions, enemies, shooting etc.), with the screen then being drawn classically based on the state of the qubits. This needs 319 qubits, and far fewer gates.

For example, to generate and then play the partial version:
```
make partial
./gen_partial
./run_partial quandoom_partial.qasm
```

The type is written at the top of each file, so the simulators will refuse to run the wrong one. Run these from the main folder of the repository, since they need the sprites.

### Making A Release

Run the "release" workflow from the Actions tab on GitHub. This builds everything, generates both circuits and then creates the next release (v2, v3, etc.) with a zip for each system.

### Notes

Some things that have been pointed out to me or asked about, since the release:
- There are some MCMT instructions that technically aren't valid QASM, since I use a lot of "x qubit1 qubit2" to mean that we apply an x gate to qubit 1 and also simultaneously to qubit 2. But apparently that isn't in the OPENQASM 3 standard, despite it being physically valid. I cannot be bothered to change the code to make it specifically compliant, because conforming specifically to the QASM standard is not the aim of the project. The circuit is a valid quantum circuit, and that's what matters. Also, the file size would be huge if we have to split x q1 q2 q3 ... q10000 into 10000 different instructions. Also, simulation speed will be reduced, I deliberately compress things like static sprite draws into big x gates acting in parallel on many qubits.
- Yes, the sprites are all pre-scaled, as I didn't want to have to do nearest neighbour scaling inside the circuit. Likewise, the ray casting is also baked-in (i.e. pre-calculated for all sections in each room). It's not pretty, but it works and it keeps the circuit smaller.
- None of the original DOOM source code was used to make this. It's a rendering engine built from the ground up using reversible gates. It would have been a lot more effort to try to convert the non-reversible code directly.
- I'm aware that the addition subroutine and other binary operations are far from optimal. The circuit size could be reduced with optimization of these, it's true, but at some point I was so sick of dealing with binary operations that I just wanted to get to doing the "fun" game logic and sprite stuff.

### Legal Disclaimer

This is a recreation from scratch of the first level of the original DOOM game, which was released as shareware by Id Software in 1997. This project is released as a non-commercial open-source project made in good faith in relation to the "anything can run DOOM" internet meme, for which a vast number of fan-made ports to various devices already exist. This project does not serve as a replacement for the original DOOM, acting purely as a joke/parody, a fact which should be obvious to anyone using it. DOOM, its characters, assets and level design are the intellectual property of Id Software. The author of this work advises anyone who actually wants to play the game to download the official shareware version. 
