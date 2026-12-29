#include "UIGameMm6.h"

#include <algorithm>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/Graphics/TurnBasedOverlay.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/Localization.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/NPC.h"
#include "Engine/Party.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/SpellFxRenderer.h"
#include "Engine/Tables/PortraitFrameTable.h"
#include "Engine/Timer.h"

#include "GUI/GUIButton.h"
#include "GUI/UI/UICharacter.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UIStatusBar.h"
#include "GUI/Widgets/MinimapWidget.h"

#include "Io/KeyboardInputHandler.h"

#include "Utility/String/Format.h"

// Everything below is at the same place as in MM6.exe.
static constexpr std::array<int, 4> PORTRAIT_X = {22, 135, 248, 361}; // The 4th is at 360 in MM6.exe, off center in its stone frame.
static constexpr std::array<int, 4> BARS_X = {93, 206, 319, 431};
static constexpr std::array<int, 4> SELECTION_X = {50, 163, 276, 389}; // Center of the ring.
static constexpr std::array<InputAction, 4> SELECT_ACTIONS = {INPUT_ACTION_SELECT_CHAR_1, INPUT_ACTION_SELECT_CHAR_2, INPUT_ACTION_SELECT_CHAR_3, INPUT_ACTION_SELECT_CHAR_4};
static constexpr int PORTRAIT_Y = 383;
static constexpr int SELECTION_BOTTOM = 467;

struct BuffMarker {
    PartyBuff buff;
    std::string_view sprite;
    Pointi bottomCenter;
};

static constexpr std::array<BuffMarker, 7> BUFF_MARKERS = {{
    {PARTY_BUFF_FEATHER_FALL, "i1_fall", {500, 254}},
    {PARTY_BUFF_RESIST_FIRE, "i2_fire", {521, 254}},
    {PARTY_BUFF_RESIST_AIR, "i3_ltng", {543, 254}},
    {PARTY_BUFF_RESIST_WATER, "i4_cold", {567, 254}},
    {PARTY_BUFF_RESIST_BODY, "i5_poisn", {588, 254}},
    {PARTY_BUFF_RESIST_MIND, "i6_magic", {610, 254}},
    {PARTY_BUFF_WIZARD_EYE, "wizeye", {556, 30}},
}};

/**
 * Draws a health or a mana bar.
 *
 * @param image                         Picture of the bar. Pictures of low health are cut to the height that they are
 *                                      used for.
 * @param x                             Left side of the bar.
 * @param ratio                         How full the bar is, from 0 to 1.
 */
static void drawBar(const std::shared_ptr<GraphicsImage> &image, int x, float ratio) {
    int bottom = PORTRAIT_Y + game_ui_bar_green->height();
    int height = game_ui_bar_green->height() * std::min(ratio, 1.0f);
    if (height <= 0)
        return;

    render->SetUIClipRect(Recti(x, bottom - height, image->width(), height));
    render->DrawQuad2D(image, {x, bottom - image->height()});
    render->ResetUIClipRect();
}

/**
 * @param name                          Name of the picture.
 * @return                              The picture, with everything that is black in 16-bit color transparent.
 */
static std::shared_ptr<GraphicsImage> loadBlackKeyedIcon(std::string_view name) {
    RgbaImage image = engine->resources()->icon(name);
    for (Color &pixel : image.pixels())
        if (pixel.r < 8 && pixel.g < 4 && pixel.b < 8)
            pixel = Color();
    return GraphicsImage::Create(std::move(image));
}

static int shooterTargetId = -1; // Last monster that the party hit.
static Duration shooterTargetEndTime;

void showShooterTargetMm6(int actorId) {
    shooterTargetId = actorId;
    shooterTargetEndTime = animTimer->time() + Duration::fromRealtimeMilliseconds(1500);
}

void createMm6CharacterButtons(GUIWindow *window) {
    for (int i = 0; i < 4; i++) {
        window->CreateButton(fmt::format("Game_Character{}", i + 1), {PORTRAIT_X[i], PORTRAIT_Y}, {59, 79}, BUTTON_TYPE_CHARACTER,
                             UIMSG_ShowStatus_Player, UIMSG_SelectCharacter, i, SELECT_ACTIONS[i]);
        window->CreateButton({BARS_X[i] - 3, 378}, {21, 89}, BUTTON_TYPE_NORMAL, UIMSG_ShowStatus_ManaHP, UIMSG_0, i + 1);
    }
}

void drawMm6SelectionRing(int centerX, int bottom) {
    drawSprite2D(pSpriteFrameTable->FastFindSprite("aframe1"), animTimer->time(), {centerX, bottom});
}

GUIWindow_Mm6Game::GUIWindow_Mm6Game() : GUIWindow(WINDOW_GAME_UI, {0, 0}, render->GetRenderDimensions()) {
    for (int i = 0; i < 4; i++)
        _minimapFrames[i] = assets->getIcon(fmt::format("tap{}", i + 1));
    _border1 = assets->getIcon("border1.pcx");
    _border2 = assets->getIcon("border2.pcx");
    _border3 = assets->getIcon("border3");
    _border4 = assets->getIcon("border4");
    _border5 = loadBlackKeyedIcon("border5");
    _border6 = loadBlackKeyedIcon("border6");
    for (int i = 0; i < 8; i++)
        game_ui_minimap_dirs[i] = assets->getIcon(fmt::format("mapdir{}", i + 1));
    game_ui_minimap_compass = assets->getIcon("compass");
    game_ui_statusbar = assets->getIcon("footer");
    ui_exit_cancel_button_background = assets->getIcon("buttesc1");
    ui_buttdesc2 = assets->getIcon("buttesc2");
    ui_buttyes2 = assets->getIcon("buttyes2");
    ui_leather_mm7 = assets->getIcon("leather");
    ui_character_inventory_background = assets->getIcon("fr_inven");
    game_ui_bar_green = assets->getIcon("hitsfull");
    game_ui_bar_yellow = assets->getIcon("hitshalf");
    game_ui_bar_red = assets->getIcon("hitsqtr");
    game_ui_bar_blue = assets->getIcon("manafull");
    game_ui_monster_hp_background = assets->getIcon("mhp_bg");
    game_ui_monster_hp_border_left = assets->getIcon("mhp_capl");
    game_ui_monster_hp_border_right = assets->getIcon("mhp_capr");
    game_ui_monster_hp_green = assets->getIcon("mhp_grn");
    game_ui_monster_hp_red = assets->getIcon("mhp_red");
    game_ui_monster_hp_yellow = assets->getIcon("mhp_yel");
    game_ui_player_alert_green = assets->getIcon("buttgem");
    game_ui_player_alert_yellow = assets->getIcon("buttyel");
    game_ui_player_alert_red = assets->getIcon("buttred");

    CreateButton("Game_Viewport", {7, 8}, {460, 343}, BUTTON_TYPE_NORMAL, 0, UIMSG_MouseLeftClickInGame, 0);
    CreateCharacterButtons();

    CreateButton("Game_Hireling1", {491, 149}, {64, 74}, BUTTON_TYPE_NORMAL, 0, UIMSG_StartHireling1Dialogue, 0, INPUT_ACTION_SELECT_NPC_1);
    CreateButton("Game_Hireling2", {561, 149}, {64, 74}, BUTTON_TYPE_NORMAL, 0, UIMSG_StartHireling2Dialogue, 0, INPUT_ACTION_SELECT_NPC_2);
    _previousHirelingArrow = assets->getIcon("NPC_LDN");
    _nextHirelingArrow = assets->getIcon("NPC_RDN");
    CreateButton({474, 174}, {14, 25}, BUTTON_TYPE_NORMAL, 0, UIMSG_ScrollNPCPanel, 0);
    CreateButton({626, 174}, {14, 25}, BUTTON_TYPE_NORMAL, 0, UIMSG_ScrollNPCPanel, 1);
    pBtn_Quests = CreateButton({495, 270}, {31, 72}, BUTTON_TYPE_NORMAL, 0, UIMSG_OpenQuestBook, 0, INPUT_ACTION_OPEN_QUESTS, localization->str(LSTR_CURRENT_QUESTS), {assets->getIcon("buttbk1")});
    pBtn_Autonotes = CreateButton({526, 270}, {31, 71}, BUTTON_TYPE_NORMAL, 0, UIMSG_OpenAutonotes, 0, INPUT_ACTION_OPEN_AUTONOTES, localization->str(LSTR_AUTO_NOTES), {assets->getIcon("buttbk2")});
    pBtn_Maps = CreateButton({557, 270}, {32, 71}, BUTTON_TYPE_NORMAL, 0, UIMSG_OpenMapBook, 0, INPUT_ACTION_OPEN_MAP, localization->str(LSTR_MAPS), {assets->getIcon("buttbk3")});
    pBtn_Calendar = CreateButton({588, 270}, {31, 71}, BUTTON_TYPE_NORMAL, 0, UIMSG_OpenCalendar, 0, INPUT_ACTION_OPEN_CALENDAR, localization->str(LSTR_CALENDAR), {assets->getIcon("buttbk4")});
    pBtn_CastSpell = CreateButton("Game_CastSpell", {491, 399}, {30, 61}, BUTTON_TYPE_NORMAL, 0, UIMSG_SpellBookWindow, 0, INPUT_ACTION_OPEN_SPELLBOOK, localization->str(LSTR_CAST_SPELL),
                                  {assets->getIcon("buttcast")});
    pBtn_Rest = CreateButton("Game_Rest", {525, 399}, {30, 61}, BUTTON_TYPE_NORMAL, 0, UIMSG_RestWindow, 0, INPUT_ACTION_REST, localization->str(LSTR_REST), {assets->getIcon("buttcamp")});
    pBtn_QuickReference = CreateButton("Game_QuickReference", {560, 399}, {30, 61}, BUTTON_TYPE_NORMAL, 0, UIMSG_QuickReference, 0, INPUT_ACTION_OPEN_QUICK_REFERENCE,
                                       localization->str(LSTR_QUICK_REFERENCE), {assets->getIcon("buttref")});
    CreateButton("Game_Options", {594, 399}, {30, 61}, BUTTON_TYPE_NORMAL, 0, UIMSG_GameMenuButton, 0, INPUT_ACTION_INVALID, localization->str(LSTR_GAME_OPTIONS));

    CreateButton("Game_ZoomOut", {485, 25}, {34, 34}, BUTTON_TYPE_NORMAL, 0, UIMSG_ClickZoomOutBtn, 0, INPUT_ACTION_ZOOM_OUT, localization->str(LSTR_ZOOM_OUT));
    CreateButton("Game_ZoomIn", {578, 25}, {34, 34}, BUTTON_TYPE_NORMAL, 0, UIMSG_ClickZoomInBtn, 0, INPUT_ACTION_ZOOM_IN, localization->str(LSTR_ZOOM_IN));
    CreateButton({481, 0}, {153, 146}, BUTTON_TYPE_NORMAL, UIMSG_ShowStatus_DateTime, UIMSG_0, 0);
    CreateButton({484, 355}, {30, 38}, BUTTON_TYPE_NORMAL, UIMSG_ShowStatus_Food, UIMSG_0, 0);
    CreateButton({603, 354}, {28, 32}, BUTTON_TYPE_NORMAL, UIMSG_ShowStatus_Funds, UIMSG_0, 0);
}

void GUIWindow_Mm6Game::Update() {
    if (GetCurrentMenuID() != MENU_NONE || uCurrentlyLoadedLevelType == LEVEL_NULL)
        return;

    pParty->updateCharactersAndHirelingsEmotions();

    render->ResetUIClipRect();
    drawFrame();
    drawHirelings();
    for (const BuffMarker &marker : BUFF_MARKERS)
        if (pParty->pPartyBuffs[marker.buff].Active())
            drawSprite2D(pSpriteFrameTable->FastFindSprite(marker.sprite), animTimer->time(), marker.bottomCenter);
    engine->_statusBar->draw();
    for (int i = 0; i < 4; i++)
        drawCharacter(i);

    if (pParty->hasActiveCharacter())
        drawMm6SelectionRing(SELECTION_X[pParty->activeCharacterIndex()], SELECTION_BOTTOM);

    engine->spell_fx_renedrer->DrawPlayerBuffAnims();
    turnBasedOverlay.draw();
    if (keyboardInputHandler->isShooting())
        drawShooterTarget();
}

void GUIWindow_Mm6Game::drawFrame() {
    render->DrawQuad2D(_border3, {0, 0});
    render->DrawQuad2D(_border4, {0, 8});
    render->DrawQuad2D(_border1, {468, 141});
    render->DrawQuad2D(_border2, {0, 371});
    render->DrawQuad2D(_border5, {7, 8});
    render->DrawQuad2D(_border6, {461, 8});

    int hour = pParty->uCurrentHour;
    game_ui_minimap_frame = _minimapFrames[hour < 5 || hour > 20 ? 3 : hour == 5 ? 2 : hour < 20 ? 1 : 0];
    GameUI_DrawMinimap(Recti(480, 25, 152, 115), viewparams->uMinimapZoom);
}

void GUIWindow_Mm6Game::drawHirelings() {
    GameUI_DrawHiredNPCs();

    FlatHirelings hirelings;
    hirelings.Prepare();
    if (pParty->hirelingScrollPosition > 0)
        render->DrawQuad2D(_previousHirelingArrow, {474, 174});
    if (pParty->hirelingScrollPosition + 2 < hirelings.Size())
        render->DrawQuad2D(_nextHirelingArrow, {626, 174});
}

void GUIWindow_Mm6Game::drawCharacter(int index) {
    Character &character = pParty->pCharacters[index];

    std::shared_ptr<GraphicsImage> portrait;
    if (character.IsEradicated()) {
        portrait = game_ui_player_face_eradicated;
    } else if (character.IsDead()) {
        portrait = game_ui_player_face_dead;
    } else {
        int frame = character.portrait == PORTRAIT_TALK
            ? character.talkAnimation.currentFrameIndex()
            : pPortraitFrameTable->animationFrameIndex(pPortraitFrameTable->animationId(character.portrait), character.portraitTimePassed);
        character.portraitImageIndex = frame - 1;
        portrait = game_ui_player_faces[index][character.portraitImageIndex];
    }
    render->DrawQuad2D(portrait, {PORTRAIT_X[index], PORTRAIT_Y});

    if (character.CanAct() && !character.timeToRecovery) {
        const std::shared_ptr<GraphicsImage> &gem = pParty->GetRedAlert() ? game_ui_player_alert_red :
            pParty->GetYellowAlert() ? game_ui_player_alert_yellow : game_ui_player_alert_green;
        render->DrawQuad2D(gem, {BARS_X[index] - 15, 378});
    }

    if (character.health > 0) {
        float ratio = static_cast<float>(character.health) / character.GetMaxHealth();
        drawBar(ratio > 0.5f ? game_ui_bar_green : ratio > 0.25f ? game_ui_bar_yellow : game_ui_bar_red, BARS_X[index], ratio);
    }
    if (character.mana > 0)
        drawBar(game_ui_bar_blue, BARS_X[index] + 9, static_cast<float>(character.mana) / character.GetMaxMana());
}

void GUIWindow_Mm6Game::drawShooterTarget() {
    const Actor *target = nullptr;
    if (animTimer->time() < shooterTargetEndTime && shooterTargetId < pActors.size() && pActors[shooterTargetId].CanBeDamaged()) {
        target = &pActors[shooterTargetId];
    } else if (Pid pid = engine->PickMouseForTargeting().pid; pid.type() == OBJECT_Actor && pActors[pid.id()].CanBeDamaged()) {
        target = &pActors[pid.id()];
    }

    static constexpr Pointi TOP_RIGHT = {454, 298};
    auto draw = [](std::string_view name, Sizei size) {
        std::shared_ptr<GraphicsImage> image = assets->getIcon(name);
        size = Sizei(std::min(size.w, image->width()), std::min(size.h, image->height()));
        render->SetUIClipRect(Recti(TOP_RIGHT.x - size.w, TOP_RIGHT.y, size.w, size.h));
        render->DrawQuad2D(image, {TOP_RIGHT.x - image->width(), TOP_RIGHT.y});
        render->ResetUIClipRect();
    };

    if (!target) {
        draw("gf-swrd-na", {42, 43});
        return;
    }

    draw("gf-swrd", {42, 43});
    int health = target->hp;
    int maxHealth = target->monsterInfo.hp;
    if (health < maxHealth) {
        int damage = 28 * (maxHealth - health) / maxHealth;
        draw(4 * health > 2 * maxHealth ? "gf-swrd-gre" : 4 * health > maxHealth ? "gf-swrd-yel" : "gf-swrd-red", {damage + 4, damage + 3});
    }
}
