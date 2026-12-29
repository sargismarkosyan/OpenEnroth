#include "Mm6MapViewer.h"

#include <algorithm>
#include <iterator>
#include <memory>
#include <optional>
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
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Weather.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/MonsterEnumFunctions.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Resources/LOD.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Tables/HostilityTable.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/MonsterTable.h"

#include "GUI/GUIMessageQueue.h"
#include "GUI/GUIWindow.h"

#include "Io/KeyboardInputHandler.h"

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
        }

        gameTimer->tick();
        animTimer->tick();
        Actor::UpdateActorAI();
        ODM_ProcessPartyActions();
        UpdateActors_ODM();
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
    Initialize_GamesLOD_NewLOD();

    std::string fileName = fmt::format("{}.odm", _mapName);
    if (!pGames_LOD->exists(fileName))
        throw Exception("There is no outdoor map '{}' in '{}'", _mapName, dfs->displayPath("data/games.lod"));

    auto location = std::make_unique<OutdoorLocation_MM7>();
    BlobInputStream stream(lod::decodeMaybeCompressed(pGames_LOD->read(fileName)));
    deserializeMm6(stream, location.get());

    uCurrentlyLoadedLevelType = LEVEL_OUTDOOR;
    reconstruct(*location, pOutdoor, tags::context<std::string_view>(fileName));
    if (pOutdoor->sky_texture_filename.empty())
        pOutdoor->sky_texture_filename = "plansky1"; // TODO(sargism): Find out how MM6 picks the sky for such maps.
    pOutdoor->sky_texture = assets->getBitmap(pOutdoor->sky_texture_filename);

    pItemTable = new ItemTable();
    for (ItemData &item : pItemTable->items)
        item.type = ITEM_TYPE_REAGENT; // Party movement looks up slots of wearable items, and reagents have none.
    pParty->Zero();
    pParty->uCurrentHour = 9;
    if (std::optional<PartyPlacement> placement = placementForStartPoint(MAP_START_POINT_PARTY))
        placeParty(*placement);

    loadActors();

    pWeather->Initialize();
    pOutdoor->UpdateSunlightVectors();
    MM_INFO("Loaded MM6 map '{}': {} models, {} faces, {} actors.", _mapName, pOutdoor->pBModels.size(), pOutdoor->faces.size(), pActors.size());
}

void Mm6MapViewer::loadActors() {
    pMapTable = new MapTable();
    pMapTable->Initialize(engine->resources()->eventsText("mapstats.txt"), *pMonsterTable, true);
    pMonsterStats = new MonsterStats();
    pMonsterStats->Initialize(engine->resources()->eventsText("monsters.txt"), true);
    pHostilityTable = new HostilityTable(); // TODO(sargism): Everyone is friendly, there is no combat yet.

    OutdoorDelta_MM6 delta;
    BlobInputStream stream(lod::decodeMaybeCompressed(pGames_LOD->read(fmt::format("{}.ddm", _mapName))));
    deserialize(stream, &delta);

    for (const Actor_MM6 &src : delta.actors) {
        Actor *actor = AllocateActor();
        if (!actor)
            break;

        actor->monsterId = static_cast<MonsterId>(src.monsterId);
        actor->monsterInfo = pMonsterStats->infos[actor->monsterId];
        actor->pos = actor->initialPosition = src.initialPosition.toFloat();
        actor->guardingPosition = src.guardingPosition.toFloat();
        actor->tetherDistance = src.tetherDistance;
        actor->hostilityGroup = monsterTypeForMonsterId(actor->monsterId);
        actor->PrepareSprites(0);
    }

    std::vector<SpawnPoint> spawns;
    std::ranges::copy_if(pOutdoor->pSpawnPoints, std::back_inserter(spawns), [] (const SpawnPoint &spawn) {
        return spawn.type == OBJECT_Actor; // TODO(sargism): Treasure needs the item table.
    });
    spawnAtSpawnPoints(pMapTable->pInfos[pMapTable->GetMapInfo(fmt::format("{}.odm", _mapName))], spawns);

    ai_near_actors_targets_pid.resize(engine->config->gameplay.MaxActors.value());
    ai_near_actors_ids.resize(engine->config->gameplay.MaxActors.value());
    Actor::InitializeActors();
}
