#pragma once

#include <optional>
#include <string>

#include "Library/Logger/LogEnums.h"

#include "Utility/System/Path.h"

struct GameStarterOptions {
    Path dataPath; // Path to game data.
    Path userPath; // Path to user data.
    std::optional<LogLevel> logLevel; // Override log level.
    bool mm6 = false; // Run in MM6 mode (full UI / technical screens).
    std::string mm6Map; // Name of the MM6 outdoor map to walk around in, e.g. "oute3". Empty means normal game.
    bool ramFsUserData = false; // Use in-memory file system for user data, don't read/write config & saves
                                // from/to disk. This also means that default config will be used.
    bool headless = false; // Run in headless mode.
    bool tracingRng = false; // Use tracing random engine?
    bool quickStart = false; // Skip whatever slow initialization that we have, including additional asset generation.
    bool exitAfterStart = false; // Leave through the main menu as soon as the game is up.
};
