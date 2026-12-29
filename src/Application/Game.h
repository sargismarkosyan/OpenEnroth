#pragma once

#include <memory>
#include <string>
#include <string_view>

#include "Io/KeyboardInputHandler.h"
#include "Io/Mouse.h"

using Io::Mouse;

class Engine;
struct DecalBuilder;
class PlatformApplication;
class Platform;
class Menu;

class Game {
 public:
    Game(PlatformApplication *application, std::shared_ptr<GameConfig> config);
    ~Game();

    int run();

    /**
     * Starts an MM6 game with the default party, without the main menu.
     *
     * @param mapName                   Map to start at, without the extension, e.g. "oute3".
     * @param exitAfterStart            Whether to save a screenshot and return as soon as the map is on the screen.
     */
    void runMm6Map(const std::string &mapName, bool exitAfterStart);

 private:
    bool loop();
    void processQueuedMessages();
    void passWeekAfterPartyDeath();
    void gameLoop();
    void mm6GameLoop(std::string mapName = "oute3", bool exitAfterStart = false);
    void processMm6Messages();
    void onPressSpace();

 private:
    PlatformApplication *_application = nullptr;
    std::shared_ptr<GameConfig> _config;
    std::unique_ptr<Menu> _menu;
    DecalBuilder *_decalBuilder = nullptr;
};

extern std::unique_ptr<GraphicsImage> gamma_preview_image; // 506E40
