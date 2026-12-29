#include "SaveLoad.h"

#include <cassert>
#include <unordered_map>
#include <string>
#include <string_view>
#include <memory>
#include <utility>
#include <vector>

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/PartyPlacement.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Resources/LOD.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Localization.h"
#include "Engine/Objects/NPC.h"
#include "Engine/Party.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Timer.h"
#include "Engine/TurnEngine/TurnEngine.h"

#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Renderer/Renderer.h"

#include "Engine/Objects/SpriteObject.h"

#include "Engine/Snapshots/CompositeSnapshots.h"

#include "Engine/Spells/CastSpellInfo.h"

#include "GUI/GUIMessageQueue.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UIStatusBar.h"

#include "Io/Mouse.h"

#include "Media/Audio/AudioPlayer.h"

#include "Library/Snapshots/SnapshotSerialization.h"
#include "Library/Image/Pcx.h"
#include "Library/Logger/Logger.h"
#include "Library/Lod/LodReader.h"
#include "Library/LodFormats/LodFormats.h"
#include "Utility/String/Ascii.h"

std::unordered_map<std::string, Blob> pMapDeltas;

void loadGame(std::string_view fileName) {
    std::string path = fmt::format("saves/{}", fileName);
    if (!ufs->exists(path)) {
        pAudioPlayer->playUISound(SOUND_error);
        MM_WARNING("loadGame: '{}' doesn't exist", fileName);
        return;
    }
    engine->_lastLoadedSaveFileName = fileName;

    // What's left was meant for the old game.
    engine->_messageQueue->clearAll();
    CastSpellInfoHelpers::clearSpellQueue();

    // TODO(captainurist): remained from Party::Reset, doesn't really belong here (or in Party::Reset).
    current_character_screen_window = WINDOW_CHARACTER_STATS;
    if (pParty->bTurnBasedModeOn) {
        pTurnEngine->End(false);
        pParty->bTurnBasedModeOn = false;
    }
    mouse->pickedItemOffset = {}; // A save doesn't say where the held item is grabbed.

    // Blob::copy below detaches from the underlying file so subsequent saves to the same path are not blocked.
    SaveGame state;
    deserialize(Blob::copy(ufs->read(path)), &state, tags::via<SaveGame_MM7>);

    // Move loaded state to global variables.
    *pParty = std::move(state.party);
    *gameTimer = std::move(state.eventTimer);
    *pActiveOverlayList = std::move(state.overlays);
    pNPCStats->pNPCData = std::move(state.npcData);
    pNPCStats->pGroups = std::move(state.npcGroups);
    pMapDeltas = std::move(state.mapDeltas);

    // Patch up the game timer.
    gameTimer->setPaused(true); // We're loading the game now => game timer is paused.
    gameTimer->setTurnBased(false);

    // We always start in realtime after loading a game.
    pParty->bTurnBasedModeOn = false;

    // Vanilla MM7's evil temples and Reanimate could make a Lich a zombie. Only the temples swapped in a zombie face,
    // 23 or 24, and they kept the Lich face in uPrevFace.
    for (Character &character : pParty->pCharacters) {
        if (character.classType == CLASS_LICH && character.IsZombie()) {
            character.conditions.reset(CONDITION_ZOMBIE);
            if (character.uCurrentFace == 23 || character.uCurrentFace == 24) {
                character.uCurrentFace = character.uPrevFace;
                character.uVoiceID = character.uPrevVoiceID;
            }
        }
    }

    pParty->setActiveCharacterIndex(-1);
    pParty->setActiveToFirstCanAct();

/*
    for (int i = 0; i < 4; ++i) {
        if (pParty->pCharacters[i].uQuickSpell) {
            AA1058_PartyQuickSpellSound[i].AddPartySpellSound(
                pParty->pCharacters[i].uQuickSpell, i + 1);
        }

        for (int j = 0; j < 2; ++j) {
            int uEquipIdx = pParty->pCharacters[i].pEquipment[j];
            if (uEquipIdx) {
                int pItemID = pParty->pCharacters[i]
                                  .pInventoryItemList[uEquipIdx - 1]
                                  .uItemID;
                if (pItemTable->pItems[pItemID].uEquipType == ITEM_TYPE_WAND &&
                    pItemID) {
                    assert(false); // looks like offset in player's inventory
                                   // and wand_lut much like case in 0042ECB5
                    stru_A750F8[i].AddPartySpellSound(
                        wand_spell_ids[pItemID], i + 9);
                }
            }
        }
    }
*/
    current_screen_type = SCREEN_GAME;

    SetUserInterface(pParty->alignment);

    if (!pGames_LOD->exists(state.header.locationName))
        MM_ERROR("Unable to find: {}!", state.header.locationName);

    // TODO(captainurist): the start point is a placeholder, the save carries the party's position and the loaders
    //                     skip placement when loading. MapDestination has no way to say that.
    engine->_pendingTransition = MapDestination(pMapTable->GetMapInfo(state.header.locationName), MAP_START_POINT_PARTY);

    engineFlags |= ENGINE_LOADING_SAVEGAME | ENGINE_SKIP_NEXT_WORLD_UPDATE;

    // pAudioPlayer->SetMusicVolume(engine->config->music_level);
    // pAudioPlayer->SetMasterVolume(engine->config->sound_level);

    // TODO: disable flashing for all books until we save state to savegame file
    bFlashQuestBook = false;
    bFlashAutonotesBook = false;
    bFlashHistoryBook = false;
}

static MapId activeLoadedMapId() {
    return engine->resources()->isMm6() ? engine->_mm6MapId : engine->_currentLoadedMapId;
}

static std::string deltaFileNameForMap(std::string_view mapFileName) {
    std::string deltaName = ascii::toLower(mapFileName);
    size_t pos = deltaName.find_last_of('.');
    if (pos != std::string::npos && pos + 1 < deltaName.size())
        deltaName[pos + 1] = 'd';
    return deltaName;
}

void saveCurrentMapDelta() {
    MapId mapId = activeLoadedMapId();
    if (mapId == MAP_INVALID || uCurrentlyLoadedLevelType == LEVEL_NULL)
        return;

    std::string currentMapName = pMapTable->pInfos[mapId].fileName;
    if (currentMapName.empty())
        return;

    if (uCurrentlyLoadedLevelType == LEVEL_INDOOR) {
        pIndoor->lastVisitTime = pParty->GetPlayingTime();
    } else {
        pOutdoor->lastVisitTime = pParty->GetPlayingTime();
    }
    CompactLayingItemsList();

    Blob uncompressed;
    if (uCurrentlyLoadedLevelType == LEVEL_INDOOR) {
        serialize(*pIndoor, &uncompressed, tags::via<IndoorDelta_MM7>);
    } else {
        assert(uCurrentlyLoadedLevelType == LEVEL_OUTDOOR);
        serialize(*pOutdoor, &uncompressed, tags::via<OutdoorDelta_MM7>);
    }

    pMapDeltas[deltaFileNameForMap(currentMapName)] = lod::encodeCompressedDataMm7(uncompressed);
}

bool loadMm6Game(std::string_view fileName, std::string *outMapName, bool *outRestorePartyPosition) {
    *outRestorePartyPosition = false;
    std::string path = fmt::format("saves/{}", fileName);
    if (!ufs->exists(path)) {
        pAudioPlayer->playUISound(SOUND_error);
        MM_WARNING("loadMm6Game: '{}' doesn't exist", fileName);
        return false;
    }

    Blob raw = Blob::copy(ufs->read(path));
    engine->_lastLoadedSaveFileName = fileName;
    engine->_messageQueue->clearAll();
    CastSpellInfoHelpers::clearSpellQueue();
    current_character_screen_window = WINDOW_CHARACTER_STATS;
    mouse->pickedItemOffset = {};

    try {
        LodReader reader(Blob::share(raw), LOD_ALLOW_DUPLICATES);
        if (reader.exists("npcgroup.bin")) {
            // OpenEnroth-created MM6 save (SaveGame_MM7 container format).
            SaveGame state;
            deserialize(raw, &state, tags::via<SaveGame_MM7>);

            *pParty = std::move(state.party);
            *gameTimer = std::move(state.eventTimer);
            *pActiveOverlayList = std::move(state.overlays);
            pNPCStats->pNPCData = std::move(state.npcData);
            pNPCStats->pGroups = std::move(state.npcGroups);
            pMapDeltas = std::move(state.mapDeltas);
            setNPCNamesOnLoad();

            gameTimer->setPaused(true);
            gameTimer->setTurnBased(false);
            pParty->bTurnBasedModeOn = false;
            pParty->setActiveCharacterIndex(-1);
            pParty->setActiveToFirstCanAct();

            if (!state.header.locationName.empty()) {
                size_t dot = state.header.locationName.rfind('.');
                *outMapName = dot == std::string::npos ? state.header.locationName : state.header.locationName.substr(0, dot);
            }
            *outRestorePartyPosition = true;
            MM_INFO("Loaded OpenEnroth MM6 save '{}': map '{}', {} map deltas.", fileName, *outMapName, pMapDeltas.size());
            return true;
        }
    } catch (const std::exception &e) {
        MM_WARNING("loadMm6Game: full deserialize failed for '{}', falling back to header: {}", fileName, e.what());
    }

    // Vanilla / GrayFace MM6 save: restore map name and playing time from header.bin.
    try {
        SaveGameLite save;
        deserialize(raw, &save, tags::via<SaveGameLite_MM7>);
        if (!save.header.locationName.empty()) {
            size_t dot = save.header.locationName.rfind('.');
            *outMapName = dot == std::string::npos ? save.header.locationName : save.header.locationName.substr(0, dot);
        }
        pMapDeltas.clear();
        pParty->GetPlayingTime() = save.header.playingTime;
        CivilTime civil = save.header.playingTime.toCivilTime();
        pParty->uCurrentTimeSecond = civil.second;
        pParty->uCurrentMinute = civil.minute;
        pParty->uCurrentHour = civil.hour;
        pParty->uCurrentMonthWeek = civil.week - 1;
        pParty->uCurrentDayOfMonth = civil.day - 1;
        pParty->uCurrentMonth = civil.month - 1;
        pParty->uCurrentYear = civil.year;
        MM_INFO("Loaded vanilla MM6 save header '{}': map '{}'.", fileName, *outMapName);
        return true;
    } catch (const std::exception &e) {
        MM_WARNING("loadMm6Game: failed to read '{}': {}", fileName, e.what());
        return false;
    }
}

std::pair<SaveGameHeader, Blob> createSaveData(bool resetWorld, std::string_view title) {
    bool isMm6 = engine->resources()->isMm6();
    MapId mapId = activeLoadedMapId();
    std::string currentMapName = mapId != MAP_INVALID ? pMapTable->pInfos[mapId].fileName : "oute3.odm";

    // Populate SaveGameState from global variables.
    SaveGame state;
    state.header.name = title;
    state.header.locationName = currentMapName;
    state.header.playingTime = pParty->GetPlayingTime();
    state.party = *pParty;
    state.eventTimer = *gameTimer;
    state.overlays = *pActiveOverlayList;
    state.npcData = pNPCStats->pNPCData;
    state.npcGroups = pNPCStats->pGroups;

    // Populate map deltas.
    if (resetWorld) {
        if (!isMm6) {
            // New game - copy ddm & dlv files from games.lod.
            for (const std::string &name : pGames_LOD->ls())
                if (name.ends_with(".ddm") || name.ends_with(".dlv"))
                    state.mapDeltas[name] = pGames_LOD->read(name);
        }
    } else {
        // Location change / manual save - copy from current save & serialize current location delta.
        saveCurrentMapDelta();
        for (const auto &[key, value] : pMapDeltas)
            state.mapDeltas[key] = Blob::share(value);
    }

    // Capture thumbnail.
    state.thumbnail = pcx::encode(render->MakeViewportScreenshot(150, 112));

    Blob blob;
    serialize(state, &blob, tags::via<SaveGame_MM7>);

    // Update pMapDeltas global with new state.
    pMapDeltas = std::move(state.mapDeltas);

    return {state.header, std::move(blob)};
}

SaveGameHeader saveGame(bool isAutoSave, bool resetWorld, std::string_view path, std::string_view title) {
    bool isMm6 = engine->resources()->isMm6();
    assert(isAutoSave || !title.empty());
    assert(isMm6 || engine->_currentLoadedMapId != MAP_ARENA || isAutoSave); // No manual saves in Arena.

    if (!isMm6 && engine->_currentLoadedMapId == MAP_ARENA)
        return {};

    auto [header, blob] = createSaveData(resetWorld, title);

    try {
        ufs->write(path, blob);
    } catch (const std::exception &e) {
        if (isAutoSave) {
            MM_WARNING("saveGame: failed to write autosave: {}", e.what());
            return {};
        }
        throw;
    }

    return header;
}

static std::string_view saveFileExtension() {
    return engine->resources()->isMm6() ? "mm6" : "mm7";
}

static std::string_view currentAutosaveFileName() {
    return engine->resources()->isMm6() ? "autosave.mm6" : autosaveFileName;
}

void autoSave() {
    saveGame(true, false, fmt::format("saves/{}", currentAutosaveFileName()), localization->str(LSTR_AUTOSAVE));
}

void doSavegame(std::string fileName, std::string_view title) {
    assert(engine->resources()->isMm6() || engine->_currentLoadedMapId != MAP_ARENA); // Not Arena.

    if (fileName.empty()) {
        for (int i = 0;; i++) { // New save, pick the first free numbered name.
            fileName = fmt::format("save{:03}.{}", i, saveFileExtension());
            if (!ufs->exists(fmt::format("saves/{}", fileName)))
                break;
        }
    }

    saveGame(false, false, fmt::format("saves/{}", fileName), title);
    engine->_lastLoadedSaveFileName = fileName;

    GUI_UpdateWindows();
    pGUIWindow_CurrentMenu = nullptr;
    current_screen_type = SCREEN_GAME;

    gameTimer->setPaused(false);
    engine->_statusBar->setEvent(LSTR_GAME_SAVED);
}

void saveNewGame() {
    engine->_currentLoadedMapId = MAP_EMERALD_ISLAND;
    engine->_lastLoadedSaveFileName.clear(); // Otherwise the save menu would pre-select a save from a previous playthrough.
    pParty->pos.x = 12552;
    pParty->pos.y = 800;
    pParty->pos.z = 193;

    pParty->uFallStartZ = 193;

    pParty->_viewPitch = 0;
    pParty->_viewYaw = 512;

    saveGame(true, true, fmt::format("saves/{}", currentAutosaveFileName()), localization->str(LSTR_AUTOSAVE));
}

void quickSaveGame() {
    assert(engine->resources()->isMm6() || engine->_currentLoadedMapId != MAP_ARENA); // Not Arena.

    engine->config->gameplay.QuickSavesCount.cycleIncrement();
    saveGame(false, false, fmt::format("saves/{}", getCurrentQuickSave()), localization->str(LSTR_QUICKSAVE));
    engine->_statusBar->setEvent(LSTR_GAME_SAVED);
    pAudioPlayer->playUISound(SOUND_StartMainChoice02);
}

void quickLoadGame() {
    std::string fileName = getCurrentQuickSave();

    if (ufs->exists(fmt::format("saves/{}", fileName))) {
        if (engine->resources()->isMm6()) {
            engine->_pendingLoadFileName = fileName;
        } else {
            loadGame(fileName);
        }
        uGameState = GAME_STATE_LOADING_GAME;
        pAudioPlayer->playUISound(SOUND_StartMainChoice02);
    } else {
        MM_ERROR("QuickLoadGame:: No quick save could be found!");
        pAudioPlayer->playUISound(SOUND_error);
    }
}

std::string getCurrentQuickSave() {
    return fmt::format("{}{}.{}", quickSaveFileNamePrefix, engine->config->gameplay.QuickSavesCount.value(), saveFileExtension());
}
