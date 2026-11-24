# Easter Island: Mystery of the Moai
https://pjfrontend.github.io/easter-island/

A procedural survival and exploration game originally prototyped in HTML5/JavaScript and ported to **C++17** with **SDL 3** for native desktop builds and **Emscripten (WebAssembly)** for browser play.

Explore a procedurally generated island chunk-by-chunk, manage your hunger, thirst, and rest, gather resources, craft meals, use your radar to track nearby statues, and uncover all **100 Moai** to solve the mystery.

---

## Gameplay & Features

* **Procedural Chunk World:** Endless exploration generated deterministically from a 2D spatial hash (`WORLD_SEED = 12345`, `CHUNK_SIZE = 320`) with trees, berry bushes, water springs, and 100 Moai statues distributed across the island.


* **Survival Mechanics:** Keep an eye on **Food**, **Water**, and **Rest**. Running out of any stat triggers a Game Over screen, while discovering all 100 Moai triggers a Victory screen.


* **Resource Gathering & Crafting:** Walk over resources to harvest them automatically:


* **Trees:** `+1 Wood`


* **Berry Bushes:** `+2 Berries`


* **Water Springs:** `+30 Water` (capped at 100%)


* **Craft Meal (`2 Wood` + `3 Berries`):** Restores `+35 Food` and `+15 Water` (capped at 100%).




* **Resting & Recovery:** Toggle rest mode to recover **Rest** (`+8/s`), at the cost of faster **Food** (`-1.5/s`) and **Water** (`-2.5/s`) drain compared to normal movement (`-0.9/s` food, `-1.6/s` water, `-0.8/s` rest).


* **Moai Radar:** Detects the nearest undiscovered Moai within range (`600` world units), displaying distance and a directional indicator arrow.


* **Sprite & Fallback Rendering:** Loads PNG sprites (`explorer.png`, `tree.png`, `blueberries.png`, `pond.png`, `moai.png`, `grass.png`) from `img/` with automatic fallback shapes if any texture is missing.



---

## Controls

| Action | Native / C++ (`main.cpp`) | Web Prototype (`index.html`) |
| --- | --- | --- |
| **Move** | `WASD` or `Arrow Keys` | `WASD` or `Arrow Keys` |
| **Harvest Items / Discover Moai** | Walk over objects | Walk over objects |
| **Craft Meal (2 Wood, 3 Berries)** | `C` | Click **Craft Meal** button |
| **Toggle Rest / Wake** | `R` | Click **Rest / Wake (Toggle)** button |
| **Restart (Game Over / Victory)** | `Enter`, `Space`, or `R` | Click **Try Again / Play Again** button |



## Building & Running

### 1. Native Windows Build (MSYS2 UCRT64)

Requires [**MSYS2**](https://www.msys2.org/) (`C:\msys64`) with `g++` (UCRT64) and `SDL3` / `SDL3_image` installed.

1. Run `build_win.bat`.


2. The script compiles `main.cpp` into `game\moai_game.exe`, copies required UCRT64/SDL3 DLLs and `img/` assets into `game\`, and launches the game.



### 2. WebAssembly Build (Emscripten via MSYS2 UCRT64)

Requires **MSYS2** (`C:\msys64`) with the Emscripten package installed (`pacman -S mingw-w64-ucrt-x86_64-emscripten`).

1. Run `build_web.bat` (or run `./build_web.sh` inside an MSYS2 UCRT64 shell).


2. The script sets `EM_CACHE=C:/emcache`, builds the `sdl3` port if needed, stages `img/` via `--preload-file`, compiles `main.cpp` to `web/index.html`, opens `http://localhost:8080/index.html`, and starts a local Python HTTP server on port `8080`.



> **Note:** On the web build, `main.cpp` uses `SDL_LoadPNG` (SDL 3.4+) instead of `SDL3_image`, and `build_web.sh` defaults to `-O0` (`OPT="${OPT:--O0}"`) to avoid `wasm-opt` hangs on that environment.
> 
> 

### 3. Original HTML5/JS Version

Open `index.html` in a browser (serving over a local HTTP server is recommended if loading local `./output/*.png` sprite paths from disk).

---

## Port Notes (HTML5/JS → C++ / SDL 3 / Emscripten)

* **Single C++ Codebase:** `main.cpp` encapsulates game state in `Game` and uses a `while` loop on desktop and `emscripten_set_main_loop_arg` on WebAssembly.


* **Consistent Paths in Emscripten:** `build_web.bat` delegates directly to `build_web.sh` inside MSYS2 UCRT64 so Emscripten sees consistent paths and preserves its cache (`C:/emcache`).