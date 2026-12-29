#include "Mm6MapViewer.h"

#include <algorithm>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Engine/Engine.h"
#include "Engine/AssetsManager.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Party.h"
#include "Engine/PartyPlacement.h"
#include "Engine/Timer.h"
#include "Engine/mm7_data.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Lighting.h"
#include "Engine/Graphics/LightsStack.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Weather.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/SpawnPoint.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Objects/MonsterEnumFunctions.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Tables/DecorationTable.h"
#include "Engine/Tables/HostilityTable.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/MonsterTable.h"

#include "GUI/GUIMessageQueue.h"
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

void Mm6MapViewer::run(bool exitAfterStart) {
    window->activate();
    loadMap();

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
            if (message == UIMSG_Game_Action && uCurrentlyLoadedLevelType == LEVEL_INDOOR)
                triggerNearbyDoors();
        }

        gameTimer->tick();
        animTimer->tick();
        Actor::UpdateActorAI();
        if (uCurrentlyLoadedLevelType == LEVEL_INDOOR) {
            BLV_UpdateUserInputAndOther();
        } else {
            ODM_ProcessPartyActions();
            UpdateActors_ODM();
        }
        pAudioPlayer->UpdateSounds();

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

void Mm6MapViewer::loadMap() {
    // GrayFace's patch keeps its map fixes in files like "00 patch.games.lod", later files win.
    std::vector<std::string> lodNames;
    for (const DirectoryEntry &entry : dfs->ls("data"))
        if (entry.name.ends_with(".games.lod"))
            lodNames.push_back(entry.name);
    std::ranges::sort(lodNames, std::greater());
    lodNames.push_back("games.lod");
    for (const std::string &name : lodNames)
        _lods.emplace_back(dfs->read(fmt::format("data/{}", name)));

    pMapTable = new MapTable();
    pMapTable->Initialize(engine->resources()->eventsText("mapstats.txt"), *pMonsterTable, true);
    pMonsterStats = new MonsterStats();
    pMonsterStats->Initialize(engine->resources()->eventsText("monsters.txt"), true);
    pHostilityTable = new HostilityTable(); // TODO(sargism): Everyone is friendly, there is no combat yet.
    pItemTable = new ItemTable();
    for (ItemData &item : pItemTable->items)
        item.type = ITEM_TYPE_REAGENT; // Party movement looks up slots of wearable items, and reagents have none.

    pParty->Zero();
    pParty->uCurrentHour = 9;

    if (Blob blob = readMapFile("blv")) {
        loadIndoor(blob);
    } else if (Blob blob = readMapFile("odm")) {
        loadOutdoor(blob);
    } else {
        throw Exception("There is no map '{}' in '{}'", _mapName, dfs->displayPath("data/games.lod"));
    }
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
    BLV_InitialiseDoors();

    for (const LevelDecoration &decoration : pLevelDecorations) {
        const DecorationData *data = pDecorationTable->decoration(decoration.uDecorationDescID);
        if ((decoration.uFlags & LEVEL_DECORATION_INVISIBLE) || data->dontDraw() || !data->uLightRadius)
            continue;
        Vec3f pos = decoration.vPosition + Vec3f(0, 0, data->uDecorationHeight);
        pStationaryLightsStack->AddLight(pos, pIndoor->GetSector(pos), data->uLightRadius, colorTable.White, _4E94D0_light_type);
    }

    std::optional<PartyPlacement> placement = placementForStartPoint(MAP_START_POINT_PARTY);
    if (!placement)
        throw Exception("Map '{}' has no place for the party to start at", _mapName);
    placeParty(*placement);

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
    pOutdoor->sky_texture = assets->getBitmap(pOutdoor->sky_texture_filename);

    if (std::optional<PartyPlacement> placement = placementForStartPoint(MAP_START_POINT_PARTY))
        placeParty(*placement);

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

void Mm6MapViewer::triggerNearbyDoors() {
    Vec3f eye = pParty->pos + Vec3f(0, 0, pParty->eyeLevel);
    for (const BLVDoor &door : pIndoor->doors) {
        std::span<const int16_t> vertexIds(door.pVertexIDs, door.numVertices);
        if (std::ranges::any_of(vertexIds, [&] (int id) { return (pIndoor->vertices[id] - eye).length() < 384; }))
            switchDoorAnimation(door.doorId, DOOR_ACTION_TRIGGER); // TODO(sargism): Run the map's events instead.
    }
}
