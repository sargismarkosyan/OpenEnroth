#include "CrashReport.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ranges>
#include <string>
#include <vector>

#include <magic_enum.hpp> // NOLINT: not a C system header.

#include "Engine/Engine.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"

#include "GUI/GUIWindow.h"

#include "Library/BuildInfo/BuildInfo.h"
#include "Library/FileSystem/Interface/FileSystem.h"

#include "Utility/String/Format.h"
#include "Utility/String/Split.h"

static constexpr size_t RECENT_LOG_LINES = 100;

static std::string recentLog() {
    if (!ufs->exists("logs"))
        return {};
    std::vector<DirectoryEntry> entries = ufs->ls("logs");
    if (entries.empty())
        return {};

    std::string log(ufs->read(Path("logs") / std::ranges::max(entries).name).str());
    size_t pos = log.size();
    for (size_t i = 0; i <= RECENT_LOG_LINES && pos != std::string::npos && pos > 0; i++)
        pos = log.rfind('\n', pos - 1);
    return pos == std::string::npos || pos == 0 ? log : log.substr(pos + 1);
}

/**
 * @param trace                         Stack trace.
 * @return                              Function that crashed, without the system libraries it called. Can be empty.
 */
static std::string_view crashPlace(std::string_view trace) {
    for (std::string_view line : split(trace).by('\n')) {
        size_t start = line.find(" in ");
        if (line.starts_with('#') && start != std::string_view::npos && !line.contains(" at /usr/lib/"))
            return line.substr(start + 1, line.rfind(" at ") - start - 1);
    }
    return {};
}

static std::string gameState() {
    if (!engine || !pParty)
        return "Not in a game.\n";

    std::string result;
    MapId mapId = engine->_mm6MapId != MAP_INVALID ? engine->_mm6MapId : engine->_currentLoadedMapId;
    if (pMapTable && mapId != MAP_INVALID)
        result += fmt::format("Map: {}\n", pMapTable->pInfos[mapId].fileName);
    result += fmt::format("Game state: {}\n", magic_enum::enum_name(uGameState));
    result += fmt::format("Screen: {}, menu: {}\n", magic_enum::enum_name(current_screen_type), magic_enum::enum_name(sCurrentMenuID));
    result += fmt::format("Position: {} {} {}, yaw {}, pitch {}\n", pParty->pos.x, pParty->pos.y, pParty->pos.z, pParty->_viewYaw, pParty->_viewPitch);
    result += fmt::format("Turn-based: {}, gold: {}, food: {}\n", pParty->bTurnBasedModeOn, pParty->GetGold(), pParty->GetFood());
    for (const Character &character : pParty->pCharacters)
        result += fmt::format("Character: {}, level {}, health {}, mana {}, condition {}\n", magic_enum::enum_name(character.classType),
                              character.uLevel, character.health, character.mana, magic_enum::enum_name(character.GetMajorConditionIdx()));
    return result;
}

void writeCrashReport(std::string_view reason, std::string_view trace) {
    if (!ufs)
        return;

    try {
        auto time = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
        std::string name = fmt::format("crash_{:%Y_%m_%d_%H_%M_%S}.txt", time);
        std::string report = fmt::format("Reason: {}\nTime: {:%Y-%m-%d %H:%M:%S} UTC\nRevision: {}, built on {}\n\n{}\n\nRecent log:\n{}\n",
                                         reason, time, gitRevision(), buildTime(), trace, recentLog());
        ufs->write(Path("crashes") / name, Blob::fromString(report));

        std::string_view place = crashPlace(trace);
        std::string list = ufs->exists("crashes/crashes.md") ? std::string(ufs->read("crashes/crashes.md").str()) : "# Crashes\n\n";
        list += fmt::format("- [ ] {:%Y-%m-%d %H:%M:%S} UTC, {}{}{} [{}]({})\n", time, reason, place.empty() ? "" : " ", place, name, name);
        ufs->write("crashes/crashes.md", Blob::fromString(list));

        // The game's data can be broken after a crash, and reading it can crash again. So it comes last.
        ufs->write(Path("crashes") / name, Blob::fromString(report + "\nGame:\n" + gameState()));
        fmt::println(stderr, "Crash report: {}", ufs->displayPath(Path("crashes") / name));
    } catch (const std::exception &e) {
        fmt::println(stderr, "Could not write the crash report: {}", e.what());
    }
}
