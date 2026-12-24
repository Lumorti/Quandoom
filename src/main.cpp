#include <iostream>
#include <vector>
#include <random>
#include <chrono>
#include "SDL.h" // sudo apt-get install libsdl2-dev
#include "simulator.h"

// This file is used for both simulators. For run_full the circuit does everything, whilst for
// run_partial the circuit only does the game logic and then we draw the screen here
#ifdef PARTIAL
#include "renderer.h"
#include <filesystem>
const std::string simulatorType = "partial";
#else
const std::string simulatorType = "full";
#endif

// Entry point
int main(int argc, char** argv) {
    if (argc < 2) {
        std::cout << "Usage: ./run_" << simulatorType << " <circuit_file>" << std::endl;
        return 1;
    }

    // Load the circuit file
    Simulator sim;
    auto loadStart = std::chrono::steady_clock::now();
    if (!sim.load(argv[1]) || !sim.checkType(simulatorType)) {
        return 1;
    }
    std::chrono::duration<double> loadTime = std::chrono::steady_clock::now() - loadStart;
    std::cout << "Loaded circuit in " << loadTime.count() << " s" << std::endl;

    // For drawing the screen if the circuit doesn't
    #ifdef PARTIAL
    // If not being run from the folder with the sprites, look for them next to the executable
    std::error_code pathError;
    char* basePath = SDL_GetBasePath();
    if (basePath != NULL && !std::filesystem::exists("sprites", pathError)) {
        std::filesystem::current_path(std::filesystem::u8path(basePath), pathError);
    }
    SDL_free(basePath);
    if (!std::filesystem::exists("sprites", pathError)) {
        std::cout << "ERROR: Could not find the sprites folder, it should be next to the simulator" << std::endl;
        return 1;
    }
    Renderer renderer(sim);
    #endif

    // Create a window, with the screen as a texture so that it can all be drawn at once
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        std::cout << "ERROR: Could not start SDL: " << SDL_GetError() << std::endl;
        return 1;
    }
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    SDL_Window* window = SDL_CreateWindow("Quandoom", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, 1280, 720, SDL_WINDOW_RESIZABLE);
    SDL_Renderer* sdlRenderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    SDL_Texture* texture = SDL_CreateTexture(sdlRenderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, sim.screenWidth, sim.screenHeight);
    if (window == NULL || sdlRenderer == NULL || texture == NULL) {
        std::cout << "ERROR: Could not create the window: " << SDL_GetError() << std::endl;
        return 1;
    }
    SDL_RenderSetLogicalSize(sdlRenderer, sim.screenWidth, sim.screenHeight);
    std::vector<Uint32> pixels(sim.screenWidth * sim.screenHeight);

    // Which key is used for each input
    const Uint8* keystates = SDL_GetKeyboardState(NULL);
    const std::vector<int> keys = {SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT, SDL_SCANCODE_UP,
                                   SDL_SCANCODE_DOWN, SDL_SCANCODE_SPACE, SDL_SCANCODE_LALT,
                                   SDL_SCANCODE_LCTRL, SDL_SCANCODE_1, SDL_SCANCODE_2};
    const std::vector<std::string> inputs = {"inputLeft", "inputRight", "inputUp", "inputDown", "inputSpace",
                                             "inputAlt", "inputCtrl", "input1", "input2"};

    // Find the qubit for each input, not all circuits have all of them. Older circuits don't say where 
    // anything is, but for those the inputs are always the first qubits
    std::vector<std::pair<int, int>> qubitAndKey;
    for (size_t i = 0; i < inputs.size(); i++) {
        if (sim.registers.empty()) {
            qubitAndKey.push_back({i, keys[i]});
        } else if (sim.registers.count(inputs[i])) {
            qubitAndKey.push_back({sim.registers[inputs[i]].start, keys[i]});
        }
    }

    // The main game loop
    std::vector<uint8_t> state(sim.totalQubits, 0);
    std::mt19937 rng(std::random_device{}());
    bool quit = false;
    while (!quit) {
        auto frameStart = std::chrono::steady_clock::now();

        // Run the circuit
        int64_t numGates = sim.runFrame(state, [&](){return rng() & 1;});
        std::chrono::duration<double, std::micro> micros = std::chrono::steady_clock::now() - frameStart;
        std::cout << long(micros.count()) << " us to run circuit = " << 1.0e6 / micros.count() << " fps, ";
        std::cout << numGates << " gates over " << sim.numCores << " cores\n";

        // Output the state to the screen
        #ifdef PARTIAL
        const uint8_t* screen = renderer.draw(state).data();
        #else
        const uint8_t* screen = state.data() + sim.nonScreenQubits;
        #endif
        for (size_t i = 0; i < pixels.size(); i++) {
            pixels[i] = screen[i] ? 0xFFFFFFFF : 0xFF000000;
        }
        SDL_UpdateTexture(texture, NULL, pixels.data(), sim.screenWidth * sizeof(Uint32));
        SDL_SetRenderDrawColor(sdlRenderer, 0, 0, 0, 255);
        SDL_RenderClear(sdlRenderer);
        SDL_RenderCopy(sdlRenderer, texture, NULL, NULL);
        SDL_RenderPresent(sdlRenderer);

        // Framerate limiter: 20 fps = 1 frame / 50 milliseconds
        int millis = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - frameStart).count();
        if (millis < 50) {
            SDL_Delay(50 - millis);
        }

        // Adjust the state based on the keyboard inputs
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) {
                quit = true;
            }
        }
        for (auto& [qubit, key] : qubitAndKey) {
            state[qubit] = keystates[key];
        }

    }

    // Quit the game
    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(sdlRenderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;

}
