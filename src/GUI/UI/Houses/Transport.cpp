#include "Transport.h"

#include <string>
#include <array>
#include <optional>
#include <utility>
#include <vector>

#include "GUI/UI/UIStatusBar.h"
#include "GUI/GUIFont.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIMessageQueue.h"

#include "Engine/Data/HouseEnumFunctions.h"
#include "Engine/AssetsManager.h"
#include "Engine/Localization.h"
#include "Engine/PartyPlacement.h"
#include "Engine/SaveLoad.h"
#include "Engine/PriceCalculator.h"
#include "Engine/Graphics/Camera.h"
#include "Engine/Objects/NPC.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/Party.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"

#include "Media/Audio/AudioPlayer.h"

#include "Utility/IndexedArray.h"

struct TransportInfo {
    MapId uMapInfoID;
    std::array<unsigned char, 7> pSchedule;
    int uTravelTime; // In days.
    Vec3f arrivalPos;
    int arrival_view_yaw;
    QuestBit uQuestBit; // quest bit required to set for this travel option to be enabled; otherwise 0
    std::optional<LstrId> destinationNameMm6;
};

// 004F09B0
static constexpr std::array<TransportInfo, 35> transportSchedule = {{
//    location name        schedule            days  pos                     yaw   qbit
    { MAP_ERATHIA,         {1, 0, 1, 0, 1, 0, 0}, 2, {-18048,  4636,  833},  1536, QBIT_INVALID }, // for stable
    { MAP_TULAREAN_FOREST, {0, 1, 0, 1, 0, 1, 0}, 2, {-2527,  -6773,  1153}, 896,  QBIT_INVALID },
    { MAP_TATALIA,         {1, 0, 1, 0, 1, 0, 0}, 2, { 4730,  -10580, 320},  1024, QBIT_INVALID },
    { MAP_HARMONDALE,      {0, 1, 0, 1, 0, 1, 0}, 2, {-5692,   11137, 1},    1024, QBIT_INVALID },
    { MAP_DEYJA,           {1, 0, 0, 1, 0, 0, 0}, 3, { 7227,  -16007, 2625}, 640,  QBIT_INVALID },
    { MAP_BRACADA_DESERT,  {0, 0, 1, 0, 0, 1, 0}, 3, { 8923,   17191, 1},    512,  QBIT_INVALID },
    { MAP_AVLEE,           {1, 0, 1, 0, 1, 0, 0}, 3, { 17059,  12331, 512},  1152, QBIT_INVALID },
    { MAP_DEYJA,           {0, 1, 0, 0, 1, 0, 1}, 2, { 7227,  -16007, 2625}, 640,  QBIT_INVALID },
    { MAP_HARMONDALE,      {0, 1, 0, 1, 0, 1, 0}, 2, {-5692,   11137, 1},    1024, QBIT_INVALID },
    { MAP_ERATHIA,         {1, 0, 1, 0, 1, 0, 0}, 3, {-18048,  4636,  833},  1536, QBIT_INVALID },
    { MAP_TULAREAN_FOREST, {0, 1, 0, 1, 0, 1, 0}, 2, {-2527,  -6773,  1153}, 896,  QBIT_INVALID },
    { MAP_ERATHIA,         {1, 0, 1, 0, 1, 0, 1}, 3, {-18048,  4636,  833},  1536, QBIT_INVALID },
    { MAP_HARMONDALE,      {0, 1, 0, 0, 0, 1, 0}, 5, {-5692,   11137, 1},    1024, QBIT_INVALID },
    { MAP_ERATHIA,         {0, 1, 0, 1, 0, 1, 0}, 2, {-18048,  4636,  833},  1536, QBIT_INVALID },
    { MAP_TULAREAN_FOREST, {0, 1, 0, 1, 0, 1, 0}, 3, {-2527,  -6773,  1153}, 896,  QBIT_INVALID },
    { MAP_DEYJA,           {0, 0, 1, 0, 0, 0, 1}, 5, { 7227,  -16007, 2625}, 640,  QBIT_INVALID },
    { MAP_TATALIA,         {0, 1, 0, 1, 0, 1, 0}, 2, {-2183,  -6941,  97},   0,    QBIT_INVALID },
    { MAP_AVLEE,           {1, 0, 0, 0, 1, 0, 0}, 4, { 7913,   9476,  193},  0,    QBIT_INVALID },
    { MAP_EVENMORN_ISLAND, {0, 0, 0, 0, 0, 0, 1}, 7, { 15616,  6390,  193},  1536, QBIT_EVENMORN_MAP_GIVEN },
    { MAP_BRACADA_DESERT,  {0, 0, 1, 0, 0, 0, 0}, 6, { 19171, -19722, 193},  1024, QBIT_INVALID },
    { MAP_AVLEE,           {0, 1, 0, 1, 0, 1, 0}, 3, { 7913,   9476,  193},  0,    QBIT_INVALID },
    { MAP_BRACADA_DESERT,  {1, 0, 1, 0, 0, 0, 0}, 6, { 19171, -19722, 193},  1024, QBIT_INVALID },
    { MAP_TATALIA,         {1, 0, 1, 0, 1, 0, 0}, 4, {-2183,  -6941,  97},   0,    QBIT_INVALID },
    { MAP_TULAREAN_FOREST, {0, 0, 0, 0, 0, 1, 0}, 6, {-709,   -14087, 193},  1024, QBIT_INVALID }, // for boat
    { MAP_ERATHIA,         {0, 0, 0, 0, 0, 0, 1}, 6, {-10471,  13497, 193},  1536, QBIT_INVALID },
    { MAP_EVENMORN_ISLAND, {0, 1, 0, 1, 0, 0, 0}, 1, { 15616,  6390,  193},  1536, QBIT_EVENMORN_MAP_GIVEN },
    { MAP_BRACADA_DESERT,  {0, 1, 0, 1, 0, 0, 0}, 1, { 19171, -19722, 193},  1024, QBIT_INVALID },
    { MAP_ERATHIA,         {0, 1, 0, 1, 0, 1, 0}, 2, {-10471,  13497, 193},  1536, QBIT_INVALID },
    { MAP_BRACADA_DESERT,  {1, 0, 1, 0, 0, 0, 0}, 4, { 19171, -19722, 193},  1024, QBIT_INVALID },
    { MAP_EVENMORN_ISLAND, {0, 0, 0, 0, 0, 0, 1}, 5, { 15616,  6390,  193},  1536, QBIT_EVENMORN_MAP_GIVEN },
    { MAP_AVLEE,           {0, 0, 0, 0, 1, 0, 0}, 5, { 7913,   9476,  193},  0,    QBIT_INVALID },
    { MAP_ERATHIA,         {0, 1, 0, 0, 0, 1, 0}, 4, {-10471,  13497, 193},  1536, QBIT_INVALID },
    { MAP_TULAREAN_FOREST, {1, 0, 1, 0, 1, 0, 0}, 3, {-709,   -14087, 193},  1024, QBIT_INVALID },
    { MAP_TATALIA,         {0, 0, 0, 1, 0, 0, 0}, 5, {-2183,  -6941,  97},   0,    QBIT_INVALID },
    { MAP_ARENA,           {0, 0, 0, 0, 0, 0, 1}, 4, { 3844,   2906,  193},  512,  QBIT_INVALID }
}};

static constexpr IndexedArray<std::array<int, 4>, HOUSE_FIRST_TRANSPORT, HOUSE_LAST_TRANSPORT> transportRoutes = {
    {HOUSE_STABLE_HARMONDALE,       { 0, 1, 1, 34 }},
    {HOUSE_STABLE_ERATHIA,          { 2, 3, 4, 5 }},
    {HOUSE_STABLE_TULAREAN_FOREST,  { 6, 7, 8, 8 }},
    {HOUSE_STABLE_DEYJA,            { 9, 10, 10, 10 }},
    {HOUSE_STABLE_BRACADA_DESERT,   { 11, 11, 12, 12 }},
    {HOUSE_STABLE_TATALIA,          { 13, 13, 13, 13 }},
    {HOUSE_STABLE_AVLEE,            { 14, 14, 15, 15 }},
    {HOUSE_61,                      { 255, 255, 255, 255 }},
    {HOUSE_62,                      { 255, 255, 255, 255 }},
    {HOUSE_BOAT_EMERALD_ISLAND,     { 255, 255, 255, 255 }},
    {HOUSE_BOAT_ERATHIA,            { 16, 17, 18, 19 }},
    {HOUSE_BOAT_TULAREAN_FOREST,    { 18, 20, 21, 21 }},
    {HOUSE_BOAT_BRACADA_DESERT,     { 22, 23, 24, 25 }},
    {HOUSE_BOAT_EVENMORN_ISLAND,    { 22, 22, 23, 23 }},
    {HOUSE_68,                      { 255, 255, 255, 255 }},
    {HOUSE_BOAT_TATALIA,            { 27, 28, 29, 30 }},
    {HOUSE_BOAT_AVLEE,              { 31, 32, 33, 33 }},
    {HOUSE_71,                      { 24, 24, 24, 24 }},
    {HOUSE_72,                      { 255, 255, 255, 255 }},
    {HOUSE_73,                      { 255, 255, 255, 255 }}
};

static constexpr std::array<TransportInfo, 36> transportScheduleMm6 = {{ // MM6.exe 0x4C3F20.
    { static_cast<MapId>(12), {1, 0, 1, 0, 1, 0, 0}, 2, {14317, 2696, 96}, 1024, static_cast<QuestBit>(0), static_cast<LstrId>(545) },
    { static_cast<MapId>(15), {1, 0, 1, 0, 1, 0, 0}, 2, {-10464, -9386, 161}, 0, static_cast<QuestBit>(0), static_cast<LstrId>(546) },
    { static_cast<MapId>(8), {0, 1, 0, 0, 0, 1, 0}, 4, {5010, 13225, 161}, 1536, static_cast<QuestBit>(178), static_cast<LstrId>(547) },
    { static_cast<MapId>(52), {0, 0, 0, 0, 0, 0, 1}, 1, {3833, 2913, 193}, 512, static_cast<QuestBit>(0), static_cast<LstrId>(548) },
    { static_cast<MapId>(5), {1, 0, 0, 1, 0, 0, 0}, 3, {-14595, 14450, 97}, 1024, static_cast<QuestBit>(0), static_cast<LstrId>(549) },
    { static_cast<MapId>(4), {0, 1, 0, 0, 1, 0, 0}, 3, {5627, -18515, 256}, 512, static_cast<QuestBit>(0), static_cast<LstrId>(550) },
    { static_cast<MapId>(7), {0, 0, 1, 0, 0, 1, 0}, 3, {-4444, 14865, 97}, 512, static_cast<QuestBit>(0), static_cast<LstrId>(551) },
    { static_cast<MapId>(10), {1, 0, 0, 1, 0, 0, 0}, 4, {7293, -6558, 225}, 512, static_cast<QuestBit>(0), static_cast<LstrId>(552) },
    { static_cast<MapId>(12), {0, 1, 0, 0, 1, 0, 0}, 4, {14317, 2696, 96}, 1024, static_cast<QuestBit>(0), static_cast<LstrId>(545) },
    { static_cast<MapId>(9), {0, 0, 1, 0, 0, 1, 0}, 5, {-18439, 8569, 256}, 0, static_cast<QuestBit>(0), static_cast<LstrId>(553) },
    { static_cast<MapId>(8), {1, 0, 0, 0, 1, 0, 0}, 5, {5010, 13225, 161}, 1536, static_cast<QuestBit>(0), static_cast<LstrId>(547) },
    { static_cast<MapId>(8), {1, 0, 0, 0, 1, 0, 0}, 4, {5010, 13225, 161}, 1536, static_cast<QuestBit>(0), static_cast<LstrId>(547) },
    { static_cast<MapId>(8), {1, 0, 0, 1, 0, 0, 0}, 3, {5010, 13225, 161}, 1536, static_cast<QuestBit>(0), static_cast<LstrId>(547) },
    { static_cast<MapId>(8), {0, 0, 1, 0, 0, 1, 0}, 3, {5010, 13225, 161}, 1536, static_cast<QuestBit>(0), static_cast<LstrId>(547) },
    { static_cast<MapId>(8), {0, 1, 0, 0, 1, 0, 0}, 3, {5010, 13225, 161}, 1536, static_cast<QuestBit>(0), static_cast<LstrId>(547) },
    { static_cast<MapId>(14), {0, 1, 0, 1, 0, 1, 0}, 3, {-4225, -14604, 177}, 0, static_cast<QuestBit>(0), static_cast<LstrId>(554) },
    { static_cast<MapId>(15), {0, 1, 0, 1, 0, 1, 0}, 2, {1536, -10212, 161}, 1024, static_cast<QuestBit>(0), static_cast<LstrId>(546) },
    { static_cast<MapId>(14), {1, 0, 1, 0, 1, 0, 0}, 2, {-4225, -14604, 177}, 0, static_cast<QuestBit>(0), static_cast<LstrId>(554) },
    { static_cast<MapId>(11), {0, 1, 0, 0, 1, 0, 0}, 3, {6923, 11118, 161}, 512, static_cast<QuestBit>(0), static_cast<LstrId>(158) },
    { static_cast<MapId>(15), {0, 0, 0, 0, 0, 0, 1}, 2, {19889, -17320, 1}, 768, static_cast<QuestBit>(168), static_cast<LstrId>(556) },
    { static_cast<MapId>(15), {0, 0, 0, 0, 0, 0, 1}, 14, {15953, 13520, 1}, 1544, static_cast<QuestBit>(168), static_cast<LstrId>(556) },
    { static_cast<MapId>(3), {1, 1, 1, 1, 1, 1, 1}, 21, {-18486, -20342, 1}, 256, static_cast<QuestBit>(168), static_cast<LstrId>(557) },
    { static_cast<MapId>(12), {1, 0, 1, 0, 1, 0, 0}, 2, {21141, 8191, 192}, 1024, static_cast<QuestBit>(0), static_cast<LstrId>(545) },
    { static_cast<MapId>(10), {1, 0, 0, 1, 0, 0, 0}, 3, {4515, -11489, 177}, 0, static_cast<QuestBit>(179), static_cast<LstrId>(552) },
    { static_cast<MapId>(11), {0, 1, 0, 1, 0, 1, 0}, 2, {6923, 11118, 161}, 512, static_cast<QuestBit>(0), static_cast<LstrId>(158) },
    { static_cast<MapId>(14), {1, 0, 0, 1, 0, 1, 0}, 3, {-4225, -14604, 177}, 0, static_cast<QuestBit>(0), static_cast<LstrId>(554) },
    { static_cast<MapId>(8), {0, 1, 0, 0, 1, 0, 0}, 3, {14745, 12793, 177}, 1024, static_cast<QuestBit>(0), static_cast<LstrId>(547) },
    { static_cast<MapId>(13), {0, 0, 1, 0, 0, 0, 0}, 1, {6399, 8992, 177}, 0, static_cast<QuestBit>(0), static_cast<LstrId>(559) },
    { static_cast<MapId>(14), {1, 0, 0, 1, 0, 0, 0}, 4, {-4225, -14604, 177}, 0, static_cast<QuestBit>(0), static_cast<LstrId>(554) },
    { static_cast<MapId>(10), {0, 1, 0, 1, 0, 0, 0}, 3, {4515, -11489, 177}, 0, static_cast<QuestBit>(0), static_cast<LstrId>(552) },
    { static_cast<MapId>(12), {0, 0, 1, 0, 0, 0, 0}, 5, {21141, 8191, 192}, 1024, static_cast<QuestBit>(0), static_cast<LstrId>(545) },
    { static_cast<MapId>(13), {0, 0, 0, 1, 0, 0, 0}, 2, {-1726, -4024, 177}, 1536, static_cast<QuestBit>(0), static_cast<LstrId>(560) },
    { static_cast<MapId>(13), {0, 0, 0, 0, 0, 1, 0}, 1, {6399, 8992, 177}, 0, static_cast<QuestBit>(0), static_cast<LstrId>(559) },
    { static_cast<MapId>(10), {1, 0, 0, 0, 0, 0, 0}, 2, {4515, -11489, 177}, 0, static_cast<QuestBit>(0), static_cast<LstrId>(552) },
    { static_cast<MapId>(11), {1, 0, 1, 0, 0, 0, 0}, 1, {875, 3945, 161}, 1024, static_cast<QuestBit>(0), static_cast<LstrId>(555) },
    { static_cast<MapId>(12), {0, 1, 0, 1, 0, 0, 0}, 4, {21141, 8191, 192}, 1024, static_cast<QuestBit>(0), static_cast<LstrId>(545) }
}};

static constexpr IndexedArray<std::array<int, 4>, static_cast<HouseId>(48), static_cast<HouseId>(68)> transportRoutesMm6 = { // MM6.exe 0x4C43A0.
    {static_cast<HouseId>(48), {0, 0, 0, 255}},
    {static_cast<HouseId>(49), {1, 2, 3, 255}},
    {static_cast<HouseId>(50), {4, 5, 6, 255}},
    {static_cast<HouseId>(51), {7, 8, 9, 255}},
    {static_cast<HouseId>(52), {10, 10, 10, 255}},
    {static_cast<HouseId>(53), {11, 11, 11, 255}},
    {static_cast<HouseId>(54), {12, 12, 12, 255}},
    {static_cast<HouseId>(55), {13, 13, 13, 255}},
    {static_cast<HouseId>(56), {14, 14, 14, 255}},
    {static_cast<HouseId>(57), {15, 15, 15, 255}},
    {static_cast<HouseId>(58), {16, 17, 18, 255}},
    {static_cast<HouseId>(59), {19, 20, 21, 255}},
    {static_cast<HouseId>(60), {22, 23, 24, 255}},
    {static_cast<HouseId>(61), {25, 26, 27, 255}},
    {static_cast<HouseId>(62), {28, 29, 30, 255}},
    {static_cast<HouseId>(63), {31, 31, 31, 255}},
    {static_cast<HouseId>(64), {32, 32, 32, 255}},
    {static_cast<HouseId>(65), {33, 33, 33, 255}},
    {static_cast<HouseId>(66), {34, 34, 34, 255}},
    {static_cast<HouseId>(67), {35, 35, 35, 255}},
    {static_cast<HouseId>(68), {1, 0, 20, 255}}
};

static constexpr QuestBit QBIT_MM6_FIX_STABLE_PRICES = static_cast<QuestBit>(116);
static constexpr QuestBit QBIT_MM6_STABLE_PRICES_FIXED = static_cast<QuestBit>(117);
static constexpr int FIRST_STABLE_VISITED_QBIT_MM6 = 147;
static constexpr int STABLES_MM6 = 9;

static const TransportInfo &transportInfo(int routeId) {
    return engine->resources()->isMm6() ? transportScheduleMm6[routeId] : transportSchedule[routeId];
}

static MapId currentMap() {
    return engine->resources()->isMm6() ? engine->_mm6MapId : engine->_currentLoadedMapId;
}

static const std::array<int, 4> &routesFrom(HouseId houseId) {
    return engine->resources()->isMm6() ? transportRoutesMm6[houseId] : transportRoutes[houseId];
}

/**
 * @param stable                        Stable in MM6.
 * @return                              Quest bit that is set after asking the stable to fix its prices.
 */
static QuestBit stableVisitedBit(HouseId stable) {
    return static_cast<QuestBit>(FIRST_STABLE_VISITED_QBIT_MM6 + std::to_underlying(stable) - 48);
}

void GUIWindow_Transport::mainDialogue() {
    Recti travel_window = this->frameRect;
    travel_window.x = SIDE_TEXT_BOX_POS_X;
    travel_window.w = SIDE_TEXT_BOX_WIDTH;

    assert(pParty->hasActiveCharacter());

    if (!checkIfPlayerCanInteract())
        return;

    std::vector<std::string> optionsText;
    int price = PriceCalculator::transportCostForPlayer(&pParty->activeCharacter(), houseTable[houseId()]);
    std::string travelCost = localization->format(LSTR_TRAVEL_COST_D_GOLD, price);
    int startingOffset = assets->pFontArrus->CalcTextHeight(travelCost, travel_window.w, 0) + (assets->pFontArrus->GetHeight() - 3) + 146;
    int lastsched = 255;
    bool hasActiveRoute = false;

    for (int schedule_id : routesFrom(houseId())) {
        bool routeActive = false;

        if (schedule_id != 255 && (lastsched != schedule_id)) {
            routeActive = transportInfo(schedule_id).pSchedule[pParty->uCurrentDayOfMonth % 7];
        }

        lastsched = schedule_id;

        if (routeActive && (transportInfo(schedule_id).uQuestBit == QBIT_INVALID || pParty->_questBits[transportInfo(schedule_id).uQuestBit])) {
            int travel_time = getTravelTimeTransportDays(schedule_id);
            std::optional<LstrId> name = transportInfo(schedule_id).destinationNameMm6;
            const std::string &destination = name ? localization->str(*name) : pMapTable->pInfos[transportInfo(schedule_id).uMapInfoID].name;
            optionsText.push_back(localization->format(LSTR_D_DAYS_TO_S, travel_time, destination));
            hasActiveRoute = true;
        } else {
            optionsText.push_back("");
        }
    }

    if (canFixPrices()) {
        optionsText.push_back(pNPCTopics[99].pTopic);
        hasActiveRoute = true;
    }

    if (hasActiveRoute) {
        DrawTitleText(assets->pFontArrus.get(), 0, 146, colorTable.White, travelCost, 3, travel_window);
        drawOptions(optionsText, colorTable.PaleCanary, startingOffset, true);
    } else {
        int textHeight = assets->pFontArrus->CalcTextHeight(localization->str(LSTR_SORRY_COME_BACK_ANOTHER_DAY), travel_window.w, 0);
        int vertMargin = (SIDE_TEXT_BOX_BODY_TEXT_HEIGHT - textHeight) / 2 + SIDE_TEXT_BOX_BODY_TEXT_OFFSET;
        DrawTitleText(assets->pFontArrus.get(), 0, vertMargin, colorTable.White, localization->str(LSTR_SORRY_COME_BACK_ANOTHER_DAY), 3, travel_window);
        drawOptions(optionsText, colorTable.PaleCanary); // Hides the buttons.
    }
}

void GUIWindow_Transport::transportDialogue() {
    if (_departureTime) {
        if (platform->tickCount() >= *_departureTime) {
            depart();
            houseDialogueGoBackToTop();
            engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
        }
        return;
    }

    int pPrice = PriceCalculator::transportCostForPlayer(&pParty->activeCharacter(), houseTable[houseId()]);

    if (pParty->GetGold() < pPrice) {
        engine->_statusBar->setEvent(LSTR_YOU_DONT_HAVE_ENOUGH_GOLD);
        playHouseSound(houseId(), HOUSE_SOUND_TRANSPORT_NOT_ENOUGH_GOLD);
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 1, 0);
        return;
    }

    int choice_id = std::to_underlying(_currentDialogue) - std::to_underlying(DIALOGUE_TRANSPORT_SCHEDULE_1);
    int routeId = routesFrom(houseId())[choice_id];
    const TransportInfo *pTravel = &transportInfo(routeId);

    if (pTravel->pSchedule[pParty->uCurrentDayOfMonth % 7]) {
        if (currentMap() != pTravel->uMapInfoID)
            autoSave();

        pParty->TakeGold(pPrice);
        playHouseSound(houseId(), HOUSE_SOUND_TRANSPORT_TRAVEL);

        SpeechId pSpeech;
        if (buildingType() == HOUSE_TYPE_BOAT) {
            pSpeech = SPEECH_TRAVEL_BOAT;
        } else {
            pSpeech = SPEECH_TRAVEL_HORSE;
        }

        pParty->activeCharacter().playReaction(pSpeech);
        _routeId = routeId;
        int64_t delay = houseSoundLengthMs(houseId(), HOUSE_SOUND_TRANSPORT_TRAVEL);
        if (engine->resources()->isMm6())
            delay = buildingType() == HOUSE_TYPE_BOAT ? 2500 : 1500;
        _departureTime = platform->tickCount() + delay;
        return;
    }

    pAudioPlayer->playUISound(SOUND_error);
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
}

void GUIWindow_Transport::depart() {
    const TransportInfo &route = transportInfo(_routeId);
    _departureTime.reset();
    restAndHeal(Duration::fromDays(getTravelTimeTransportDays(_routeId)));

    if (currentMap() != route.uMapInfoID) {
        engine->_pendingTransition = MapDestination(route.uMapInfoID, PartyPlacement(route.arrivalPos, route.arrival_view_yaw, 0, 0));
        engineFlags |= ENGINE_SKIP_NEXT_WORLD_UPDATE;
        uGameState = GAME_STATE_CHANGE_LOCATION;
    } else {
        pCamera3D->_viewYaw = 0;
        pParty->pos = route.arrivalPos;
        pParty->uFallStartZ = pParty->pos.z;
        pParty->_viewPitch = 0;
        pParty->_viewYaw = route.arrival_view_yaw;
    }
}

void GUIWindow_Transport::houseSpecificDialogue() {
    assert(pParty->hasActiveCharacter());

    switch (_currentDialogue) {
      case DIALOGUE_MAIN:
        mainDialogue();
        break;
      case DIALOGUE_TRANSPORT_SCHEDULE_1:
      case DIALOGUE_TRANSPORT_SCHEDULE_2:
      case DIALOGUE_TRANSPORT_SCHEDULE_3:
      case DIALOGUE_TRANSPORT_SCHEDULE_4:
        transportDialogue();
        break;
      case DIALOGUE_TRANSPORT_FIX_PRICES:
        fixPrices();
        break;
      default:
        break;
    }

    if (!_reply.empty())
        DrawDialoguePanel(_reply);
}

void GUIWindow_Transport::updateDialogueOnEscape() {
    if (_departureTime)
        return; // The party has paid and can't go back to the menu.
    GUIWindow_House::updateDialogueOnEscape();
}

void GUIWindow_Transport::houseDialogueOptionSelected(DialogueId option) {
    _reply.clear();
    _currentDialogue = option;
}

std::vector<DialogueId> GUIWindow_Transport::listDialogueOptions() {
    switch (_currentDialogue) {
      case DIALOGUE_MAIN:
        if (canFixPrices())
            return {DIALOGUE_TRANSPORT_SCHEDULE_1, DIALOGUE_TRANSPORT_SCHEDULE_2, DIALOGUE_TRANSPORT_SCHEDULE_3, DIALOGUE_TRANSPORT_SCHEDULE_4, DIALOGUE_TRANSPORT_FIX_PRICES};
        return {DIALOGUE_TRANSPORT_SCHEDULE_1, DIALOGUE_TRANSPORT_SCHEDULE_2, DIALOGUE_TRANSPORT_SCHEDULE_3, DIALOGUE_TRANSPORT_SCHEDULE_4};
      default:
        return {};
    }
}

void GUIWindow_Transport::fixPrices() {
    pParty->_questBits.set(stableVisitedBit(houseId()));
    bool allVisited = true;
    for (int i = 0; i < STABLES_MM6; i++)
        allVisited &= pParty->_questBits[static_cast<QuestBit>(FIRST_STABLE_VISITED_QBIT_MM6 + i)];
    if (allVisited)
        pParty->_questBits.set(QBIT_MM6_STABLE_PRICES_FIXED);
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 1, 0);
    _reply = pNPCTopics[135].pText;
}

bool GUIWindow_Transport::canFixPrices() const {
    return engine->resources()->isMm6() && buildingType() == HOUSE_TYPE_STABLE && pParty->_questBits[QBIT_MM6_FIX_STABLE_PRICES] &&
        !pParty->_questBits[stableVisitedBit(houseId())];
}

int GUIWindow_Transport::getTravelTimeTransportDays(int schedule_id) {
    int travel_time = transportInfo(schedule_id).uTravelTime;
    if (buildingType() == HOUSE_TYPE_BOAT) {
        if (CheckHiredNPCSpeciality(NPC_PROFESSION_SAILOR))
            travel_time -= 2;
        if (CheckHiredNPCSpeciality(NPC_PROFESSION_NAVIGATOR))
            travel_time -= 3;
        if (CheckHiredNPCSpeciality(NPC_PROFESSION_PIRATE))
            travel_time -= 2;
    } else {
        if (CheckHiredNPCSpeciality(NPC_PROFESSION_HORSEMAN))
            travel_time -= 2;
    }
    if (CheckHiredNPCSpeciality(NPC_PROFESSION_EXPLORER))
        travel_time -= 1;
    if (travel_time < 1)
        travel_time = 1;
    return travel_time;
}

bool isTravelAvailable(HouseId houseId) {
    for (int schedule : routesFrom(houseId)) {
        if (schedule == 255)
            continue;
        if (transportInfo(schedule).pSchedule[pParty->uCurrentDayOfMonth % 7] &&
            (transportInfo(schedule).uQuestBit == QBIT_INVALID || pParty->_questBits[transportInfo(schedule).uQuestBit]))
            return true;
    }
    return false;
}
