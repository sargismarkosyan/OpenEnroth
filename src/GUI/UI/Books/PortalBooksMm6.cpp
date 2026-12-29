#include "PortalBooksMm6.h"

#include <algorithm>
#include <array>
#include <memory>
#include <optional>
#include <string>

#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/Localization.h"
#include "Engine/Party.h"
#include "Engine/PartyPlacement.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/TurnEngine/TurnEngine.h"

#include "GUI/GUIFont.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/UI/UIStatusBar.h"

#include "Io/Mouse.h"

#include "Media/Audio/AudioPlayer.h"

#include "Utility/String/Format.h"

struct TownMm6 {
    MapId map; // Row in MM6's map table.
    Vec3f pos;
    int yaw;
    LstrId name;
    Recti button;
};

static const std::array<TownMm6, 6> towns = {{
    {MapId(15), Vec3f(-9705, -6858, 161), 1536, LstrId(546), Recti(346, 280, 62, 31)}, // New Sorpigal.
    {MapId(14), Vec3f(3489, -14582, 257), 0, LstrId(554), Recti(360, 186, 46, 42)}, // Mist.
    {MapId(10), Vec3f(13146, -9194, 1), 0, LstrId(552), Recti(318, 121, 52, 26)}, // Silver Cove.
    {MapId(8), Vec3f(6991, 13438, 97), 0, LstrId(547), Recti(223, 156, 51, 30)}, // Free Haven.
    {MapId(5), Vec3f(-15079, 12878, 161), 1536, LstrId(549), Recti(113, 150, 51, 33)}, // Blackshire.
    {MapId(7), Vec3f(-9138, 14518, 97), 0, LstrId(551), Recti(192, 81, 54, 30)}, // White Cap.
}};

static constexpr std::array<Pointi, 5> beaconPositions = {{{77, 84}, {297, 84}, {77, 228}, {297, 228}, {187, 155}}};
static constexpr Sizei beaconSize = {92, 68};

static void moveParty(MapId map, Vec3f pos, int yaw, int pitch) {
    if (map != engine->_mm6MapId) {
        startMapTransition(MapDestination(map, PartyPlacement(pos, yaw, pitch, 0)));
        return;
    }
    pParty->pos = pos;
    pParty->uFallStartZ = pos.z;
    pParty->_viewYaw = yaw;
    pParty->_viewPitch = pitch;
}

static void moveToTown(const TownMm6 &town) {
    moveParty(town.map, town.pos, town.yaw, 0);
}

void rememberTownMm6() {
    if (std::ranges::find(towns, engine->_mm6MapId, &TownMm6::map) != towns.end())
        pParty->lastTownMm6 = engine->_mm6MapId;
}

void teleportToLastTownMm6() {
    auto town = std::ranges::find(towns, pParty->lastTownMm6, &TownMm6::map);
    moveToTown(town == towns.end() ? towns[0] : *town);
}

GUIWindow_Mm6TownPortal::GUIWindow_Mm6TownPortal(int casterIndex, int mana) : _casterIndex(casterIndex), _mana(mana) {
    eWindowType = WINDOW_TOWN_PORTAL;
    _map = assets->getIcon("townport");
    for (int i = 0; i < towns.size(); i++)
        CreateButton(fmt::format("TownPortalBook_Marker{}", i), towns[i].button.topLeft(), towns[i].button.size(), BUTTON_TYPE_NORMAL, 0, UIMSG_ClickTownInTP, i);
}

void GUIWindow_Mm6TownPortal::Update() {
    drawBackground(nullptr);
    render->DrawQuad2D(_map, {8, 8});
    render->DrawQuad2D(assets->getIcon("tabexit"), {360, 332});
    DrawTitleText(assets->pFontBookTitle.get(), 0, 22, colorTable.White, localization->str(LSTR_TOWN_PORTAL), 3, pViewport);

    for (const TownMm6 &town : towns)
        if (town.button.contains(mouse->position()))
            engine->_statusBar->setPermanent(LSTR_TOWN_PORTAL_TO_S, localization->str(town.name));
}

void GUIWindow_Mm6TownPortal::clickTown(int index) {
    moveToTown(towns[index]);
    pParty->pCharacters[_casterIndex].SpendMana(_mana);
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 1, 0);
}

GUIWindow_Mm6Beacons::GUIWindow_Mm6Beacons(int casterIndex, int level, Mastery mastery, int mana) :
    _casterIndex(casterIndex), _level(level), _mastery(mastery), _mana(mana) {
    eWindowType = WINDOW_LLOYDS_BEACON;
    _setPage = assets->getIcon("lb_pl_bg");
    _recallPage = assets->getIcon("lb_go_bg");
    _border = assets->getIcon("lb_bordr");
    _beaconCount = mastery >= MASTERY_MASTER ? 5 : mastery == MASTERY_EXPERT ? 3 : 1;

    CreateButton("LloydsBook_Set", {415, 13}, {50, 34}, BUTTON_TYPE_NORMAL, 0, UIMSG_LloydBookFlipButton, 0, INPUT_ACTION_INVALID, localization->str(LSTR_SET_BEACON));
    CreateButton("LloydsBook_Recall", {415, 48}, {50, 34}, BUTTON_TYPE_NORMAL, 0, UIMSG_LloydBookFlipButton, 1, INPUT_ACTION_INVALID, localization->str(LSTR_RECALL_BEACON));
    for (int i = 0; i < _beaconCount; i++)
        CreateButton(fmt::format("LloydsBook_Slot{}", i), beaconPositions[i], beaconSize, BUTTON_TYPE_NORMAL, 0, UIMSG_InstallOrRecallBeacon, i);

    pParty->pCharacters[casterIndex].cleanupBeacons();
}

static std::string remainingTime(const LloydBeacon &beacon) {
    int hours = (beacon.uBeaconTime - pParty->GetPlayingTime()).hours() + 1; // A started hour counts.
    if (hours < 24)
        return fmt::format("{} {}", hours, localization->str(hours == 1 ? LSTR_HOUR : LSTR_HOURS));
    int days = (hours + 23) / 24;
    return fmt::format("{} {}", days, localization->str(days == 1 ? LSTR_DAY_CAPITALIZED : LSTR_DAYS));
}

void GUIWindow_Mm6Beacons::Update() {
    drawBackground(nullptr);
    render->DrawQuad2D(_isRecalling ? _recallPage : _setPage, {47, 16});
    DrawTitleText(assets->pFontBookTitle.get(), 0, 22, colorTable.White, localization->str(_isRecalling ? LSTR_RECALL_BEACON : LSTR_SET_BEACON), 3, pViewport);

    GUIFont *font = assets->pFontBookLloyds.get();
    const Character &character = pParty->pCharacters[_casterIndex];
    for (int i = 0; i < _beaconCount; i++) {
        const std::optional<LloydBeacon> &beacon = character.vBeacons[i];
        if (_isRecalling && !beacon)
            continue;

        Recti rect(beaconPositions[i], beaconSize);
        render->DrawQuad2D(_border, rect.topLeft() - Pointi(2, 2));
        if (beacon) {
            render->DrawQuad2D(beacon->image, rect.topLeft());
            const std::string &name = pMapTable->pInfos[beacon->mapId].name;
            Recti nameRect(rect.x, rect.y - 6 - font->CalcTextHeight(name, rect.w, 0), rect.w, rect.h);
            DrawTitleText(font, 0, 0, colorTable.Black, name, 3, nameRect);
            DrawTitleText(font, 0, 0, colorTable.Black, remainingTime(*beacon), 3, Recti(rect.x, rect.y + rect.h + 4, rect.w, rect.h));
        } else {
            const std::string &text = localization->str(LSTR_AVAILABLE);
            DrawTitleText(font, 0, (rect.h - font->CalcTextHeight(text, rect.w, 0)) / 2, colorTable.Black, text, 3, rect);
        }
    }
    drawHint();
}

void GUIWindow_Mm6Beacons::drawHint() const {
    for (int i = 0; i < _beaconCount; i++) {
        if (!Recti(beaconPositions[i], beaconSize).contains(mouse->position()))
            continue;

        const std::optional<LloydBeacon> &beacon = pParty->pCharacters[_casterIndex].vBeacons[i];
        const std::string &here = pMapTable->pInfos[engine->_mm6MapId].name;
        if (_isRecalling && beacon) {
            engine->_statusBar->setPermanent(LSTR_RECALL_TO_S, pMapTable->pInfos[beacon->mapId].name);
        } else if (!_isRecalling && beacon) {
            engine->_statusBar->setPermanent(LSTR_SET_S_OVER_S, here, pMapTable->pInfos[beacon->mapId].name);
        } else if (!_isRecalling) {
            engine->_statusBar->setPermanent(LSTR_SET_TO_S, here);
        }
    }
}

void GUIWindow_Mm6Beacons::flipPage(bool isRecalling) {
    _isRecalling = isRecalling;
    pAudioPlayer->playUISound(isRecalling ? SOUND_TurnPage2 : SOUND_TurnPage1);
}

void GUIWindow_Mm6Beacons::clickBeacon(int index) {
    Character &character = pParty->pCharacters[_casterIndex];
    if (_isRecalling && !character.vBeacons[index])
        return;

    if (_isRecalling) {
        const LloydBeacon &beacon = *character.vBeacons[index];
        moveParty(beacon.mapId, beacon._partyPos, beacon._partyViewYaw, beacon._partyViewPitch);
    } else {
        character.setBeacon(index, _mastery >= MASTERY_MASTER ? Duration::fromDays(7 * _level) : _mastery == MASTERY_EXPERT ? Duration::fromDays(_level) : Duration::fromHours(_level));
    }

    character.SpendMana(_mana);
    Duration recovery = pSpellDatas[SPELL_MM6_LLOYDS_BEACON].recovery_per_skill[_mastery];
    if (pParty->bTurnBasedModeOn) {
        pParty->pTurnBasedCharacterRecoveryTimes[_casterIndex] = recovery;
        character.SetRecoveryTime(recovery);
        pTurnEngine->ApplyPlayerAction();
    } else {
        character.SetRecoveryTime(debug_combat_recovery_mul * flt_debugrecmod3 * recovery);
    }
    pAudioPlayer->playSpellSound(SPELL_MM6_LLOYDS_BEACON, false, SOUND_MODE_UI);
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 1, 0);
}
