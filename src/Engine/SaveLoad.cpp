#include "SaveLoad.h"

#include <cassert>
#include <unordered_map>
#include <string>
#include <string_view>
#include <algorithm>
#include <optional>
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
#include "Utility/Streams/BlobInputStream.h"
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
    if (pParty->canActCount())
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

/**
 * Loads the party, the people and the visited maps from a save of the original MM6.
 *
 * @param reader                        Save to read.
 * @return                              Reputation of the party.
 * @throws Exception                    If the save is damaged.
 */
static int loadOriginalMm6Party(const LodReader &reader) {
    auto original = std::make_unique<Party_MM6>();
    deserialize(reader.read("party.bin"), original.get());
    std::array<NPCData_MM6, 400> people;
    deserialize(reader.read("npcdata.bin"), &people);

    std::vector<std::string> maps; // Beacons store the index of a map in games.lod.
    for (const std::string &name : pGames_LOD->ls())
        if (name.ends_with(".blv") || name.ends_with(".odm"))
            maps.push_back(name);
    std::ranges::sort(maps);

    auto converted = std::make_unique<Party_MM7>();
    reconstruct(*original, converted.get());
    for (Character_MM7 &character : converted->characters)
        for (LloydBeacon_MM7 &beacon : character.installedBeacons)
            if (beacon.beaconTime != 0)
                beacon.mapIndexInGamesLod = std::to_underlying(pMapTable->GetMapInfo(maps.at(beacon.mapIndexInGamesLod)));
    reconstruct(*converted, pParty);

    for (int i = 0; i < pParty->pCharacters.size(); i++) {
        for (int j = 0; j < pParty->pCharacters[i].vBeacons.size(); j++) {
            if (!pParty->pCharacters[i].vBeacons[j])
                continue;
            std::string picture = fmt::format("lloyd{}{}.pcx", i + 1, j + 1);
            pParty->pCharacters[i].vBeacons[j]->image = GraphicsImage::Create(
                reader.exists(picture) ? pcx::decode(reader.read(picture)) : RgbaImage::solid(colorTable.Black, 92, 68));
        }
    }

    pNPCStats->pNPCData = pNPCStats->pOriginalNPCData;
    for (size_t i = 1; i < std::min<size_t>(people.size(), pNPCStats->uNumNewNPCs); i++) {
        NPCData_MM7 person;
        reconstruct(people[i], &person);
        reconstruct(person, &pNPCStats->pNPCData[i]);
        pNPCStats->pNPCData[i].name = pNPCStats->pNPCUnicNames[i];
    }

    for (size_t i = 0; i < pParty->pHirelings.size(); i++) {
        NPCData &hireling = pParty->pHirelings[i];
        if (hireling.name.empty())
            continue;
        // Saves have no names, only their addresses in the memory of the original.
        auto pos = std::ranges::find(people, original->hirelings[i].name.value, [] (const NPCData_MM6 &person) { return person.name.value; });
        bool isKnown = pos != people.end() && pos - people.begin() < pNPCStats->uNumNewNPCs;
        hireling.name = isKnown ? pNPCStats->pNPCUnicNames[pos - people.begin()] : pNPCStats->randomPersonMm6(hireling.sex).name;
    }
    pParty->pHireling1Name = pParty->pHirelings[0].name;
    pParty->pHireling2Name = pParty->pHirelings[1].name;
    pMapDeltas.clear();
    for (const std::string &name : reader.ls()) {
        if (!name.ends_with(".ddm") && !name.ends_with(".dlv"))
            continue;
        Blob delta = reader.read(name);
        int32_t respawnCount = 0;
        BlobInputStream stream(lod::decodeMaybeCompressed(delta));
        deserialize(stream, &respawnCount);
        if (respawnCount != 0) // The save has all maps, this is 0 for the ones that the party never entered.
            pMapDeltas[fmt::format("{}{}", originalMapDeltaPrefix, name)] = std::move(delta);
    }
    return original->reputation;
}

bool loadMm6Game(std::string_view fileName, std::string *outMapName, std::optional<int> *outReputation) {
    try {
        Blob raw = Blob::copy(ufs->read(fmt::format("saves/{}", fileName)));
        LodReader reader(Blob::share(raw), LOD_ALLOW_DUPLICATES);
        SaveGameHeader header;

        if (reader.exists("npcgroup.bin")) { // Only our saves have it.
            SaveGame state;
            deserialize(raw, &state, tags::via<SaveGame_MM7>);

            header = state.header;
            *pParty = std::move(state.party);
            *gameTimer = std::move(state.eventTimer);
            *pActiveOverlayList = std::move(state.overlays);
            pNPCStats->pNPCData = std::move(state.npcData);
            pNPCStats->pGroups = std::move(state.npcGroups);
            pMapDeltas = std::move(state.mapDeltas);
            setNPCNamesOnLoad();
            *outReputation = std::nullopt;
        } else {
            SaveGameLite state;
            deserialize(raw, &state, tags::via<SaveGameLite_MM7>);

            header = state.header;
            *outReputation = loadOriginalMm6Party(reader);
            *pActiveOverlayList = ActiveOverlayList();
        }

        if (!header.locationName.empty()) // Empty in saves of early MM6 mode builds.
            *outMapName = header.locationName.substr(0, header.locationName.rfind('.'));
    } catch (const std::exception &e) {
        pAudioPlayer->playUISound(SOUND_error);
        MM_WARNING("Can't load '{}': {}", fileName, e.what());
        return false;
    }

    engine->_lastLoadedSaveFileName = fileName;
    engine->_messageQueue->clearAll();
    CastSpellInfoHelpers::clearSpellQueue();
    current_character_screen_window = WINDOW_CHARACTER_STATS;
    mouse->pickedItemOffset = {};
    gameTimer->setPaused(true);
    gameTimer->setTurnBased(false);
    pParty->bTurnBasedModeOn = false;
    pParty->setActiveCharacterIndex(-1);
    if (pParty->canActCount())
        pParty->setActiveToFirstCanAct();
    MM_INFO("Loaded '{}': map '{}', {} map deltas.", fileName, *outMapName, pMapDeltas.size());
    return true;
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
    assert(!isInArena() || isAutoSave); // No manual saves in Arena.

    if (isInArena())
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
    assert(!isInArena()); // Not Arena.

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

bool isInArena() {
    return engine->resources()->isMm6() ? engine->_mm6MapId == MapId(52) : engine->_currentLoadedMapId == MAP_ARENA;
}

void quickSaveGame() {
    assert(!isInArena()); // Not Arena.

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
