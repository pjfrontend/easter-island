#include <SDL3/SDL.h>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
// Web build: SDL3_image isn't available as an Emscripten port, so we use SDL3's
// built-in PNG loader (SDL 3.4+). All game sprites are PNG files.
static SDL_Surface* loadImageFile(const char* path) { return SDL_LoadPNG(path); }
#else
#include <SDL3_image/SDL_image.h>
static SDL_Surface* loadImageFile(const char* path) { return IMG_Load(path); }
#endif

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string>
#include <unordered_set>
#include <vector>

struct SpriteAsset {
    SDL_Texture* tex = nullptr;
    float w = 0.0f;
    float h = 0.0f;
};

struct WorldObject {
    std::string id;
    float x = 0.0f;
    float y = 0.0f;
    std::string type; // "tree", "bush", "spring", "moai"
    SDL_Color fallbackColor{255, 255, 255, 255};
    int moaiIndex = -1;
};

struct Player {
    float x = 0.0f;
    float y = 0.0f;
    float speed = 4.0f;
    float size = 15.0f;
    float food = 100.0f;
    float water = 100.0f;
    float rest = 100.0f;
    int wood = 0;
    int berries = 0;
    std::unordered_set<int> discoveredMoai;
    bool isResting = false;
    bool facingLeft = false;
};

static const int CHUNK_SIZE = 320;
static const int WORLD_SEED = 12345;
static const float RADAR_RANGE = 600.0f;

static double hash2D(int x, int y, int seed = WORLD_SEED) {
    double h = static_cast<double>(seed ^ (x * 12345) ^ (y * 67890));
    h = std::sin(h) * 43758.5453123;
    return h - std::floor(h);
}

static std::vector<WorldObject> getChunkData(int chunkX, int chunkY) {
    std::vector<WorldObject> objects;

    int density = static_cast<int>(std::floor(hash2D(chunkX, chunkY, 1) * 2.0));
    for (int i = 0; i < density; ++i) {
        float objX = static_cast<float>(
            chunkX * CHUNK_SIZE + hash2D(chunkX, chunkY, i * 10) * CHUNK_SIZE
        );
        float objY = static_cast<float>(
            chunkY * CHUNK_SIZE + hash2D(chunkX, chunkY, i * 20) * CHUNK_SIZE
        );

        double typeRoll = hash2D(chunkX, chunkY, i * 30);
        std::string type = "tree";
        SDL_Color color{46, 204, 113, 255};

        if (typeRoll < 0.3) {
            type = "bush";
            color = {231, 76, 60, 255};
        } else if (typeRoll < 0.4) {
            type = "spring";
            color = {52, 152, 219, 255};
        }

        objects.push_back({
            "obj_" + std::to_string(chunkX) + "_" + std::to_string(chunkY) + "_" + std::to_string(i),
            objX,
            objY,
            type,
            color,
            -1
        });
    }

    if (((std::abs(chunkX) * 7 + std::abs(chunkY) * 13) % 97) == 0 &&
        std::abs(chunkX) < 50 &&
        std::abs(chunkY) < 50) {
        int moaiId = static_cast<int>(std::floor(hash2D(chunkX, chunkY, 999) * 100.0));
        objects.push_back({
            "moai_" + std::to_string(moaiId),
            static_cast<float>(chunkX * CHUNK_SIZE + CHUNK_SIZE / 2.0),
            static_cast<float>(chunkY * CHUNK_SIZE + CHUNK_SIZE / 2.0),
            "moai",
            {127, 140, 141, 255},
            moaiId
        });
    }

    return objects;
}

static SpriteAsset loadSprite(SDL_Renderer* renderer, const std::string& basePath, const std::string& fileName) {
    SpriteAsset asset;
    std::vector<std::string> candidates;
    if (!basePath.empty()) {
        candidates.push_back(basePath + "img/" + fileName);
        candidates.push_back(basePath + fileName);
    }
    candidates.push_back("./img/" + fileName);
    candidates.push_back("img/" + fileName);
    candidates.push_back(fileName);

    SDL_Surface* surf = nullptr;
    std::string loadedFrom;
    for (const auto& path : candidates) {
        surf = loadImageFile(path.c_str());
        if (surf) {
            loadedFrom = path;
            break;
        }
    }

    if (!surf) {
        std::cerr << "[Sprite Fallback] Could not load '" << fileName
                  << "' (" << SDL_GetError() << ") - using fallback shape.\n";
        return asset;
    }

    std::cout << "[Sprite Loaded] " << loadedFrom << " (" << surf->w << "x" << surf->h << ")\n";
    asset.w = static_cast<float>(surf->w);
    asset.h = static_cast<float>(surf->h);
    asset.tex = SDL_CreateTextureFromSurface(renderer, surf);
    if (asset.tex) {
        SDL_SetTextureScaleMode(asset.tex, SDL_SCALEMODE_NEAREST);
    }
    SDL_DestroySurface(surf);
    return asset;
}

static void drawScaledText(SDL_Renderer* renderer, float x, float y, float scale, SDL_Color color, const std::string& text) {
    SDL_SetRenderScale(renderer, scale, scale);
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    SDL_RenderDebugText(renderer, x / scale, y / scale, text.c_str());
    SDL_SetRenderScale(renderer, 1.0f, 1.0f);
}

static void fillCircle(SDL_Renderer* renderer, float cx, float cy, float radius) {
    int r = static_cast<int>(radius);
    for (int dy = -r; dy <= r; ++dy) {
        float dx = std::sqrt(std::max(0.0f, radius * radius - static_cast<float>(dy * dy)));
        SDL_RenderLine(renderer, cx - dx, cy + static_cast<float>(dy), cx + dx, cy + static_cast<float>(dy));
    }
}

static void drawStatBar(SDL_Renderer* renderer, float x, float y, float w, float h, float pct, SDL_Color fill) {
    pct = std::clamp(pct, 0.0f, 100.0f);
    SDL_SetRenderDrawColor(renderer, 51, 51, 51, 255);
    SDL_FRect bg{x, y, w, h};
    SDL_RenderFillRect(renderer, &bg);

    float fillW = (pct / 100.0f) * w;
    SDL_SetRenderDrawColor(renderer, fill.r, fill.g, fill.b, fill.a);
    SDL_FRect fg{x, y, fillW, h};
    SDL_RenderFillRect(renderer, &fg);

    SDL_SetRenderDrawColor(renderer, 110, 110, 110, 255);
    SDL_RenderRect(renderer, &bg);
}

// ---------------------------------------------------------------------------
// Game: everything that used to be a local variable in main() lives here, so
// the per-frame code can be called from a plain while-loop (desktop) or from
// the browser's requestAnimationFrame-driven loop (Emscripten).
// ---------------------------------------------------------------------------
struct Game {
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    int winW = 1280;
    int winH = 800;

    SpriteAsset sprPlayer;
    SpriteAsset sprTree;
    SpriteAsset sprBush;
    SpriteAsset sprSpring;
    SpriteAsset sprMoai;
    SpriteAsset sprGrass;

    Player player;
    std::unordered_set<std::string> harvestedRegistry;
    bool gameOver = false;
    bool isWin = false;
    std::string endReason;

    bool running = true;
    Uint64 lastCounter = 0;
    double perfFreq = 1.0;

    bool init();
    void resetGame();
    void triggerEnd(const std::string& reason, bool win);
    void frame();      // one iteration: events + update + render
    void shutdown();
};

bool Game::init() {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::cerr << "SDL_Init Error: " << SDL_GetError() << "\n";
        return false;
    }

    const char* rawBase = SDL_GetBasePath();
    std::string basePath = rawBase ? std::string(rawBase) : std::string();

    window = SDL_CreateWindow(
        "Easter Island: Mystery of the Moai",
        winW,
        winH,
        SDL_WINDOW_RESIZABLE
    );
    if (!window) {
        std::cerr << "SDL_CreateWindow Error: " << SDL_GetError() << "\n";
        SDL_Quit();
        return false;
    }

    renderer = SDL_CreateRenderer(window, nullptr);
    if (!renderer) {
        std::cerr << "SDL_CreateRenderer Error: " << SDL_GetError() << "\n";
        SDL_DestroyWindow(window);
        SDL_Quit();
        return false;
    }
    SDL_SetRenderVSync(renderer, 1);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

    sprPlayer = loadSprite(renderer, basePath, "explorer.png");
    sprTree   = loadSprite(renderer, basePath, "tree.png");
    sprBush   = loadSprite(renderer, basePath, "blueberries.png");
    sprSpring = loadSprite(renderer, basePath, "pond.png");
    sprMoai   = loadSprite(renderer, basePath, "moai.png");
    sprGrass  = loadSprite(renderer, basePath, "grass.png");

    resetGame();

    running = true;
    lastCounter = SDL_GetPerformanceCounter();
    perfFreq = static_cast<double>(SDL_GetPerformanceFrequency());
    return true;
}

void Game::resetGame() {
    player = Player{};
    harvestedRegistry.clear();
    gameOver = false;
    isWin = false;
    endReason.clear();
}

void Game::triggerEnd(const std::string& reason, bool win) {
    gameOver = true;
    isWin = win;
    endReason = reason;
}

void Game::frame() {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_EVENT_QUIT) {
            running = false;
        } else if (event.type == SDL_EVENT_WINDOW_RESIZED) {
            winW = event.window.data1;
            winH = event.window.data2;
        } else if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
            SDL_Keycode key = event.key.key;
            if (gameOver) {
                if (key == SDLK_RETURN || key == SDLK_SPACE || key == SDLK_R) {
                    resetGame();
                }
            } else {
                if (key == SDLK_R) {
                    player.isResting = !player.isResting;
                } else if (key == SDLK_C) {
                    if (player.wood >= 2 && player.berries >= 3) {
                        player.wood -= 2;
                        player.berries -= 3;
                        player.food = std::min(100.0f, player.food + 35.0f);
                        player.water = std::min(100.0f, player.water + 15.0f);
                    }
                }
            }
        }
    }

    Uint64 nowCounter = SDL_GetPerformanceCounter();
    float dt = static_cast<float>((nowCounter - lastCounter) / perfFreq);
    lastCounter = nowCounter;
    if (dt > 0.1f) dt = 0.1f;

    const bool* keys = SDL_GetKeyboardState(nullptr);
    bool movingInput = false;

    if (!gameOver) {
        if (!player.isResting) {
            if (keys[SDL_SCANCODE_W] || keys[SDL_SCANCODE_UP]) {
                player.y -= player.speed;
                movingInput = true;
            }
            if (keys[SDL_SCANCODE_S] || keys[SDL_SCANCODE_DOWN]) {
                player.y += player.speed;
                movingInput = true;
            }
            if (keys[SDL_SCANCODE_A] || keys[SDL_SCANCODE_LEFT]) {
                player.x -= player.speed;
                player.facingLeft = true;
                movingInput = true;
            }
            if (keys[SDL_SCANCODE_D] || keys[SDL_SCANCODE_RIGHT]) {
                player.x += player.speed;
                player.facingLeft = false;
                movingInput = true;
            }
        }

        if (player.isResting) {
            player.food = std::max(0.0f, player.food - dt * 1.5f);
            player.water = std::max(0.0f, player.water - dt * 2.5f);
            player.rest = std::min(100.0f, player.rest + dt * 8.0f);
        } else {
            player.food = std::max(0.0f, player.food - dt * 0.9f);
            player.water = std::max(0.0f, player.water - dt * 1.6f);
            player.rest = std::max(0.0f, player.rest - dt * 0.8f);
        }

        if (player.food <= 0.0f) triggerEnd("You starved to death.", false);
        else if (player.water <= 0.0f) triggerEnd("You died of dehydration.", false);
        else if (player.rest <= 0.0f) triggerEnd("You collapsed from exhaustion.", false);
    }

    SDL_SetRenderDrawColor(renderer, 17, 17, 17, 255);
    SDL_RenderClear(renderer);

    float camX = static_cast<float>(winW) * 0.5f - player.x;
    float camY = static_cast<float>(winH) * 0.5f - player.y;

    // Grass background
    if (sprGrass.tex && sprGrass.w > 0.0f && sprGrass.h > 0.0f) {
        int firstTileX = static_cast<int>(std::floor(-camX / sprGrass.w)) - 1;
        int lastTileX  = static_cast<int>(std::ceil((winW - camX) / sprGrass.w)) + 1;
        int firstTileY = static_cast<int>(std::floor(-camY / sprGrass.h)) - 1;
        int lastTileY  = static_cast<int>(std::ceil((winH - camY) / sprGrass.h)) + 1;

        for (int ty = firstTileY; ty <= lastTileY; ++ty) {
            for (int tx = firstTileX; tx <= lastTileX; ++tx) {
                SDL_FRect dst{
                    tx * sprGrass.w + camX,
                    ty * sprGrass.h + camY,
                    sprGrass.w,
                    sprGrass.h
                };
                SDL_RenderTexture(renderer, sprGrass.tex, nullptr, &dst);
            }
        }
    } else {
        SDL_SetRenderDrawColor(renderer, 30, 55, 153, 255);
        SDL_FRect bg{0.0f, 0.0f, static_cast<float>(winW), static_cast<float>(winH)};
        SDL_RenderFillRect(renderer, &bg);
    }

    // World objects & collisions
    int startChunkX = static_cast<int>(std::floor(-camX / CHUNK_SIZE));
    int endChunkX   = static_cast<int>(std::ceil((winW - camX) / CHUNK_SIZE));
    int startChunkY = static_cast<int>(std::floor(-camY / CHUNK_SIZE));
    int endChunkY   = static_cast<int>(std::ceil((winH - camY) / CHUNK_SIZE));

    for (int cx = startChunkX - 2; cx <= endChunkX + 2; ++cx) {
        for (int cy = startChunkY - 2; cy <= endChunkY + 2; ++cy) {
            std::vector<WorldObject> objects = getChunkData(cx, cy);

            for (const auto& obj : objects) {
                float dx = player.x - obj.x;
                float dy = player.y - obj.y;
                float dist = std::hypot(dx, dy);

                if (obj.type == "moai") {
                    if (!gameOver && dist < 45.0f &&
                        player.discoveredMoai.find(obj.moaiIndex) == player.discoveredMoai.end()) {
                        player.discoveredMoai.insert(obj.moaiIndex);
                        if (player.discoveredMoai.size() >= 100) {
                            triggerEnd("You successfully uncovered all 100 Moai and solved the mystery!", true);
                        }
                    }
                } else if (!gameOver) {
                    if (harvestedRegistry.find(obj.id) == harvestedRegistry.end() &&
                        dist < player.size + 10.0f) {
                        harvestedRegistry.insert(obj.id);
                        if (obj.type == "tree") player.wood += 1;
                        else if (obj.type == "bush") player.berries += 2;
                        else if (obj.type == "spring") player.water = std::min(100.0f, player.water + 30.0f);
                    }
                }

                if (obj.type != "moai" && harvestedRegistry.find(obj.id) != harvestedRegistry.end()) {
                    continue;
                }

                float screenX = obj.x + camX;
                float screenY = obj.y + camY;
                if (screenX < -60.0f || screenX > winW + 60.0f || screenY < -60.0f || screenY > winH + 60.0f) {
                    continue;
                }

                float w = 20.0f, h = 20.0f;
                SDL_Texture* tex = nullptr;
                if (obj.type == "tree")      { w = 40.0f; h = 40.0f; tex = sprTree.tex; }
                else if (obj.type == "bush") { w = 25.0f; h = 25.0f; tex = sprBush.tex; }
                else if (obj.type == "spring"){ w = 32.0f; h = 32.0f; tex = sprSpring.tex; }
                else if (obj.type == "moai") { w = 30.0f; h = 50.0f; tex = sprMoai.tex; }

                if (tex) {
                    SDL_FRect dst{screenX - w * 0.5f, screenY - h * 0.5f, w, h};
                    SDL_RenderTexture(renderer, tex, nullptr, &dst);
                } else {
                    SDL_SetRenderDrawColor(renderer, obj.fallbackColor.r, obj.fallbackColor.g, obj.fallbackColor.b, 255);
                    if (obj.type == "moai") {
                        SDL_FRect r{screenX - 15.0f, screenY - 25.0f, 30.0f, 50.0f};
                        SDL_RenderFillRect(renderer, &r);
                        drawScaledText(renderer, screenX - 24.0f, screenY - 38.0f, 1.2f, {255, 255, 255, 255},
                                       "Moai #" + std::to_string(obj.moaiIndex));
                    } else {
                        fillCircle(renderer, screenX, screenY, obj.type == "spring" ? 12.0f : 10.0f);
                    }
                }
            }
        }
    }

    // Player rendering (foot origin, flip, bounce & squish)
    float footX = winW * 0.5f;
    float footY = winH * 0.5f + player.size;
    float walkBobY = 0.0f;
    float scaleY = 1.0f;

    if (!player.isResting && movingInput) {
        double sec = static_cast<double>(SDL_GetTicks()) / 1000.0;
        walkBobY = static_cast<float>(std::abs(std::sin(sec * 20.0)) * -4.0);
        scaleY = 1.0f + walkBobY * 0.005f;
    }

    float pW = player.size * 2.0f;
    float pH = player.size * 2.0f * scaleY;

    if (sprPlayer.tex) {
        SDL_FRect dst{
            footX - pW * 0.5f,
            footY - pH + walkBobY,
            pW,
            pH
        };
        SDL_FlipMode flip = player.facingLeft ? SDL_FLIP_NONE : SDL_FLIP_HORIZONTAL;
        SDL_RenderTextureRotated(renderer, sprPlayer.tex, nullptr, &dst, 0.0, nullptr, flip);
    } else {
        if (player.isResting) SDL_SetRenderDrawColor(renderer, 255, 234, 167, 255);
        else SDL_SetRenderDrawColor(renderer, 245, 205, 121, 255);
        fillCircle(renderer, winW * 0.5f, winH * 0.5f + walkBobY, player.size);
    }

    // Find nearest undiscovered Moai across valid Moai chunks (-49..49)
    bool hasTargetMoai = false;
    float targetMoaiX = 0.0f;
    float targetMoaiY = 0.0f;
    float minMoaiDist = 1e30f;

    for (int cx = -49; cx < 50; ++cx) {
        for (int cy = -49; cy < 50; ++cy) {
            if (((std::abs(cx) * 7 + std::abs(cy) * 13) % 97) != 0) {
                continue;
            }
            int moaiId = static_cast<int>(std::floor(hash2D(cx, cy, 999) * 100.0));
            if (player.discoveredMoai.find(moaiId) != player.discoveredMoai.end()) {
                continue;
            }
            float mx = static_cast<float>(cx * CHUNK_SIZE + CHUNK_SIZE / 2.0);
            float my = static_cast<float>(cy * CHUNK_SIZE + CHUNK_SIZE / 2.0);
            float dist = std::hypot(player.x - mx, player.y - my);
            if (dist < minMoaiDist) {
                minMoaiDist = dist;
                targetMoaiX = mx;
                targetMoaiY = my;
                hasTargetMoai = true;
            }
        }
    }

    // Radar arrow & status (always visible when an undiscovered Moai exists)
    std::string radarText = "Radar: All Moai Found";
    SDL_Color radarColor{170, 170, 170, 255};

    if (!gameOver && hasTargetMoai) {
        int meters = static_cast<int>(std::floor(minMoaiDist / 50.0f));
        bool inRange = (minMoaiDist <= RADAR_RANGE);
        radarText = inRange
            ? ("Radar: Signal Detected! (" + std::to_string(meters) + "m)")
            : ("Radar: Tracking Moai (" + std::to_string(meters) + "m)");
        radarColor = inRange ? SDL_Color{85, 239, 196, 255} : SDL_Color{255, 234, 167, 255};

        float angle = std::atan2(targetMoaiY - player.y, targetMoaiX - player.x);
        float arrowX = winW * 0.5f + std::cos(angle) * 45.0f;
        float arrowY = winH * 0.5f + std::sin(angle) * 45.0f;

        SDL_FPoint tip{arrowX + std::cos(angle) * 10.0f, arrowY + std::sin(angle) * 10.0f};
        SDL_FPoint leftWing{
            arrowX + std::cos(angle + 2.4f) * 8.0f,
            arrowY + std::sin(angle + 2.4f) * 8.0f
        };
        SDL_FPoint rightWing{
            arrowX + std::cos(angle - 2.4f) * 8.0f,
            arrowY + std::sin(angle - 2.4f) * 8.0f
        };
        SDL_SetRenderDrawColor(renderer, radarColor.r, radarColor.g, radarColor.b, 255);
        SDL_RenderLine(renderer, tip.x, tip.y, leftWing.x, leftWing.y);
        SDL_RenderLine(renderer, tip.x, tip.y, rightWing.x, rightWing.y);
        SDL_RenderLine(renderer, leftWing.x, leftWing.y, rightWing.x, rightWing.y);
        fillCircle(renderer, arrowX, arrowY, 3.0f);
    }

    // Left HUD Panel (#ui)
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 185);
    SDL_FRect leftPanel{10.0f, 10.0f, 265.0f, 235.0f};
    SDL_RenderFillRect(renderer, &leftPanel);
    SDL_SetRenderDrawColor(renderer, 85, 85, 85, 255);
    SDL_RenderRect(renderer, &leftPanel);

    drawScaledText(renderer, 22.0f, 20.0f, 1.5f, {255, 255, 255, 255},
                   "Food: " + std::to_string(static_cast<int>(player.food)) + "%");
    drawStatBar(renderer, 22.0f, 38.0f, 240.0f, 15.0f, player.food, {255, 118, 117, 255});

    drawScaledText(renderer, 22.0f, 62.0f, 1.5f, {255, 255, 255, 255},
                   "Water: " + std::to_string(static_cast<int>(player.water)) + "%");
    drawStatBar(renderer, 22.0f, 80.0f, 240.0f, 15.0f, player.water, {116, 185, 255, 255});

    drawScaledText(renderer, 22.0f, 104.0f, 1.5f, {255, 255, 255, 255},
                   "Rest: " + std::to_string(static_cast<int>(player.rest)) + "%");
    drawStatBar(renderer, 22.0f, 122.0f, 240.0f, 15.0f, player.rest, {162, 155, 254, 255});

    SDL_SetRenderDrawColor(renderer, 85, 85, 85, 255);
    SDL_RenderLine(renderer, 20.0f, 148.0f, 265.0f, 148.0f);

    drawScaledText(renderer, 22.0f, 158.0f, 1.8f, {255, 234, 167, 255},
                   "Moai Discovered:");
    drawScaledText(renderer, 22.0f, 178.0f, 2.0f, {255, 234, 167, 255},
                   std::to_string(player.discoveredMoai.size()) + " / 100");
    drawScaledText(renderer, 22.0f, 212.0f, 1.3f, radarColor, radarText);

    // Right HUD Panel (#inventory-ui)
    float rightX = static_cast<float>(winW) - 235.0f;
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 185);
    SDL_FRect rightPanel{rightX, 10.0f, 225.0f, 195.0f};
    SDL_RenderFillRect(renderer, &rightPanel);
    SDL_SetRenderDrawColor(renderer, 85, 85, 85, 255);
    SDL_RenderRect(renderer, &rightPanel);

    drawScaledText(renderer, rightX + 14.0f, 22.0f, 1.8f, {255, 255, 255, 255}, "Backpack");
    drawScaledText(renderer, rightX + 14.0f, 52.0f, 1.5f, {255, 255, 255, 255},
                   "Wood:    " + std::to_string(player.wood));
    drawScaledText(renderer, rightX + 14.0f, 76.0f, 1.5f, {255, 255, 255, 255},
                   "Berries: " + std::to_string(player.berries));

    bool canCraft = (player.wood >= 2 && player.berries >= 3);
    SDL_FRect craftBox{rightX + 14.0f, 108.0f, 197.0f, 32.0f};
    SDL_SetRenderDrawColor(renderer, canCraft ? 46 : 60, canCraft ? 160 : 60, canCraft ? 90 : 60, 230);
    SDL_RenderFillRect(renderer, &craftBox);
    SDL_SetRenderDrawColor(renderer, 160, 160, 160, 255);
    SDL_RenderRect(renderer, &craftBox);
    drawScaledText(renderer, rightX + 20.0f, 118.0f, 1.25f, {255, 255, 255, 255},
                   "[C] Craft (2W, 3B)");

    SDL_FRect restBox{rightX + 14.0f, 148.0f, 197.0f, 32.0f};
    SDL_SetRenderDrawColor(renderer, player.isResting ? 255 : 60, player.isResting ? 118 : 60, player.isResting ? 117 : 60, 230);
    SDL_RenderFillRect(renderer, &restBox);
    SDL_SetRenderDrawColor(renderer, 160, 160, 160, 255);
    SDL_RenderRect(renderer, &restBox);
    drawScaledText(renderer, rightX + 20.0f, 158.0f, 1.25f, {255, 255, 255, 255},
                   player.isResting ? "[R] Wake Up" : "[R] Rest / Wake");

    // Bottom-left controls bar (#controls-overlay)
    float ctrlY = static_cast<float>(winH) - 42.0f;
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 165);
    SDL_FRect ctrlBox{10.0f, ctrlY, 540.0f, 32.0f};
    SDL_RenderFillRect(renderer, &ctrlBox);
    drawScaledText(renderer, 20.0f, ctrlY + 10.0f, 1.3f, {235, 235, 235, 255},
                   "Controls: WASD/Arrows Move | Walk over items to harvest | C Craft | R Rest");

    // Game Over / Victory overlay (#game-over-screen)
    if (gameOver) {
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 215);
        SDL_FRect overlay{0.0f, 0.0f, static_cast<float>(winW), static_cast<float>(winH)};
        SDL_RenderFillRect(renderer, &overlay);

        float boxW = std::min(680.0f, static_cast<float>(winW) - 40.0f);
        float boxH = 220.0f;
        float boxX = (static_cast<float>(winW) - boxW) * 0.5f;
        float boxY = (static_cast<float>(winH) - boxH) * 0.5f;

        SDL_SetRenderDrawColor(renderer, 25, 25, 25, 240);
        SDL_FRect modal{boxX, boxY, boxW, boxH};
        SDL_RenderFillRect(renderer, &modal);
        SDL_SetRenderDrawColor(renderer, isWin ? 46 : 231, isWin ? 204 : 76, isWin ? 113 : 60, 255);
        SDL_RenderRect(renderer, &modal);

        drawScaledText(
            renderer,
            boxX + 30.0f,
            boxY + 26.0f,
            3.5f,
            isWin ? SDL_Color{46, 204, 113, 255} : SDL_Color{231, 76, 60, 255},
            isWin ? "VICTORY!" : "GAME OVER"
        );
        drawScaledText(renderer, boxX + 30.0f, boxY + 86.0f, 1.6f, {255, 255, 255, 255}, endReason);

        SDL_FRect retryBtn{boxX + 30.0f, boxY + 140.0f, 250.0f, 44.0f};
        SDL_SetRenderDrawColor(renderer, isWin ? 46 : 231, isWin ? 204 : 76, isWin ? 113 : 60, 255);
        SDL_RenderFillRect(renderer, &retryBtn);
        drawScaledText(renderer, boxX + 44.0f, boxY + 154.0f, 1.5f, {255, 255, 255, 255},
                       isWin ? "[Enter/R] Play Again" : "[Enter/R] Try Again");
    }

    SDL_RenderPresent(renderer);
}

void Game::shutdown() {
    auto destroySprite = [](SpriteAsset& s) {
        if (s.tex) SDL_DestroyTexture(s.tex);
        s.tex = nullptr;
    };
    destroySprite(sprPlayer);
    destroySprite(sprTree);
    destroySprite(sprBush);
    destroySprite(sprSpring);
    destroySprite(sprMoai);
    destroySprite(sprGrass);

    if (renderer) SDL_DestroyRenderer(renderer);
    if (window) SDL_DestroyWindow(window);
    renderer = nullptr;
    window = nullptr;
    SDL_Quit();
}

#ifdef __EMSCRIPTEN__
// Called by the browser once per animation frame.
static void emscriptenFrame(void* arg) {
    Game* g = static_cast<Game*>(arg);
    g->frame();
    if (!g->running) {
        g->shutdown();
        emscripten_cancel_main_loop();
    }
}
#endif

int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;

    // static so it stays alive after main() "returns" into the browser loop
    static Game game;
    if (!game.init()) {
        return 1;
    }

#ifdef __EMSCRIPTEN__
    // fps = 0 -> use requestAnimationFrame; 1 -> don't return from main().
    emscripten_set_main_loop_arg(emscriptenFrame, &game, 0, 1);
#else
    while (game.running) {
        game.frame();
    }
    game.shutdown();
#endif
    return 0;
}
