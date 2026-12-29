#include "Mm6MapViewer.h"

#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "Engine/Engine.h"
#include "Engine/AssetsManager.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Party.h"
#include "Engine/PartyPlacement.h"
#include "Engine/Timer.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Weather.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Resources/LOD.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Tables/ItemTable.h"

#include "GUI/GUIMessageQueue.h"
#include "GUI/GUIWindow.h"

#include "Io/KeyboardInputHandler.h"

#include "Library/Image/Png.h"
#include "Library/LodFormats/LodFormats.h"
#include "Library/Logger/Logger.h"
#include "Library/Platform/Application/PlatformApplication.h"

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
        ODM_ProcessPartyActions();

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

    pWeather->Initialize();
    pOutdoor->UpdateSunlightVectors();
    MM_INFO("Loaded MM6 map '{}': {} models, {} faces.", _mapName, pOutdoor->pBModels.size(), pOutdoor->faces.size());
}
