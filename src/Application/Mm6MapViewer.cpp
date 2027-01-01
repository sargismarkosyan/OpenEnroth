#include "Mm6MapViewer.h"

#include <algorithm>
#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Engine/Engine.h"
#include "Engine/AssetsManager.h"
#include "Engine/EngineGlobals.h"
#include "Engine/AttackList.h"
#include "Engine/Party.h"
#include "Engine/PartyPlacement.h"
#include "Engine/SaveLoad.h"
#include "Engine/Timer.h"
#include "Engine/mm7_data.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Lighting.h"
#include "Engine/Graphics/LightsStack.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/ParticleEngine.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/Graphics/Weather.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/SpawnPoint.h"
#include "Engine/Spells/CastSpellInfo.h"
#include "Engine/TurnEngine/TurnEngine.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Objects/MonsterEnumFunctions.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Random/Random.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Tables/DecorationTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/MonsterTable.h"
#include "Engine/Tables/TextureFrameTable.h"

#include "GUI/GUIProgressBar.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/Books/PortalBooksMm6.h"
#include "GUI/UI/UIHouses.h"

#include "Library/Color/ColorTable.h"
#include "Library/LodFormats/LodFormats.h"
#include "Library/Logger/Logger.h"
#include "Library/Snapshots/CommonSnapshots.h"

#include "Media/Audio/AudioPlayer.h"

#include "Utility/Exception.h"
#include "Utility/Streams/BlobInputStream.h"
#include "Utility/String/Ascii.h"
#include "Utility/String/Format.h"

/**
 * @return                              Number of the current day, counted from the start of the game. The first day is 1.
 */
static int daysPlayed() {
    return pParty->GetPlayingTime().toDays() + 1;
}

/**
 * Frees the artifacts in chests that the party never opened, before the map is filled again.
 *
 * @param chests                        Chests of the map as the party left it.
 */
static void refundUnopenedChests(const std::vector<Chest_MM7> &chests) {
    for (size_t i = 0; i < chests.size(); i++) {
        Chest chest;
        reconstruct(chests[i], &chest, tags::context<int>(i));
        chest.refundArtifacts();
    }
}

static void refundUnopenedChests(const std::vector<Chest_MM6> &chests) {
    for (const Chest_MM6 &src : chests) {
        Chest chest;
        reconstruct(src, &chest);
        chest.refundArtifacts();
    }
}

/**
 * @param lastRespawnDay                Day when the map was filled the last time.
 * @return                              Whether monsters, chests and items of the current map have to come back.
 */
static bool isRefillDue(int lastRespawnDay) {
    return daysPlayed() - lastRespawnDay >= static_cast<int>(engine->currentMapData()->respawnIntervalDays);
}

Mm6MapViewer::Mm6MapViewer(std::string_view mapName) : _mapName(mapName) {}

void Mm6MapViewer::load(bool restorePartyPosition, std::optional<int> reputation) {
    // GrayFace's patch keeps its map fixes in files like "00 patch.games.lod", later files win.
    std::vector<std::string> lodNames;
    for (const DirectoryEntry &entry : dfs->ls("data"))
        if (entry.name.ends_with(".games.lod"))
            lodNames.push_back(entry.name);
    std::ranges::sort(lodNames, std::greater());
    lodNames.push_back("games.lod");
    for (const std::string &name : lodNames)
        _lods.emplace_back(dfs->read(fmt::format("data/{}", name)));

    if (!restorePartyPosition)
        pParty->uCurrentHour = 9;
    pGameLoadingUI_ProgressBar->Initialize(GUIProgressBar::TYPE_Fullscreen);
    loadMap({}, reputation, restorePartyPosition);
}

void Mm6MapViewer::update() {
    if (uGameState == GAME_STATE_CHANGE_LOCATION) {
        changeMap();
        return;
    }
    if (gameTimer->isTurnBased() && !pParty->bTurnBasedModeOn)
        gameTimer->setTurnBased(false);
    if (gameTimer->isPaused()) // A target is being picked.
        return;

    engine->particle_engine->UpdateParticles();
    onTimer();
    if (gameTimer->isTurnBased()) {
        maybeWakeSoloSurvivor();
        updatePartyDeathState();
    } else {
        _494035_timed_effects__water_walking_damage__etc(gameTimer->dt());
    }
    Actor::UpdateActorAI();
    UpdateObjects();
    if (uCurrentlyLoadedLevelType == LEVEL_INDOOR) {
        BLV_UpdateUserInputAndOther();
    } else {
        ODM_UpdateUserInputAndOther();
    }
    checkDecorationEvents();
    evaluateAoeDamage();
    if (uGameState == GAME_STATE_CHANGE_LOCATION)
        changeMap();
    pAudioPlayer->UpdateSounds();
}

void Mm6MapViewer::changeMap() {
    if (isWorldDoomed()) {
        engine->_pendingTransition.reset();
        uGameState = GAME_STATE_PLAYING;
        enterHouse(HOUSE_BAD_ENDING_MM6);
        return;
    }

    saveCurrentMapDelta();
    pGameLoadingUI_ProgressBar->keepScreenMm6();
    pGameLoadingUI_ProgressBar->Initialize(GUIProgressBar::TYPE_Box);
    MapDestination destination = *std::exchange(engine->_pendingTransition, std::nullopt);
    _mapName = pMapTable->pInfos[destination.map()].fileName;
    _mapName.resize(_mapName.rfind('.'));
    loadMap(destination, currentLocationInfo().reputation);
    uGameState = GAME_STATE_PLAYING;
    gameTimer->setPaused(false);
}

void Mm6MapViewer::loadMap(const MapDestination &destination, std::optional<int> reputation, bool restorePartyPosition) {
    Blob indoor = readMapFile("blv");
    Blob outdoor = indoor ? Blob() : readMapFile("odm");
    if (!indoor && !outdoor)
        throw Exception("There is no map '{}' in '{}'", _mapName, dfs->displayPath("data/games.lod"));

    uNumBillboardsToDraw = 0; // Billboards point at sprites that are freed below.
    render->numBillboardsD3D = 0;
    if (uCurrentlyLoadedLevelType == LEVEL_INDOOR) {
        pIndoor->Release();
    } else if (uCurrentlyLoadedLevelType == LEVEL_OUTDOOR) {
        pOutdoor->Release();
    }
    engine->particle_engine->ResetParticles();
    pSpriteFrameTable->resetLoadedSprites();
    pTextureFrameTable->resetLoadedTextures();
    pAudioPlayer->stopSounds();
    pGameLoadingUI_ProgressBar->Progress();
    if (pParty->bTurnBasedModeOn) {
        pTurnEngine->End(false);
        pParty->bTurnBasedModeOn = false;
    }
    CastSpellInfoHelpers::clearSpellQueue();
    attackList.clear();
    pParty->arenaState = ARENA_STATE_INITIAL;
    pParty->arenaLevel = ARENA_LEVEL_INVALID;
    pActors.clear();
    pSpriteObjects.clear();
    pStationaryLightsStack->uNumLightsActive = 0;
    ai_arrays_size = 0;
    engine->_persistentVariables = {};
    pParty->floor_face_id = -1;

    MapId mapId = engine->_mm6MapId = pMapTable->GetMapInfo(fmt::format("{}.{}", _mapName, indoor ? "blv" : "odm"));
    rememberTownMm6();
    loadMapEventsAndStrings(mapId); // Before the map, faces look up whether their event is only a hint.
    pGameLoadingUI_ProgressBar->Progress();

    if (indoor) {
        loadIndoor(indoor, restorePartyPosition);
    } else {
        loadOutdoor(outdoor, restorePartyPosition);
    }
    if (_mapName == "t7")
        engine->_localEventMap.replaceVariable(40, VAR_MapPersistentVariable_10, VAR_MapPersistentVariable_15); // The trap of the chest shares a variable with the second head.
    if (_mapName == "sci-fi" || _mapName == "cd1") // A locked door with a message, and two walls that teleport.
        for (BLVFace &face : pIndoor->faces)
            if (_mapName == "cd1" ? face.eventId == 13 || face.eventId == 14 : face.eventId == 1)
                face.attributes |= FACE_CLICKABLE | FACE_TriggerByTouch;
    if (reputation)
        currentLocationInfo().reputation = *reputation; // MM6 has one reputation for the whole world.
    pGameLoadingUI_ProgressBar->Progress();
    createPeople();
    pGameLoadingUI_ProgressBar->Progress();

    if (!restorePartyPosition) {
        engine->_currentLoadedMapId = mapId;
        std::optional<PartyPlacement> placement = destination.resolvePlacement();
        engine->_currentLoadedMapId = MAP_INVALID; // MM6 maps have the ids of other maps in MM7, which has special cases for some.
        if (!placement)
            placement = placementForStartPoint(MAP_START_POINT_PARTY);
        if (!placement && _mapName == "zddb01")
            placement = PartyPlacement(Vec3f(-622, 239, 1), 128, 0, 0); // This map has no start point, its entrance in outc3 leads here.
        if (!placement && indoor)
            throw Exception("Map '{}' has no place for the party to start at", _mapName);
        if (placement)
            placeParty(*placement);
    }
    for (Actor &actor : pActors)
        if ((actor.monsterInfo.id == MONSTER_MM6_REACTOR && pParty->_questBits[QBIT_MM6_REACTOR_DESTROYED]) ||
            (actor.monsterInfo.id == MONSTER_MM6_DEMON_QUEEN && pParty->_questBits[QBIT_MM6_QUEEN_KILLED]))
            actor.Remove(); // They don't come back when the map is filled again.

    if (indoor)
        pBLVRenderParams->Reset();

    for (int i = 0; i < pLevelDecorations.size(); i++)
        pLevelDecorations[i].uCog = i; // Same as with faces.
    initDecorationEvents();
    viewparams->_443365();
    pGameLoadingUI_ProgressBar->Progress();
    PlayLevelMusic();
    playDecorationSounds();
    pGameLoadingUI_ProgressBar->Progress();
    pGameLoadingUI_ProgressBar->Release();
    onMapLoad();
}

bool Mm6MapViewer::isWorldDoomed() const {
    return ascii::noCaseEquals(_mapName, "hive") && pParty->_questBits[QBIT_MM6_REACTOR_DESTROYED] && !pParty->_questBits[QBIT_MM6_WORLD_SAVED];
}

Blob Mm6MapViewer::readMapFile(std::string_view extension) const {
    std::string name = fmt::format("{}.{}", _mapName, extension);
    for (const LodReader &lod : _lods)
        if (lod.exists(name))
            return lod::decodeMaybeCompressed(lod.read(name));
    return {};
}

/**
 * Fills barrels, bags and the like when the party comes to a map for the first time or after it was filled again.
 *
 * @param isNewMap                     Whether the map does not come from a save.
 */
static void fillDecorations(bool isNewMap) {
    uint8_t &areFilled = engine->_persistentVariables.decorVars.back(); // No decoration uses it. It's 0 in saves made before MM6's barrels worked.
    if (isNewMap || !areFilled)
        RespawnGlobalDecorations();
    areFilled = 1;
    prepareDecorations();
}

void Mm6MapViewer::loadIndoor(const Blob &blob, bool isLoadingSave) {
    auto location = std::make_unique<IndoorLocation_MM7>();
    BlobInputStream stream(blob);
    deserializeMm6(stream, location.get());
    pGameLoadingUI_ProgressBar->Progress();

    uCurrentlyLoadedLevelType = LEVEL_INDOOR;
    reconstruct(*location, pIndoor, tags::context<std::string_view>(_mapName));
    pGameLoadingUI_ProgressBar->Progress();

    bool loadedFromSavedDelta = false;
    std::string deltaKey = fmt::format("{}.dlv", ascii::toLower(_mapName));
    std::optional<decltype(IndoorDelta_MM7::visibleOutlines)> visibleOutlines;
    if (auto it = pMapDeltas.find(deltaKey); it != pMapDeltas.end()) {
        try {
            IndoorDelta_MM7 savedDelta;
            BlobInputStream savedStream(lod::decodeMaybeCompressed(it->second));
            deserialize(savedStream, &savedDelta, tags::context(*location));
            if (!isLoadingSave && isRefillDue(savedDelta.header.info.lastRespawnDay)) {
                refundUnopenedChests(savedDelta.chests);
                visibleOutlines = savedDelta.visibleOutlines;
            } else {
                reconstruct(savedDelta, pIndoor);
                for (Actor &actor : pActors)
                    actor.PrepareSprites(0);
                ai_near_actors_targets_pid.resize(engine->config->gameplay.MaxActors.value());
                ai_near_actors_ids.resize(engine->config->gameplay.MaxActors.value());
                if (!isLoadingSave) {
                    Actor::InitializeActors();
                    SpriteObject::InitializeSpriteObjects();
                }
                loadedFromSavedDelta = true;
            }
        } catch (const std::exception &e) {
            MM_WARNING("Failed to restore saved indoor delta '{}', loading fresh map: {}", deltaKey, e.what());
        }
    }

    if (!loadedFromSavedDelta) {
        IndoorDelta_MM7 delta;
        std::vector<Actor_MM6> actors;
        std::vector<SpriteObject_MM6> spriteObjects;
        std::vector<Chest_MM6> chests;
        auto read = [&] (const Blob &state) {
            BlobInputStream deltaStream(state);
            deserializeMm6(deltaStream, &delta, &actors, &spriteObjects, &chests, tags::context(*location));
        };
        read(readMapFile("dlv"));
        std::vector<Actor_MM6> ownActors = actors;
        if (auto original = pMapDeltas.extract(fmt::format("{}{}", originalMapDeltaPrefix, deltaKey))) {
            try {
                read(lod::decodeMaybeCompressed(original.mapped()));
                loadedFromSavedDelta = isLoadingSave || !isRefillDue(delta.header.info.lastRespawnDay);
                if (!loadedFromSavedDelta) {
                    refundUnopenedChests(chests);
                    visibleOutlines = delta.visibleOutlines;
                }
            } catch (const std::exception &e) {
                MM_WARNING("Failed to read '{}' from a save of the original, loading fresh map: {}", deltaKey, e.what());
            }
            if (!loadedFromSavedDelta)
                read(readMapFile("dlv"));
        }

        if (visibleOutlines)
            delta.visibleOutlines = *visibleOutlines;
        reconstruct(delta, pIndoor);
        loadItems(spriteObjects, chests);
        loadActors(actors, ownActors);
        if (loadedFromSavedDelta) {
            engine->_persistentVariables.decorVars.back() = 1; // The save knows what is left in barrels, see fillDecorations.
        } else {
            pIndoor->dlv.lastRespawnDay = daysPlayed();
            spawnAtSpawnPoints(*engine->currentMapData(), pIndoor->pSpawnPoints);
        }
        if (!loadedFromSavedDelta || !isLoadingSave)
            Actor::InitializeActors();
    }

    pIndoor->bLoaded = true;
    for (int i = 0; i < pIndoor->faces.size(); i++)
        pIndoor->faces[i].cogNumber = i; // MM6 events refer to faces by index, MM7 events by cog number.
    BLV_InitialiseDoors();

    fillDecorations(!loadedFromSavedDelta);
    for (const LevelDecoration &decoration : pLevelDecorations) {
        const DecorationData *data = pDecorationTable->decoration(decoration.uDecorationDescID);
        if ((decoration.uFlags & LEVEL_DECORATION_INVISIBLE) || data->dontDraw())
            continue;
        int radius = pSpriteFrameTable->GetFrame(data->uSpriteID, 0_ticks)->glowRadius;
        if (radius == 0)
            continue;
        Vec3f pos = decoration.vPosition + Vec3f(0, 0, data->uDecorationHeight / 2);
        pStationaryLightsStack->AddLight(pos, pIndoor->GetSector(pos), radius, colorTable.White, _4E94D0_light_type);
    }

    MM_INFO("Loaded MM6 map '{}': {} sectors, {} faces, {} actors (savedDelta={}).", _mapName, pIndoor->sectors.size(), pIndoor->faces.size(), pActors.size(), loadedFromSavedDelta);
}

void Mm6MapViewer::loadOutdoor(const Blob &blob, bool isLoadingSave) {
    auto location = std::make_unique<OutdoorLocation_MM7>();
    BlobInputStream stream(blob);
    deserializeMm6(stream, location.get());
    pGameLoadingUI_ProgressBar->Progress();

    uCurrentlyLoadedLevelType = LEVEL_OUTDOOR;
    reconstruct(*location, pOutdoor, tags::context<std::string_view>(_mapName));
    pGameLoadingUI_ProgressBar->Progress();
    viewparams->location_minimap = assets->getIcon(_mapName);

    bool loadedFromSavedDelta = false;
    std::string deltaKey = fmt::format("{}.ddm", ascii::toLower(_mapName));
    using Cells = decltype(OutdoorDelta_MM7::fullyRevealedCells);
    std::optional<std::pair<Cells, Cells>> revealedCells;
    if (auto it = pMapDeltas.find(deltaKey); it != pMapDeltas.end()) {
        try {
            OutdoorDelta_MM7 savedDelta;
            BlobInputStream savedStream(lod::decodeMaybeCompressed(it->second));
            deserialize(savedStream, &savedDelta, tags::context(*location));
            if (!isLoadingSave && isRefillDue(savedDelta.header.info.lastRespawnDay)) {
                refundUnopenedChests(savedDelta.chests);
                revealedCells.emplace(savedDelta.fullyRevealedCells, savedDelta.partiallyRevealedCells);
            } else {
                reconstruct(savedDelta, pOutdoor);
                for (Actor &actor : pActors)
                    actor.PrepareSprites(0);
                ai_near_actors_targets_pid.resize(engine->config->gameplay.MaxActors.value());
                ai_near_actors_ids.resize(engine->config->gameplay.MaxActors.value());
                if (!isLoadingSave) {
                    Actor::InitializeActors();
                    SpriteObject::InitializeSpriteObjects();
                }
                loadedFromSavedDelta = true;
            }
        } catch (const std::exception &e) {
            MM_WARNING("Failed to restore saved outdoor delta '{}', loading fresh map: {}", deltaKey, e.what());
        }
    }

    if (!loadedFromSavedDelta) {
        OutdoorDelta_MM6 delta;
        auto read = [&] (const Blob &state) {
            BlobInputStream deltaStream(state);
            deserialize(deltaStream, &delta);
        };
        read(readMapFile("ddm"));
        std::vector<Actor_MM6> ownActors = delta.actors;
        if (auto original = pMapDeltas.extract(fmt::format("{}{}", originalMapDeltaPrefix, deltaKey))) {
            try {
                read(lod::decodeMaybeCompressed(original.mapped()));
                loadedFromSavedDelta = isLoadingSave || !isRefillDue(delta.lastRespawnDay);
                if (!loadedFromSavedDelta) {
                    refundUnopenedChests(delta.chests);
                    revealedCells.emplace(delta.fullyRevealedCells, delta.partiallyRevealedCells);
                }
            } catch (const std::exception &e) {
                MM_WARNING("Failed to read '{}' from a save of the original, loading fresh map: {}", deltaKey, e.what());
            }
            if (!loadedFromSavedDelta)
                read(readMapFile("ddm"));
        }

        if (revealedCells)
            std::tie(delta.fullyRevealedCells, delta.partiallyRevealedCells) = *revealedCells;
        pOutdoor->uFullyRevealedCellOnMap = delta.fullyRevealedCells;
        pOutdoor->uPartiallyRevealedCellOnMap = delta.partiallyRevealedCells;
        pOutdoor->lastVisitTime = Time::fromTicks(delta.lastVisitTime);
        reconstruct(delta.weather, &pOutdoor->weather);
        loadItems(delta.spriteObjects, delta.chests);
        loadActors(delta.actors, ownActors);
        if (loadedFromSavedDelta) {
            pOutdoor->ddm.lastRespawnDay = delta.lastRespawnDay;
            reconstruct(delta.eventVariables, &engine->_persistentVariables);
            engine->_persistentVariables.decorVars.back() = 1; // The save knows what is left in barrels, see fillDecorations.
        } else {
            pOutdoor->ddm.lastRespawnDay = daysPlayed();
            spawnAtSpawnPoints(*engine->currentMapData(), pOutdoor->pSpawnPoints);
        }
        if (!loadedFromSavedDelta || !isLoadingSave)
            Actor::InitializeActors();
    }

    fillDecorations(!loadedFromSavedDelta);
    updateSky();
    pWeather->Initialize();
    pOutdoor->UpdateSunlightVectors();
    MM_INFO("Loaded MM6 map '{}': {} models, {} faces, {} actors (savedDelta={}).", _mapName, pOutdoor->pBModels.size(), pOutdoor->faces.size(), pActors.size(), loadedFromSavedDelta);
}

void Mm6MapViewer::updateSky() {
    static constexpr std::array<int, 9> commonSkies = {1, 3, 6, 7, 8, 9, 12, 14, 15}; // From MM6.exe 0x4C1874 and 0x4C1898.
    static constexpr std::array<int, 7> rareSkies = {2, 5, 10, 13, 16, 18, 19};

    std::string &sky = pOutdoor->weather.skyTextureName;
    if (!pOutdoor->lastVisitTime) {
        sky = "sky01";
    } else if (pOutdoor->lastVisitTime.toDays() % 28 != pParty->uCurrentDayOfMonth) {
        int number = vrng->random(100) < 20 ? vrng->randomSample(rareSkies) : vrng->randomSample(commonSkies);
        sky = fmt::format("sky{:02}", number);
    }
    pOutdoor->sky_texture = assets->getBitmap(sky);
}

void Mm6MapViewer::loadActors(std::span<const Actor_MM6> actors, std::span<const Actor_MM6> ownActors) {
    for (const Actor_MM6 &src : actors) {
        Actor *actor = AllocateActor();
        if (!actor)
            break;

        actor->monsterId = static_cast<MonsterId>(src.monsterInfo.id);
        actor->monsterInfo = pMonsterStats->infos[actor->monsterId];
        reconstruct(src.monsterInfo, &actor->monsterInfo);
        actor->hp = src.hp;
        actor->carriedItemId = static_cast<ItemId>(src.carriedItemId);
        reconstruct(src.name, &actor->questName);
        if (actor->questName == "Peasant" || !std::ranges::contains(ownActors, src.name, &Actor_MM6::name))
            actor->questName.clear(); // Peasants get a name of their own. Saves of the original have the usual names of monsters here too.
        actor->attributes = ActorAttributes(src.attributes) & ~ActorAttributes(ACTOR_HAS_ITEM); // MM6 makes the treasure when the body is searched.
        actor->pos = src.pos.toFloat();
        actor->yawAngle = src.yawAngle;
        actor->aiState = static_cast<AIState>(src.aiState);
        if (actor->aiState == Dying)
            actor->aiState = Dead;
        if (actor->aiState == Dead) {
            actor->currentActionAnimation = ANIM_Dead;
        } else if (actor->aiState != Removed && actor->aiState != Disabled) {
            actor->aiState = Standing;
        }
        actor->initialPosition = src.initialPosition.toFloat();
        actor->guardingPosition = src.guardingPosition.toFloat();
        actor->tetherDistance = src.tetherDistance;
        actor->hostilityGroup = monsterTypeForMonsterId(actor->monsterId);
        if (uCurrentlyLoadedLevelType == LEVEL_INDOOR)
            actor->sectorId = pIndoor->GetSector(actor->pos);
        actor->PrepareSprites(0);
    }

    ai_near_actors_targets_pid.resize(engine->config->gameplay.MaxActors.value());
    ai_near_actors_ids.resize(engine->config->gameplay.MaxActors.value());
}

void Mm6MapViewer::createPeople() {
    pNPCStats->uNewlNPCBufPos = 0;
    for (Actor &actor : pActors) {
        actor.npcId = 0;
        int type = (std::to_underlying(actor.monsterInfo.id) - 1) / 3; // Each type has three monsters.
        bool isMale = type == 44;
        bool isFemale = type == 40 || type == 41;
        if ((!isMale && !isFemale) || pNPCStats->uNewlNPCBufPos == pNPCStats->pAdditionalNPC.size())
            continue;
        pNPCStats->pAdditionalNPC[pNPCStats->uNewlNPCBufPos] = pNPCStats->randomPersonMm6(isMale ? SEX_MALE : SEX_FEMALE);
        actor.npcId = 5000 + pNPCStats->uNewlNPCBufPos++;
    }
}

void Mm6MapViewer::loadItems(std::span<const SpriteObject_MM6> spriteObjects, std::span<const Chest_MM6> chests) {
    for (const SpriteObject_MM6 &src : spriteObjects) {
        SpriteObject &object = pSpriteObjects.emplace_back();
        reconstruct(src, &object);
        object.uSectorID = pIndoor->GetSector(object.vPosition);
    }

    vChests.resize(chests.size());
    for (size_t i = 0; i < chests.size(); i++)
        reconstruct(chests[i], &vChests[i]);
    GenerateItemsInChest();
    for (size_t i = 0; i < chests.size(); i++)
        if (vChests[i].Initialized())
            Chest::PlaceItems(i); // The party already opened it, so opening it again doesn't.
}
