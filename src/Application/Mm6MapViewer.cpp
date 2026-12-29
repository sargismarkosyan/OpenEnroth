#include "Mm6MapViewer.h"

#include <algorithm>
#include <functional>
#include <iterator>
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
#include "Engine/Party.h"
#include "Engine/PartyPlacement.h"
#include "Engine/Timer.h"
#include "Engine/mm7_data.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Lighting.h"
#include "Engine/Graphics/LightsStack.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/ParticleEngine.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/Graphics/Weather.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/SpawnPoint.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Objects/MonsterEnumFunctions.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Tables/DecorationTable.h"
#include "Engine/Tables/HostilityTable.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/MonsterTable.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/Tables/TextureFrameTable.h"

#include "GUI/GUIMessageQueue.h"
#include "GUI/GUIProgressBar.h"
#include "GUI/GUIWindow.h"

#include "Io/KeyboardInputHandler.h"

#include "Library/Color/ColorTable.h"
#include "Library/Image/Png.h"
#include "Library/LodFormats/LodFormats.h"
#include "Library/Logger/Logger.h"
#include "Library/Platform/Application/PlatformApplication.h"

#include "Media/Audio/AudioPlayer.h"

#include "Utility/Exception.h"
#include "Utility/Streams/BlobInputStream.h"
#include "Utility/String/Format.h"

Mm6MapViewer::Mm6MapViewer(std::string_view mapName) : _mapName(mapName) {}

void Mm6MapViewer::load() {
    // GrayFace's patch keeps its map fixes in files like "00 patch.games.lod", later files win.
    std::vector<std::string> lodNames;
    for (const DirectoryEntry &entry : dfs->ls("data"))
        if (entry.name.ends_with(".games.lod"))
            lodNames.push_back(entry.name);
    std::ranges::sort(lodNames, std::greater());
    lodNames.push_back("games.lod");
    for (const std::string &name : lodNames)
        _lods.emplace_back(dfs->read(fmt::format("data/{}", name)));

    pParty->uCurrentHour = 9;
    loadMap({});
}

void Mm6MapViewer::update() {
    gameTimer->tick();
    animTimer->tick();
    Actor::UpdateActorAI();
    if (uCurrentlyLoadedLevelType == LEVEL_INDOOR) {
        BLV_UpdateUserInputAndOther();
    } else {
        ODM_ProcessPartyActions();
        UpdateActors_ODM();
    }
    checkDecorationEvents();
    onTimer();
    if (uGameState == GAME_STATE_CHANGE_LOCATION) {
        MapDestination destination = *std::exchange(engine->_pendingTransition, std::nullopt);
        _mapName = pMapTable->pInfos[destination.map()].fileName;
        _mapName.resize(_mapName.rfind('.'));
        loadMap(destination);
        uGameState = GAME_STATE_PLAYING;
    }
    pAudioPlayer->UpdateSounds();
}

void Mm6MapViewer::interact() {
    Pid pid = engine->PickKeyboard(engine->config->gameplay.KeyboardInteractionDepth.value(), &vis_decoration_noevent_filter, &vis_door_filter).pid;

    int eventId = 0;
    if (pid.type() == OBJECT_Face) {
        const BLVFace &face = uCurrentlyLoadedLevelType == LEVEL_INDOOR ? pIndoor->faces[pid.id()] : pOutdoor->faces[pid.id()];
        if (face.Clickable() && !(face.attributes & FACE_EVENT_IS_HINT))
            eventId = face.eventId;
    } else if (pid.type() == OBJECT_Decoration) {
        eventId = pLevelDecorations[pid.id()].uEventID;
    }

    if (eventId)
        runEvent(EvtContext(EVT_SOURCE_MAP, eventId, pid));
}

void Mm6MapViewer::run(bool exitAfterStart) {
    window->activate();
    loadTables();
    load();

    current_screen_type = SCREEN_GAME;
    uGameState = GAME_STATE_PLAYING;
    gameTimer->setPaused(false);

    int framesLeft = 10; // The first frames have no time step yet.
    while (uGameState != GAME_FINISHED) {
        MessageLoopWithWait();

        keyboardInputHandler->GenerateInputActions();
        while (engine->_messageQueue->haveMessages()) {
            UIMessageType message = UIMSG_0;
            int param = 0;
            int param2 = 0;
            engine->_messageQueue->popMessage(&message, &param, &param2);
            if (message == UIMSG_Escape)
                return;
            if (message == UIMSG_Game_Action)
                interact();
        }

        update();

        engine->drawWorld();
        render->flushAndScale();

        if (exitAfterStart && --framesLeft == 0) {
            std::string path = fmt::format("screenshots/{}.png", _mapName);
            ufs->write(path, png::encode(render->MakeFullScreenshot()));
            MM_INFO("Saved '{}'.", ufs->displayPath(path));
            return;
        }

        render->swapBuffers();
    }
}

void Mm6MapViewer::loadTables() {
    pMapTable = new MapTable();
    pMapTable->Initialize(engine->resources()->eventsText("mapstats.txt"), *pMonsterTable, true);
    pMonsterStats = new MonsterStats();
    pMonsterStats->Initialize(engine->resources()->eventsText("monsters.txt"), true);
    pHostilityTable = new HostilityTable(); // TODO(sargism): Everyone is friendly, there is no combat yet.
    pNPCStats = new NPCStats(); // TODO(sargism): Empty, nobody can be talked to or hired yet.
    pItemTable = new ItemTable();
    pItemTable->Initialize(engine->resources());

    pParty->Zero();
}

void Mm6MapViewer::loadMap(const MapDestination &destination) {
    Blob indoor = readMapFile("blv");
    Blob outdoor = indoor ? Blob() : readMapFile("odm");
    if (!indoor && !outdoor)
        throw Exception("There is no map '{}' in '{}'", _mapName, dfs->displayPath("data/games.lod"));

    // TODO(sargism): Remember what changed on the map that the party leaves.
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
    pGameLoadingUI_ProgressBar->Release();
    pActors.clear();
    pSpriteObjects.clear();
    pStationaryLightsStack->uNumLightsActive = 0;
    engine->_persistentVariables = {};
    pParty->floor_face_id = -1;

    MapId mapId = pMapTable->GetMapInfo(fmt::format("{}.{}", _mapName, indoor ? "blv" : "odm"));
    loadMapEventsAndStrings(mapId); // Before the map, faces look up whether their event is only a hint.

    if (indoor) {
        loadIndoor(indoor);
    } else {
        loadOutdoor(outdoor);
    }

    engine->_currentLoadedMapId = mapId;
    std::optional<PartyPlacement> placement = destination.resolvePlacement();
    engine->_currentLoadedMapId = MAP_INVALID; // MM6 maps have the ids of other maps in MM7, which has special cases for some.
    if (!placement)
        placement = placementForStartPoint(MAP_START_POINT_PARTY);
    if (!placement && indoor)
        throw Exception("Map '{}' has no place for the party to start at", _mapName);
    if (placement)
        placeParty(*placement);
    if (indoor)
        pBLVRenderParams->Reset();

    for (int i = 0; i < pLevelDecorations.size(); i++)
        pLevelDecorations[i].uCog = i; // Same as with faces.
    initDecorationEvents();
    viewparams->_443365();
    onMapLoad();
}

Blob Mm6MapViewer::readMapFile(std::string_view extension) const {
    std::string name = fmt::format("{}.{}", _mapName, extension);
    for (const LodReader &lod : _lods)
        if (lod.exists(name))
            return lod::decodeMaybeCompressed(lod.read(name));
    return {};
}

void Mm6MapViewer::loadIndoor(const Blob &blob) {
    auto location = std::make_unique<IndoorLocation_MM7>();
    BlobInputStream stream(blob);
    deserializeMm6(stream, location.get());

    IndoorDelta_MM7 delta;
    std::vector<Actor_MM6> actors;
    BlobInputStream deltaStream(readMapFile("dlv"));
    deserializeMm6(deltaStream, &delta, &actors, tags::context(*location));

    uCurrentlyLoadedLevelType = LEVEL_INDOOR;
    reconstruct(*location, pIndoor, tags::context<std::string_view>(_mapName));
    reconstruct(delta, pIndoor);
    pIndoor->bLoaded = true;
    for (int i = 0; i < pIndoor->faces.size(); i++)
        pIndoor->faces[i].cogNumber = i; // MM6 events refer to faces by index, MM7 events by cog number.
    BLV_InitialiseDoors();

    for (const LevelDecoration &decoration : pLevelDecorations) {
        const DecorationData *data = pDecorationTable->decoration(decoration.uDecorationDescID);
        if ((decoration.uFlags & LEVEL_DECORATION_INVISIBLE) || data->dontDraw() || !data->uLightRadius)
            continue;
        Vec3f pos = decoration.vPosition + Vec3f(0, 0, data->uDecorationHeight);
        pStationaryLightsStack->AddLight(pos, pIndoor->GetSector(pos), data->uLightRadius, colorTable.White, _4E94D0_light_type);
    }

    loadActors(actors, pIndoor->pSpawnPoints);
    MM_INFO("Loaded MM6 map '{}': {} sectors, {} faces, {} actors.", _mapName, pIndoor->sectors.size(), pIndoor->faces.size(), pActors.size());
}

void Mm6MapViewer::loadOutdoor(const Blob &blob) {
    auto location = std::make_unique<OutdoorLocation_MM7>();
    BlobInputStream stream(blob);
    deserializeMm6(stream, location.get());

    uCurrentlyLoadedLevelType = LEVEL_OUTDOOR;
    reconstruct(*location, pOutdoor, tags::context<std::string_view>(_mapName));
    if (pOutdoor->sky_texture_filename.empty())
        pOutdoor->sky_texture_filename = "plansky1"; // TODO(sargism): Find out how MM6 picks the sky for such maps.
    viewparams->location_minimap = assets->getIcon(_mapName);
    pOutdoor->sky_texture = assets->getBitmap(pOutdoor->sky_texture_filename);

    OutdoorDelta_MM6 delta;
    BlobInputStream deltaStream(readMapFile("ddm"));
    deserialize(deltaStream, &delta);
    loadActors(delta.actors, pOutdoor->pSpawnPoints);

    pWeather->Initialize();
    pOutdoor->UpdateSunlightVectors();
    MM_INFO("Loaded MM6 map '{}': {} models, {} faces, {} actors.", _mapName, pOutdoor->pBModels.size(), pOutdoor->faces.size(), pActors.size());
}

void Mm6MapViewer::loadActors(std::span<const Actor_MM6> actors, std::span<const SpawnPoint> spawnPoints) {
    for (const Actor_MM6 &src : actors) {
        Actor *actor = AllocateActor();
        if (!actor)
            break;

        actor->monsterId = static_cast<MonsterId>(src.monsterId);
        actor->monsterInfo = pMonsterStats->infos[actor->monsterId];
        actor->pos = actor->initialPosition = src.initialPosition.toFloat();
        actor->guardingPosition = src.guardingPosition.toFloat();
        actor->tetherDistance = src.tetherDistance;
        actor->hostilityGroup = monsterTypeForMonsterId(actor->monsterId);
        if (uCurrentlyLoadedLevelType == LEVEL_INDOOR)
            actor->sectorId = pIndoor->GetSector(actor->pos);
        actor->PrepareSprites(0);
    }

    std::vector<SpawnPoint> spawns;
    std::ranges::copy_if(spawnPoints, std::back_inserter(spawns), [] (const SpawnPoint &spawn) {
        return spawn.type == OBJECT_Actor; // TODO(sargism): Treasure needs the item table.
    });
    spawnAtSpawnPoints(pMapTable->pInfos[pMapTable->GetMapInfo(fmt::format("{}.{}", _mapName, uCurrentlyLoadedLevelType == LEVEL_INDOOR ? "blv" : "odm"))], spawns);

    ai_near_actors_targets_pid.resize(engine->config->gameplay.MaxActors.value());
    ai_near_actors_ids.resize(engine->config->gameplay.MaxActors.value());
    Actor::InitializeActors();
}
