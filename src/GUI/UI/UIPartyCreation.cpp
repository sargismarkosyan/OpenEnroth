#include <algorithm>
#include <array>
#include <cstdlib>
#include <memory>
#include <string>
#include <utility>

#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Localization.h"
#include "Engine/Party.h"
#include "Engine/Random/Random.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/IconFrameTable.h"
#include "Engine/TurnEngine/TurnEngine.h"
#include "Engine/Spells/SpellEnumFunctions.h"
#include "Engine/Timer.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIFont.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/UI/UIGameMm6.h"
#include "GUI/UI/UIPartyCreation.h"

#include "Io/Mouse.h"
#include "Io/KeyboardInputHandler.h"

#include "Media/Audio/AudioPlayer.h"

#include "Library/Logger/Logger.h"


std::shared_ptr<GraphicsImage> ui_partycreation_top;
std::shared_ptr<GraphicsImage> ui_partycreation_sky_scroller;

std::shared_ptr<GraphicsImage> ui_partycreation_left;
std::shared_ptr<GraphicsImage> ui_partycreation_right;
std::shared_ptr<GraphicsImage> ui_partycreation_minus;
std::shared_ptr<GraphicsImage> ui_partycreation_plus;
std::shared_ptr<GraphicsImage> ui_partycreation_buttmake2;
std::shared_ptr<GraphicsImage> ui_partycreation_buttmake;

std::shared_ptr<GraphicsImage> ui_partycreation_character_frame;

std::array<std::shared_ptr<GraphicsImage>, 9> ui_partycreation_class_icons;
std::array<std::shared_ptr<GraphicsImage>, 22> ui_partycreation_portraits;

std::array<std::shared_ptr<GraphicsImage>, 19> ui_partycreation_arrow_r;
std::array<std::shared_ptr<GraphicsImage>, 19> ui_partycreation_arrow_l;
std::array<std::shared_ptr<GraphicsImage>, 29> ui_partycreation_mm6_flame_l;
std::array<std::shared_ptr<GraphicsImage>, 29> ui_partycreation_mm6_flame_r;


std::array<GUIButton*, 4> pCreationUI_BtnPressRight2;
std::array<GUIButton*, 4> pCreationUI_BtnPressLeft2;
std::array<GUIButton*, 4> pCreationUI_BtnPressLeft;
std::array<GUIButton*, 4> pCreationUI_BtnPressRight;

GUIButton* pPlayerCreationUI_BtnReset;
GUIButton* pPlayerCreationUI_BtnOK;
GUIButton* pPlayerCreationUI_BtnPlus;
GUIButton* pPlayerCreationUI_BtnMinus;



static Duration errorMessageExpireTime; // expiration time (anim timer) of error message

static constexpr std::array<Class, 6> kMm6Classes = {
    CLASS_KNIGHT, CLASS_CLERIC, CLASS_SORCERER,
    CLASS_PALADIN, CLASS_ARCHER, CLASS_DRUID
};

static int mm6FaceCount() {
    return static_cast<int>(mm6PlayerPortraitsNames.size());
}

static const int ARROW_SPIN_PERIOD_MS = 475;
static const int MM6_FLAME_PERIOD_MS = 725;

bool PartyCreationUI_LoopInternal();

bool PlayerCreation_Choose4Skills() {
    for (const auto& character : pParty->pCharacters) {
        int skills_count = 0;
        for (Skill i : allVisibleSkills())
            if (character.pActiveSkills[i])
                ++skills_count;

        if (skills_count != 4) return false;
    }

    return true;
}

void CreateParty_EventLoop() {
    auto pPlayer = pParty->pCharacters.data();
    while (engine->_messageQueue->haveMessages()) {
        UIMessageType msg;
        int param, param2;
        engine->_messageQueue->popMessage(&msg, &param, &param2);

        switch (msg) {
        case UIMSG_PlayerCreation_SelectAttribute:
        {
            pGUIWindow_CurrentMenu->pCurrentPosActiveItem =
                (pGUIWindow_CurrentMenu->pCurrentPosActiveItem -
                    pGUIWindow_CurrentMenu->pStartingPosActiveItem) %
                7 +
                pGUIWindow_CurrentMenu->pStartingPosActiveItem + 7 * param;
            uPlayerCreationUI_SelectedCharacter = param;
            pAudioPlayer->playUISound(SOUND_SelectingANewCharacter);
            break;
        }
        case UIMSG_PlayerCreation_VoicePrev:
        {
            Sex sex = pParty->pCharacters[param].GetSexByVoice();
            do {
                if (pParty->pCharacters[param].uVoiceID == 0) {
                    pParty->pCharacters[param].uVoiceID = 19;
                } else {
                    --pParty->pCharacters[param].uVoiceID;
                }
            } while (pParty->pCharacters[param].GetSexByVoice() != sex);
            auto pButton = pCreationUI_BtnPressLeft2[param];

            new OnButtonClick(pButton->rect.topLeft(), {0, 0}, pButton, std::string(), false);
            pAudioPlayer->playUISound(SOUND_SelectingANewCharacter);
            pAudioPlayer->stopVoiceSounds();
            pParty->pCharacters[param].playReaction(SPEECH_PICK_ME);
            break;
        }
        case UIMSG_PlayerCreation_VoiceNext:
        {
            Sex sex = pParty->pCharacters[param].GetSexByVoice();
            do {
                pParty->pCharacters[param].uVoiceID =
                    (pParty->pCharacters[param].uVoiceID + 1) % 20;
            } while (pParty->pCharacters[param].GetSexByVoice() != sex);
            auto pButton = pCreationUI_BtnPressRight2[param];
            new OnButtonClick(pButton->rect.topLeft(), {0, 0}, pButton, std::string(), false);
            pAudioPlayer->playUISound(SOUND_SelectingANewCharacter);
            pAudioPlayer->stopVoiceSounds();
            pParty->pCharacters[param].playReaction(SPEECH_PICK_ME);
            break;
        }
        case UIMSG_PlayerCreation_FacePrev: {
            int maxFace = engine->resources()->isMm6() ? mm6FaceCount() - 1 : 19;
            if (!pParty->pCharacters[param].uCurrentFace) {
                pParty->pCharacters[param].uCurrentFace = maxFace;
            } else {
                pParty->pCharacters[param].uCurrentFace -= 1;
            }
            pParty->pCharacters[param].uVoiceID =
                pParty->pCharacters[param].uCurrentFace;
            if (!engine->resources()->isMm6()) // In MM6 they depend on the class.
                pParty->pCharacters[param].SetInitialStats();
            pParty->pCharacters[param].SetSexByVoice();
            pParty->pCharacters[param].RandomizeName();
            pGUIWindow_CurrentMenu->pCurrentPosActiveItem =
                (pGUIWindow_CurrentMenu->pCurrentPosActiveItem -
                    pGUIWindow_CurrentMenu->pStartingPosActiveItem) %
                7 +
                pGUIWindow_CurrentMenu->pStartingPosActiveItem + 7 * param;
            uPlayerCreationUI_SelectedCharacter = param;
            if (!pCreationUI_BtnPressLeft[param]->vTextures.empty())
                new OnButtonClick(pCreationUI_BtnPressLeft[param]->rect.topLeft(), {0, 0},
                    pCreationUI_BtnPressLeft[param], std::string(), false);
            pAudioPlayer->playUISound(SOUND_SelectingANewCharacter);
            pAudioPlayer->stopVoiceSounds();
            pParty->pCharacters[param].playReaction(SPEECH_PICK_ME);
            break;
        }
        case UIMSG_PlayerCreation_FaceNext: {
            int faceCount = engine->resources()->isMm6() ? mm6FaceCount() : 20;
            int v20 = (static_cast<int>(pParty->pCharacters[param].uCurrentFace) + 1) % faceCount;
            pParty->pCharacters[param].uCurrentFace = v20;
            pParty->pCharacters[param].uVoiceID = v20;
            if (!engine->resources()->isMm6()) // In MM6 they depend on the class.
                pParty->pCharacters[param].SetInitialStats();
            pParty->pCharacters[param].SetSexByVoice();
            pParty->pCharacters[param].RandomizeName();
            pGUIWindow_CurrentMenu->pCurrentPosActiveItem =
                (pGUIWindow_CurrentMenu->pCurrentPosActiveItem -
                    pGUIWindow_CurrentMenu->pStartingPosActiveItem) %
                7 +
                pGUIWindow_CurrentMenu->pStartingPosActiveItem + 7 * param;
            uPlayerCreationUI_SelectedCharacter = param;
            if (!pCreationUI_BtnPressRight[param]->vTextures.empty())
                new OnButtonClick(pCreationUI_BtnPressRight[param]->rect.topLeft(), {0, 0},
                    pCreationUI_BtnPressRight[param], std::string(), false);
            pAudioPlayer->playUISound(SOUND_SelectingANewCharacter);
            pAudioPlayer->stopVoiceSounds();
            pParty->pCharacters[param].playReaction(SPEECH_PICK_ME);
            break;
        }
        case UIMSG_PlayerCreationClickPlus:
            new OnButtonClick(engine->resources()->isMm6() ? Pointi(588, 405) : Pointi(613, 393), {0, 0}, pPlayerCreationUI_BtnPlus, std::string(), false);
            pPlayer[uPlayerCreationUI_SelectedCharacter].IncreaseAttribute(
                static_cast<Attribute>((pGUIWindow_CurrentMenu->pCurrentPosActiveItem - pGUIWindow_CurrentMenu->pStartingPosActiveItem) % 7));
            pAudioPlayer->playUISound(SOUND_ClickMinus);
            break;
        case UIMSG_PlayerCreationClickMinus:
            new OnButtonClick(engine->resources()->isMm6() ? Pointi(485, 408) : Pointi(523, 393), {0, 0}, pPlayerCreationUI_BtnMinus, std::string(), false);
            pPlayer[uPlayerCreationUI_SelectedCharacter].DecreaseAttribute(
                static_cast<Attribute>((pGUIWindow_CurrentMenu->pCurrentPosActiveItem - pGUIWindow_CurrentMenu->pStartingPosActiveItem) % 7));
            pAudioPlayer->playUISound(SOUND_ClickPlus);
            break;
        case UIMSG_PlayerCreationSelectActiveSkill:
            if (pPlayer[uPlayerCreationUI_SelectedCharacter].GetSkillIdxByOrder(3) == SKILL_INVALID)
                pParty->pCharacters[uPlayerCreationUI_SelectedCharacter].pActiveSkills[pPlayer[uPlayerCreationUI_SelectedCharacter]
                    .GetSkillIdxByOrder(param + 4)] = CombinedSkillValue::novice();
            pAudioPlayer->playUISound(SOUND_ClickSkill);
            break;
        case UIMSG_PlayerCreationSelectClass:
            pPlayer[uPlayerCreationUI_SelectedCharacter].ChangeClass((Class)param);
            pAudioPlayer->playUISound(SOUND_SelectingANewCharacter);
            break;
        case UIMSG_PlayerCreationClickOK:
            new OnButtonClick(engine->resources()->isMm6() ? Pointi(511, 439) : Pointi(580, 431), {0, 0}, pPlayerCreationUI_BtnOK);
            if (CharacterCreation_GetUnspentAttributePointCount() || !PlayerCreation_Choose4Skills()) {
                errorMessageExpireTime = animTimer->time() + Duration::fromRealtimeSeconds(4); // show message for 4 seconds
            } else {
                uGameState = GAME_STATE_STARTING_NEW_GAME;
            }
            break;
        case UIMSG_PlayerCreationClickReset:
            new OnButtonClick({527, 431}, {0, 0}, pPlayerCreationUI_BtnReset);
            pParty->Reset();
            break;
        case UIMSG_PlayerCreationRemoveUpSkill:
        {
            int v4;
            v4 = pGUIWindow_CurrentMenu->pCurrentPosActiveItem - pGUIWindow_CurrentMenu->pStartingPosActiveItem;
            pGUIWindow_CurrentMenu->pCurrentPosActiveItem = v4 % 7 + pGUIWindow_CurrentMenu->pStartingPosActiveItem + 7 * param;
            if (pPlayer[param].GetSkillIdxByOrder(2) != SKILL_INVALID)
                pParty->pCharacters[param].pActiveSkills[pPlayer[param].GetSkillIdxByOrder(2)] = CombinedSkillValue::none();
            break;
        }
        case UIMSG_PlayerCreationRemoveDownSkill:
        {
            int v4;
            v4 = pGUIWindow_CurrentMenu->pCurrentPosActiveItem - pGUIWindow_CurrentMenu->pStartingPosActiveItem;
            pGUIWindow_CurrentMenu->pCurrentPosActiveItem = v4 % 7 + pGUIWindow_CurrentMenu->pStartingPosActiveItem + 7 * param;
            if (pPlayer[param].GetSkillIdxByOrder(3) != SKILL_INVALID)
                pParty->pCharacters[param].pActiveSkills[pPlayer[param].GetSkillIdxByOrder(3)] = CombinedSkillValue::none();
        } break;
        case UIMSG_PlayerCreationChangeName:
            pAudioPlayer->playUISound(SOUND_ClickSkill);
            uPlayerCreationUI_NameEditCharacter = param;
            keyboardInputHandler->StartTextInput(TEXT_INPUT_TEXT, 15, pGUIWindow_CurrentMenu.get());
            break;
        case UIMSG_Escape:
            if (engine->resources()->isMm6()) {
                if (uPlayerCreationUI_NameEditCharacter != -1) {
                    uPlayerCreationUI_NameEditCharacter = -1; // The key has only ended the text input.
                } else {
                    SetCurrentMenuID(MENU_MAIN);
                }
                break;
            }
            if (!(engineFlags & ENGINE_ESCAPE_ENABLED)) break;
            if (GetCurrentMenuID() == MENU_MAIN ||
                GetCurrentMenuID() == MENU_MMT_MAIN_MENU ||
                GetCurrentMenuID() == MENU_CREATEPARTY ||
                GetCurrentMenuID() == MENU_NAMEPANELESC) {
                engine->_messageQueue->addMessageCurrentFrame(UIMSG_ChangeGameState, 0, 0);
            }
            break;
        case UIMSG_ChangeGameState:
            uGameState = GAME_FINISHED;
            break;
        default:
            break;
        }
    }
}

namespace {

class GUIWindow_Mm6NewGameSegue : public GUIWindow {
 public:
    GUIWindow_Mm6NewGameSegue() : GUIWindow(WINDOW_MAIN_MENU, {0, 0}, render->GetRenderDimensions()) {
        _bg = assets->getIcon("segue_bg.pcx");
        _scroll = assets->getIcon("seg_scrl.pcx");

        std::string text(engine->resources()->eventsText("intro.str").str());
        std::ranges::replace(text, '\0', '\n');
        for (size_t pos = 0; (pos = text.find("  ", pos)) != std::string::npos;)
            text.erase(pos, 1); // Paragraphs of the Russian text end with many spaces, which would shift the centered lines.
        std::unique_ptr<GUIFont> font = GUIFont::LoadFont("quick.fnt");
        RgbaImage story = RgbaImage::solid(Color(), _scroll->width() - 20, _scroll->height());
        font->DrawCreditsEntry(font.get(), 0, 0, story.width(), story.height(), Color(236, 230, 156), Color(236, 230, 156), colorTable.Black, text, &story);
        _story = GraphicsImage::Create(std::move(story));

        CreateButton("NewGameSegue_CreateParty", {74, 434}, {217, 41}, BUTTON_TYPE_NORMAL, 0,
                     UIMSG_MainMenu_ShowPartyCreationWnd, 0, INPUT_ACTION_INVALID, "", {assets->getIcon("creat_dn")});
        CreateButton("NewGameSegue_QuickStart", {350, 434}, {217, 41}, BUTTON_TYPE_NORMAL, 0,
                     UIMSG_PlayerCreationClickOK, 0, INPUT_ACTION_INVALID, "", {assets->getIcon("quick_dn")});

        pAudioPlayer->MusicPlayTrack(MUSIC_MM6_NEW_GAME);
        pAudioPlayer->playUISound(SOUND_MM6_STORY);
    }

    ~GUIWindow_Mm6NewGameSegue() override {
        assets->evict(std::move(_bg));
        assets->evict(std::move(_scroll));
    }

    void Update() override {
        render->DrawQuad2D(_bg, {0, 0});

        // The picture stands still while the narrator speaks, and then moves up to its end.
        constexpr Recti viewport(64, 104, 512, 320);
        constexpr float scrollDelaySec = 29.0f;
        constexpr float scrollSpeed = 20.0f; // Pixels per second.
        int offset = std::clamp(static_cast<int>((_elapsedSec - scrollDelaySec) * scrollSpeed), 0, _scroll->height() - viewport.h);
        render->SetUIClipRect(viewport);
        render->DrawQuad2D(_scroll, viewport.topLeft() - Pointi(0, offset));
        render->DrawQuad2D(_story, viewport.topLeft() - Pointi(0, offset));
        render->ResetUIClipRect();
        _elapsedSec += animTimer->dt().realtimeSecondsFloat();
    }

    void onChoice(int buttonIndex) {
        pAudioPlayer->stopSounds();
        GUIButton *button = vButtons[buttonIndex];
        new OnButtonClick(button->rect.topLeft(), {0, 0}, button);
    }

 private:
    std::shared_ptr<GraphicsImage> _bg;
    std::shared_ptr<GraphicsImage> _scroll;
    std::shared_ptr<GraphicsImage> _story;
    float _elapsedSec = 0.0f;
};

} // namespace

Mm6NewGameSegueChoice Mm6NewGameSegueLoop() {
    engine->_messageQueue->clear();
    auto owner = std::make_unique<GUIWindow_Mm6NewGameSegue>();
    GUIWindow_Mm6NewGameSegue *window = owner.get();
    pGUIWindow_CurrentMenu = std::move(owner);
    current_screen_type = SCREEN_GAME;
    SetCurrentMenuID(MENU_NEWGAME);

    Mm6NewGameSegueChoice choice = Mm6NewGameSegueChoice::SEGUE_BACK;
    bool running = true;
    while (running && uGameState != GAME_FINISHED) {
        MessageLoopWithWait();
        animTimer->tick();

        while (engine->_messageQueue->haveMessages()) {
            UIMessageType msg = UIMSG_0;
            int param = 0;
            int param2 = 0;
            engine->_messageQueue->popMessage(&msg, &param, &param2);
            if (msg == UIMSG_MainMenu_ShowPartyCreationWnd) {
                window->onChoice(0);
                choice = Mm6NewGameSegueChoice::SEGUE_CREATE_PARTY;
                running = false;
                break;
            } else if (msg == UIMSG_PlayerCreationClickOK) {
                window->onChoice(1);
                choice = Mm6NewGameSegueChoice::SEGUE_QUICK_START;
                running = false;
                break;
            } else if (msg == UIMSG_Escape) {
                choice = Mm6NewGameSegueChoice::SEGUE_BACK;
                running = false;
                break;
            }
        }

        render->ClearTarget();
        render->BeginScene2D();
        GUI_UpdateWindows();
        mouse->DrawCursor();
        render->flushAndScale();
        engine->drawOverlay();
        render->swapBuffers();
    }

    pGUIWindow_CurrentMenu = nullptr;
    return choice;
}

bool PartyCreationUI_Loop() {
    if (!engine->resources()->isMm6()) // There the music of the story screen goes on.
        pAudioPlayer->MusicStop();
    gameTimer->setPaused(true);

    // This call is here b/c otherwise Character::timeToRecovery will be overwritten in the main loop from the
    // turn-based queue if we're currently in turn-based combat.
    pTurnEngine->End(false);

    pParty->Reset();
    if (!engine->resources()->isMm6()) // In MM6 the points and two skills of each character are left to the player.
        pParty->createDefaultParty();

    pNPCStats->pNPCData = pNPCStats->pOriginalNPCData;
    pNPCStats->pGroups = pNPCStats->pOriginalGroups;
    if (!engine->resources()->isMm6())
        pNPCStats->pNPCData[3].flags |= NPC_HIRED; // Lady Margaret.

    pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_PartyCreation>();
    return !PartyCreationUI_LoopInternal();
}

//----- (00495B39) --------------------------------------------------------
// void PlayerCreationUI_Draw()
void GUIWindow_PartyCreation::Update() {
    int pTextCenter;
    int pX;
    GUIButton *uPosActiveItem;
    int v17;
    Color pStatColor;
    Skill pSkillsType;
    Class uClassType;
    Color pColorText;
    Skill pSkillId;
    size_t pLenText;
    signed int v104;
    signed int pBonusNum;
    std::string pText;
    int v126;
    int pIntervalY;
    int pX_Numbers;
    int uX;
    int pIntervalX;
    int pCorrective;

    bool isMm6 = engine->resources()->isMm6();

    // move sky
    render->BeginScene2D();
    render->DrawQuad2D(main_menu_background, {0, isMm6 ? 23 : 0});
    int sky_slider_anim_timer = static_cast<int>(std::fmod(animTimer->time().realtimeSecondsFloat() * 640.0 / 20, 640.0));
    render->DrawQuad2D(ui_partycreation_sky_scroller, {sky_slider_anim_timer, 2});
    render->DrawQuad2D(ui_partycreation_sky_scroller, {sky_slider_anim_timer - 640, 2});
    render->DrawQuad2D(ui_partycreation_top, {0, 0});

    uPlayerCreationUI_SelectedCharacter = (pGUIWindow_CurrentMenu->pCurrentPosActiveItem - pGUIWindow_CurrentMenu->pStartingPosActiveItem) / 7;
    switch (uPlayerCreationUI_SelectedCharacter) {
        case 0:
            pX = 12;
            break;
        case 1:
            pX = 171;
            break;
        case 2:
            pX = 329;
            break;
        case 3:
            pX = 488;
            break;
        default:
            assert(false);
            pX = 0;
            break;
    }

    pTextCenter = ui_partycreation_font->AlignText_Center(
        640, localization->str(LSTR_C_R_E_A_T_E_P_A_R_T_Y));
    DrawText(ui_partycreation_font.get(), {pTextCenter + 1, 0}, colorTable.White,
        localization->str(LSTR_C_R_E_A_T_E_P_A_R_T_Y), pGUIWindow_CurrentMenu->frameRect);

    static constexpr std::array<int, 4> portraitX = {17, 176, 335, 494};
    static constexpr std::array<int, 4> mm6PortraitX = {17, 176, 334, 493};
    for (int i = 0; i < 4; i++)
        render->DrawQuad2D(ui_partycreation_portraits[pParty->pCharacters[i].uCurrentFace], {(isMm6 ? mm6PortraitX : portraitX)[i], 35});

    // arrows
    if (isMm6) {
        static constexpr std::array<int, 4> mm6RingX = {46, 205, 363, 522};
        drawMm6SelectionRing(mm6RingX[uPlayerCreationUI_SelectedCharacter], 120);
    } else {
        render->DrawQuad2D(ui_partycreation_character_frame, {pX, 29});
    }
    uPosActiveItem = pGUIWindow_CurrentMenu->GetControl(pGUIWindow_CurrentMenu->pCurrentPosActiveItem);
    // cycle arrows backwards
    int arrowAnimTextureNum = ui_partycreation_arrow_l.size() - 1 - (animTimer->time().realtimeMilliseconds() % ARROW_SPIN_PERIOD_MS) / (ARROW_SPIN_PERIOD_MS / ui_partycreation_arrow_l.size());
    if (isMm6) {
        render->DrawQuad2D(ui_partycreation_arrow_l[arrowAnimTextureNum], {uPosActiveItem->rect.x - 14, uPosActiveItem->rect.y});
        render->DrawQuad2D(ui_partycreation_arrow_r[arrowAnimTextureNum], {uPosActiveItem->rect.x + uPosActiveItem->rect.w - 5, uPosActiveItem->rect.y});

        int flameFrame = animTimer->time().realtimeMilliseconds() % MM6_FLAME_PERIOD_MS / (MM6_FLAME_PERIOD_MS / ui_partycreation_mm6_flame_l.size());
        render->DrawQuad2D(ui_partycreation_mm6_flame_l[flameFrame], {5, 379});
        render->DrawQuad2D(ui_partycreation_mm6_flame_r[flameFrame], {600, 379});
    } else {
        render->DrawQuad2D(ui_partycreation_arrow_l[arrowAnimTextureNum], {uPosActiveItem->rect.x + uPosActiveItem->rect.w - 4, uPosActiveItem->rect.y});
        render->DrawQuad2D(ui_partycreation_arrow_r[arrowAnimTextureNum], {uPosActiveItem->rect.x - 12, uPosActiveItem->rect.y});
    }

    pText = localization->str(LSTR_SKILLS);
    for (int i = pText.size() - 1; i >= 0; i--)
        pText[i] = toupper(pText[i]); // TODO(captainurist): #unicode this won't work with a Russian localization.

    pIntervalX = 18;
    pIntervalY = assets->pFontCreate->GetHeight() - 2;
    uX = 32;
    pX_Numbers = 640 - 147;

    for (int i = 0; i < 4; ++i) {
        DrawText(assets->pFontCreate.get(), {pIntervalX + (isMm6 ? 67 : 73), isMm6 ? 97 : 100}, colorTable.White,
            localization->expand(localization->className(pParty->pCharacters[i].classType)), pGUIWindow_CurrentMenu->frameRect);
        int classIconIdx = std::to_underlying(pParty->pCharacters[i].classType) / 4;
        if (ui_partycreation_class_icons[classIconIdx])
            render->DrawQuad2D(ui_partycreation_class_icons[classIconIdx], {pIntervalX + 77, 50});

        if (pGUIWindow_CurrentMenu->keyboard_input_status != WINDOW_INPUT_NONE && uPlayerCreationUI_NameEditCharacter == i) {
            switch (pGUIWindow_CurrentMenu->keyboard_input_status) {
            case WINDOW_INPUT_IN_PROGRESS: // press name panel
                v17 = pGUIWindow_CurrentMenu->DrawTextInRect(assets->pFontCreate.get(), {159 * uPlayerCreationUI_NameEditCharacter + 18, 124}, colorTable.White,
                    keyboardInputHandler->GetTextInput(), 120, 1);
                DrawFlashingInputCursor(159 * uPlayerCreationUI_NameEditCharacter + v17 + 20, 124, assets->pFontCreate.get(), pGUIWindow_CurrentMenu->frameRect);
                break;
            case WINDOW_INPUT_CONFIRMED: // press enter
                pGUIWindow_CurrentMenu->keyboard_input_status = WINDOW_INPUT_NONE;
                uPlayerCreationUI_NameEditCharacter = -1;
                v126 = 0;
                for (int j = 0; j < keyboardInputHandler->GetTextInput().size(); ++j) // edit name
                    if (keyboardInputHandler->GetTextInput()[j] == ' ')
                        ++v126;
                if (keyboardInputHandler->GetTextInput().size() > 0 && v126 != keyboardInputHandler->GetTextInput().size()) {
                    pParty->pCharacters[i].name = keyboardInputHandler->GetTextInput();
                    if (isMm6)
                        pParty->pCharacters[i].portraitTimePassed = 1_ticks; // Keeps the name when the face changes.
                }
                pGUIWindow_CurrentMenu->DrawTextInRect(assets->pFontCreate.get(), {pIntervalX, 124}, colorTable.White, pParty->pCharacters[i].name, 130, 0);
                break;
            default:
                break;
            }
        } else {
            pGUIWindow_CurrentMenu->DrawTextInRect(assets->pFontCreate.get(), {pIntervalX, 124}, colorTable.White, pParty->pCharacters[i].name, 130, 0);
        }

        if (!isMm6) {
            std::string pRaceName = pParty->pCharacters[i].GetRaceName();
            pGUIWindow_CurrentMenu->DrawTextInRect(assets->pFontCreate.get(), {pIntervalX + 72, pIntervalY + 12}, colorTable.White, pRaceName, 130, 0);
        }

        pTextCenter = assets->pFontCreate->AlignText_Center(150, pText);
        DrawText(assets->pFontCreate.get(), {pTextCenter + uX - 24, isMm6 ? 289 : 291}, colorTable.Tacha, pText, pGUIWindow_CurrentMenu->frameRect); // Skills

        int posY = isMm6 ? 160 : 169;

        auto str1 = fmt::format("{}\r{:03}{}", localization->str(LSTR_MIGHT), pX_Numbers, pParty->pCharacters[i].GetActualMight());
        pStatColor = pParty->pCharacters[i].GetStatColor(ATTRIBUTE_MIGHT);
        DrawText(assets->pFontCreate.get(), {uX, posY}, pStatColor, str1, pGUIWindow_CurrentMenu->frameRect);

        auto str2 = fmt::format("{}\r{:03}{}", localization->str(LSTR_INTELLECT), pX_Numbers, pParty->pCharacters[i].GetActualIntelligence());
        pStatColor = pParty->pCharacters[i].GetStatColor(ATTRIBUTE_INTELLIGENCE);
        DrawText(assets->pFontCreate.get(), {uX, pIntervalY + posY}, pStatColor, str2, pGUIWindow_CurrentMenu->frameRect);
        auto str3 = fmt::format("{}\r{:03}{}", localization->str(LSTR_PERSONALITY), pX_Numbers, pParty->pCharacters[i].GetActualPersonality());
        pStatColor = pParty->pCharacters[i].GetStatColor(ATTRIBUTE_PERSONALITY);
        DrawText(assets->pFontCreate.get(), {uX, 2 * pIntervalY + posY}, pStatColor, str3, pGUIWindow_CurrentMenu->frameRect);

        auto str4 = fmt::format("{}\r{:03}{}", localization->str(LSTR_ENDURANCE), pX_Numbers, pParty->pCharacters[i].GetActualEndurance());
        pStatColor = pParty->pCharacters[i].GetStatColor(ATTRIBUTE_ENDURANCE);
        DrawText(assets->pFontCreate.get(), {uX, 3 * pIntervalY + posY}, pStatColor, str4, pGUIWindow_CurrentMenu->frameRect);
        auto str5 = fmt::format("{}\r{:03}{}", localization->str(LSTR_ACCURACY), pX_Numbers, pParty->pCharacters[i].GetActualAccuracy());
        pStatColor = pParty->pCharacters[i].GetStatColor(ATTRIBUTE_ACCURACY);
        DrawText(assets->pFontCreate.get(), {uX, 4 * pIntervalY + posY}, pStatColor, str5, pGUIWindow_CurrentMenu->frameRect);

        auto str6 = fmt::format("{}\r{:03}{}", localization->str(LSTR_SPEED), pX_Numbers, pParty->pCharacters[i].GetActualSpeed());
        pStatColor = pParty->pCharacters[i].GetStatColor(ATTRIBUTE_SPEED);
        DrawText(assets->pFontCreate.get(), {uX, 5 * pIntervalY + posY}, pStatColor, str6, pGUIWindow_CurrentMenu->frameRect);
        auto str7 = fmt::format("{}\r{:03}{}", localization->str(LSTR_LUCK), pX_Numbers, pParty->pCharacters[i].GetActualLuck());
        pStatColor = pParty->pCharacters[i].GetStatColor(ATTRIBUTE_LUCK);
        DrawText(assets->pFontCreate.get(), {uX, 6 * pIntervalY + posY}, pStatColor, str7, pGUIWindow_CurrentMenu->frameRect);

        posY = isMm6 ? 308 : 311;

        pSkillsType = pParty->pCharacters[i].GetSkillIdxByOrder(0);
        pTextCenter = assets->pFontCreate->AlignText_Center(150, localization->skillName(pSkillsType));
        auto str8 = fmt::format("\t{:03}{}", pTextCenter, localization->skillName(pSkillsType));
        DrawText(assets->pFontCreate.get(), {uX - 24, posY}, colorTable.White, str8, pGUIWindow_CurrentMenu->frameRect);

        pSkillsType = pParty->pCharacters[i].GetSkillIdxByOrder(1);
        pTextCenter = assets->pFontCreate->AlignText_Center(150, localization->skillName(pSkillsType));
        auto str9 = fmt::format("\t{:03}{}", pTextCenter, localization->skillName(pSkillsType));
        DrawText(assets->pFontCreate.get(), {uX - 24, pIntervalY + posY}, colorTable.White, str9, pGUIWindow_CurrentMenu->frameRect);

        pSkillsType = pParty->pCharacters[i].GetSkillIdxByOrder(2);
        pTextCenter = assets->pFontCreate->AlignText_Center(150, localization->skillName(pSkillsType));
        auto str10 = fmt::format("\t{:03}{}", pTextCenter, localization->skillName(pSkillsType));
        pColorText = colorTable.Green;
        if (pSkillsType == SKILL_INVALID)
            pColorText = colorTable.Aqua;
        DrawText(assets->pFontCreate.get(), {uX - 24, 2 * pIntervalY + posY}, pColorText, str10, pGUIWindow_CurrentMenu->frameRect);

        pSkillsType = pParty->pCharacters[i].GetSkillIdxByOrder(3);
        pTextCenter = assets->pFontCreate->AlignText_Center(150, localization->skillName(pSkillsType));
        auto str11 = fmt::format("\t{:03}{}", pTextCenter, localization->skillName(pSkillsType));
        pColorText = colorTable.Green;
        if (pSkillsType == SKILL_INVALID)
            pColorText = colorTable.Aqua;
        DrawText(assets->pFontCreate.get(), {uX - 24, 3 * pIntervalY + posY}, pColorText, str11, pGUIWindow_CurrentMenu->frameRect);

        pIntervalX += 159;
        pX_Numbers -= 158;
        uX += 158;
    }

    pText = localization->str(LSTR_CLASS);
    for (int i = pText.size() - 1; i >= 0; i--)
        pText[i] = toupper(pText[i]); // TODO(captainurist): #unicode this won't work for Russian localization.

    uClassType = pParty->pCharacters[uPlayerCreationUI_SelectedCharacter].classType;
    if (isMm6) {
        // Everything below is at the same place as in MM6.exe.
        pTextCenter = assets->pFontCreate->AlignText_Center(193, pText);
        DrawText(assets->pFontCreate.get(), {pTextCenter + 37, 398}, colorTable.Tacha, pText, pGUIWindow_CurrentMenu->frameRect);

        for (int i = 0; i < static_cast<int>(kMm6Classes.size()); ++i) {
            Class cls = kMm6Classes[i];
            pColorText = (uClassType == cls) ? colorTable.Aqua : colorTable.White;
            int col = i / 3;
            int row = i % 3;
            pTextCenter = assets->pFontCreate->AlignText_Center(70, localization->className(cls));
            DrawText(assets->pFontCreate.get(), {pTextCenter + 60 + col * 80, row * pIntervalY + 417}, pColorText, localization->className(cls), pGUIWindow_CurrentMenu->frameRect);
        }

        pTextCenter = assets->pFontCreate->AlignText_Center(236, localization->str(LSTR_AVAILABLE_SKILLS));
        DrawText(assets->pFontCreate.get(), {pTextCenter + 238, 398}, colorTable.Tacha, localization->str(LSTR_AVAILABLE_SKILLS), pGUIWindow_CurrentMenu->frameRect);
        auto firstWord = [](const std::string &name) { return name.substr(0, name.find(' ')); };
        std::string magicWord = firstWord(localization->skillName(SKILL_EARTH));
        bool magicWordFirst = magicWord == firstWord(localization->skillName(SKILL_SPIRIT)); // True in Russian.
        for (int i = 0; i < 9; ++i) {
            pSkillId = pParty->pCharacters[uPlayerCreationUI_SelectedCharacter].GetSkillIdxByOrder(i + 4);
            pText = localization->skillName(pSkillId);
            if (magicWordFirst && firstWord(pText) == magicWord) {
                pText = pText.substr(magicWord.size() + 1);
            } else {
                pText = firstWord(pText);
            }
            pColorText = pParty->pCharacters[uPlayerCreationUI_SelectedCharacter].pActiveSkills[pSkillId] ? colorTable.Aqua : colorTable.White;
            pTextCenter = assets->pFontCreate->AlignText_Center(80, pText);
            DrawText(assets->pFontCreate.get(), {230 + 80 * (i / 3) + pTextCenter, pIntervalY * (i % 3) + 417}, pColorText, pText, pGUIWindow_CurrentMenu->frameRect);
        }

        pTextCenter = assets->pFontCreate->AlignText_Center(92, localization->str(LSTR_BONUS_1));
        DrawText(assets->pFontCreate.get(), {pTextCenter + 498, 394}, colorTable.Tacha, localization->str(LSTR_BONUS_1), pGUIWindow_CurrentMenu->frameRect);

        render->DrawTwodVerts();
        render->EndTextNew();

        pBonusNum = CharacterCreation_GetUnspentAttributePointCount();
        auto unspent_attribute_bonus_label = fmt::format("{}", pBonusNum);
        pTextCenter = assets->pFontCreate->AlignText_Center(84, unspent_attribute_bonus_label);
        DrawText(assets->pFontCreate.get(), {pTextCenter + 502, 410}, colorTable.White, unspent_attribute_bonus_label, pGUIWindow_CurrentMenu->frameRect);
    } else {
        pTextCenter = assets->pFontCreate->AlignText_Center(193, pText);
        DrawText(assets->pFontCreate.get(), {pTextCenter + 324, 395}, colorTable.Tacha, pText, pGUIWindow_CurrentMenu->frameRect); // Classes

        pColorText = colorTable.Aqua;
        if (uClassType != CLASS_KNIGHT)
            pColorText = colorTable.White;
        pTextCenter = assets->pFontCreate->AlignText_Center(65, localization->className(CLASS_KNIGHT));
        DrawText(assets->pFontCreate.get(), {pTextCenter + 323, 417}, pColorText, localization->className(CLASS_KNIGHT), pGUIWindow_CurrentMenu->frameRect);

        pColorText = colorTable.Aqua;
        if (uClassType != CLASS_PALADIN)
            pColorText = colorTable.White;
        pTextCenter =
            assets->pFontCreate->AlignText_Center(65, localization->className(CLASS_PALADIN));
        DrawText(assets->pFontCreate.get(), {pTextCenter + 323, pIntervalY + 417}, pColorText, localization->className(CLASS_PALADIN), pGUIWindow_CurrentMenu->frameRect);

        pColorText = colorTable.Aqua;
        if (uClassType != CLASS_RANGER)
            pColorText = colorTable.White;
        pTextCenter =
            assets->pFontCreate->AlignText_Center(65, localization->className(CLASS_RANGER));
        DrawText(assets->pFontCreate.get(), {pTextCenter + 323, 2 * pIntervalY + 417}, pColorText, localization->className(CLASS_RANGER), pGUIWindow_CurrentMenu->frameRect);

        pColorText = colorTable.Aqua;
        if (uClassType != CLASS_CLERIC)
            pColorText = colorTable.White;
        pTextCenter =
            assets->pFontCreate->AlignText_Center(65, localization->className(CLASS_CLERIC));
        DrawText(assets->pFontCreate.get(), {pTextCenter + 388, 417}, pColorText, localization->className(CLASS_CLERIC), pGUIWindow_CurrentMenu->frameRect);

        pColorText = colorTable.Aqua;
        if (uClassType != CLASS_DRUID)
            pColorText = colorTable.White;
        pTextCenter =
            assets->pFontCreate->AlignText_Center(65, localization->className(CLASS_DRUID));
        DrawText(assets->pFontCreate.get(), {pTextCenter + 388, pIntervalY + 417}, pColorText, localization->className(CLASS_DRUID), pGUIWindow_CurrentMenu->frameRect);

        pColorText = colorTable.Aqua;
        if (uClassType != CLASS_SORCERER)
            pColorText = colorTable.White;
        pTextCenter =
            assets->pFontCreate->AlignText_Center(65, localization->className(CLASS_SORCERER));
        DrawText(assets->pFontCreate.get(), {pTextCenter + 388, 2 * pIntervalY + 417}, pColorText, localization->className(CLASS_SORCERER), pGUIWindow_CurrentMenu->frameRect);

        pColorText = colorTable.Aqua;
        if (uClassType != CLASS_ARCHER)
            pColorText = colorTable.White;
        pTextCenter =
            assets->pFontCreate->AlignText_Center(65, localization->className(CLASS_ARCHER));
        DrawText(assets->pFontCreate.get(), {pTextCenter + 453, 417}, pColorText, localization->className(CLASS_ARCHER), pGUIWindow_CurrentMenu->frameRect);

        pColorText = colorTable.Aqua;
        if (uClassType != CLASS_MONK)
            pColorText = colorTable.White;
        pTextCenter =
            assets->pFontCreate->AlignText_Center(65, localization->className(CLASS_MONK));
        DrawText(assets->pFontCreate.get(), {pTextCenter + 453, pIntervalY + 417}, pColorText, localization->className(CLASS_MONK), pGUIWindow_CurrentMenu->frameRect);

        pColorText = colorTable.Aqua;
        if (uClassType != CLASS_THIEF)
            pColorText = colorTable.White;
        pTextCenter = assets->pFontCreate->AlignText_Center(65, localization->className(CLASS_THIEF));
        DrawText(assets->pFontCreate.get(), {pTextCenter + 453, 2 * pIntervalY + 417}, pColorText, localization->className(CLASS_THIEF), pGUIWindow_CurrentMenu->frameRect);

        pTextCenter = assets->pFontCreate->AlignText_Center(
            236, localization->str(LSTR_AVAILABLE_SKILLS));
        DrawText(assets->pFontCreate.get(), {pTextCenter + 37, 395}, colorTable.Tacha, localization->str(LSTR_AVAILABLE_SKILLS), pGUIWindow_CurrentMenu->frameRect);
        for (int i = 0; i < 9; ++i) {
            pSkillId = pParty->pCharacters[uPlayerCreationUI_SelectedCharacter].GetSkillIdxByOrder(i + 4);
            pText = localization->skillName(pSkillId);
            // trim skills that are too long
            if (pText.size() > 13)
                pText.resize(12);
            if (pText == "Body Building")
                pText = "Body Build";
            if (pText.starts_with(' '))
                pText.clear();

            pCorrective = -10;
            //if ((signed int)pLenText < 8) // if ( (signed int)v124 > 2 )
            //    pCorrective = 0;
            pColorText = colorTable.Aqua;
            if (!pParty->pCharacters[uPlayerCreationUI_SelectedCharacter].pActiveSkills[pSkillId])
                pColorText = colorTable.White;

            pTextCenter = assets->pFontCreate->AlignText_Center(100, pText);
            DrawText(assets->pFontCreate.get(), {100 * (i / 3) + pTextCenter + pCorrective + 17, pIntervalY * (i % 3) + 417}, pColorText, pText, pGUIWindow_CurrentMenu->frameRect);
        }

        pTextCenter = assets->pFontCreate->AlignText_Center(
                    0x5C, localization->str(LSTR_BONUS_1));
            DrawText(assets->pFontCreate.get(), {pTextCenter + 533, 394}, colorTable.Tacha, localization->str(LSTR_BONUS_1), pGUIWindow_CurrentMenu->frameRect);

        // force draw so overlays dont get muddled
        render->DrawTwodVerts();
        render->EndTextNew();

        pBonusNum = CharacterCreation_GetUnspentAttributePointCount();

        auto unspent_attribute_bonus_label = fmt::format("{}", pBonusNum);
        pTextCenter = assets->pFontCreate->AlignText_Center(84, unspent_attribute_bonus_label);
        DrawText(assets->pFontCreate.get(), {pTextCenter + 530, 410}, colorTable.White, unspent_attribute_bonus_label, pGUIWindow_CurrentMenu->frameRect);
    }

    if (errorMessageExpireTime > animTimer->time()) {
        auto& sHint = pBonusNum < 0 ? localization->str(LSTR_YOU_CANT_SPEND_MORE_THAN_50_POINTS) : localization->str(LSTR_CREATE_PARTY_CANNOT_BE_COMPLETED_UNLESS);
        Recti popupRect(170, 140, 300, 100);
        DrawMessageBox(popupRect, sHint);
    }

    // force draw so overlays dont get muddled
    render->DrawTwodVerts();
    render->EndTextNew();
}

//----- (0049695A) --------------------------------------------------------
GUIWindow_PartyCreation::GUIWindow_PartyCreation() :
    GUIWindow(WINDOW_PARTY_CREATION, {0, 0}, render->GetRenderDimensions()) {
    engine->_messageQueue->clear();
    errorMessageExpireTime = Duration(); // Clear any lingering error popup from previous session.

    bool isMm6 = engine->resources()->isMm6();

    main_menu_background = assets->getIcon("makeme.pcx");

    current_screen_type = SCREEN_PARTY_CREATION;
    uPlayerCreationUI_SelectedCharacter = 0;
    int v0 = assets->pFontCreate->GetHeight() - 2;

    if (isMm6) {
        ui_partycreation_class_icons.fill(nullptr);
        ui_partycreation_class_icons[0] = assets->getIcon("IC_KNIG");
        ui_partycreation_class_icons[3] = assets->getIcon("IC_PALAD");
        ui_partycreation_class_icons[4] = assets->getIcon("IC_ARCH");
        ui_partycreation_class_icons[6] = assets->getIcon("IC_CLER");
        ui_partycreation_class_icons[7] = assets->getIcon("IC_DRUID");
        ui_partycreation_class_icons[8] = assets->getIcon("IC_SORC");
    } else {
        ui_partycreation_class_icons[0] = assets->getIcon("IC_KNIGHT");
        ui_partycreation_class_icons[1] = assets->getIcon("IC_THIEF");
        ui_partycreation_class_icons[2] = assets->getIcon("IC_MONK");
        ui_partycreation_class_icons[3] = assets->getIcon("IC_PALAD");
        ui_partycreation_class_icons[4] = assets->getIcon("IC_ARCH");
        ui_partycreation_class_icons[5] = assets->getIcon("IC_RANGER");
        ui_partycreation_class_icons[6] = assets->getIcon("IC_CLER");
        ui_partycreation_class_icons[7] = assets->getIcon("IC_DRUID");
        ui_partycreation_class_icons[8] = assets->getIcon("IC_SORC");
    }

    ui_partycreation_top = assets->getIcon("MAKETOP");
    ui_partycreation_sky_scroller = assets->getIcon("MAKESKY");

    ui_partycreation_character_frame = isMm6 ? nullptr : assets->getIcon("aframe1");

    if (isMm6) {
        ui_partycreation_portraits.fill(nullptr);
        for (int uX = 0; uX < mm6FaceCount(); ++uX)
            ui_partycreation_portraits[uX] = assets->getIcon(fmt::format("{}01", mm6PlayerPortraitsNames[uX]));
    } else {
        for (int uX = 0; uX < 22; ++uX)
            ui_partycreation_portraits[uX] = assets->getIcon(fmt::format("{}01", pPlayerPortraitsNames[uX]));
    }

    ui_partycreation_minus = assets->getIcon(isMm6 ? "makeminu" : "buttminu");
    ui_partycreation_plus = assets->getIcon(isMm6 ? "makeplus" : "buttplus");
    ui_partycreation_right = assets->getIcon("presrigh");
    ui_partycreation_left = assets->getIcon("presleft");

    // sprites number go from (1 to 19)
    assert(ui_partycreation_arrow_l.size() == 19);
    assert(ui_partycreation_arrow_r.size() == 19);
    for (int i = 0; i < ui_partycreation_arrow_l.size(); ++i) {
        ui_partycreation_arrow_l[i] = assets->getIcon(fmt::format("arrowl{}", i + 1));
        ui_partycreation_arrow_r[i] = assets->getIcon(fmt::format("arrowr{}", i + 1));
    }

    if (isMm6) {
        for (int i = 0; i < ui_partycreation_mm6_flame_l.size(); i++) {
            ui_partycreation_mm6_flame_l[i] = assets->getIcon(fmt::format("fl{}", i + 1));
            ui_partycreation_mm6_flame_r[i] = assets->getIcon(fmt::format("fr{}", i + 1));
        }
    }

    int uX = 8;
    for (int characterIndex = 0; characterIndex < 4; characterIndex++) {
        CreateButton(fmt::format("PartyCreation_NameButton{}", characterIndex), {uX, 120}, {145, 25}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreationChangeName, characterIndex);
        uX += 158;
    }

    if (isMm6) {
        static constexpr std::array<int, 4> leftArrowX = {86, 245, 403, 562};
        for (int i = 0; i < 4; i++) {
            pCreationUI_BtnPressLeft[i] = CreateButton(fmt::format("PartyCreation_FaceLeft{}", i), {leftArrowX[i], 31}, {32, 16}, BUTTON_TYPE_NORMAL, 0,
                                                       UIMSG_PlayerCreation_FacePrev, i);
            pCreationUI_BtnPressRight[i] = CreateButton(fmt::format("PartyCreation_FaceRight{}", i), {leftArrowX[i] + 32, 31}, {32, 16}, BUTTON_TYPE_NORMAL, 0,
                                                        UIMSG_PlayerCreation_FaceNext, i);
            pCreationUI_BtnPressLeft2[i] = nullptr;
            pCreationUI_BtnPressRight2[i] = nullptr;
        }
    } else {
        static constexpr std::array<int, 4> leftArrowX = {10, 169, 327, 486};
        static constexpr std::array<int, 4> rightArrowX = {74, 233, 391, 549};
        for (int i = 0; i < 4; i++) {
            pCreationUI_BtnPressLeft[i] = CreateButton(fmt::format("PartyCreation_FaceLeft{}", i), {leftArrowX[i], 32}, {11, 13}, BUTTON_TYPE_NORMAL, 0,
                                                       UIMSG_PlayerCreation_FacePrev, i, INPUT_ACTION_INVALID, "", {ui_partycreation_left});
            pCreationUI_BtnPressRight[i] = CreateButton(fmt::format("PartyCreation_FaceRight{}", i), {rightArrowX[i], 32}, {11, 13}, BUTTON_TYPE_NORMAL, 0,
                                                        UIMSG_PlayerCreation_FaceNext, i, INPUT_ACTION_INVALID, "", {ui_partycreation_right});
            pCreationUI_BtnPressLeft2[i] = CreateButton(fmt::format("PartyCreation_VoiceLeft{}", i), {leftArrowX[i], 103}, {11, 13}, BUTTON_TYPE_NORMAL, 0,
                                                        UIMSG_PlayerCreation_VoicePrev, i, INPUT_ACTION_INVALID, "", {ui_partycreation_left});
            pCreationUI_BtnPressRight2[i] = CreateButton(fmt::format("PartyCreation_VoiceRight{}", i), {rightArrowX[i], 103}, {11, 13}, BUTTON_TYPE_NORMAL, 0,
                                                         UIMSG_PlayerCreation_VoiceNext, i, INPUT_ACTION_INVALID, "", {ui_partycreation_right});
        }
    }

    uX = 8;
    for (int characterIndex = 0 ; characterIndex < 4; characterIndex++) {
        CreateButton({uX, 308}, {150, v0}, BUTTON_TYPE_NORMAL, 0, UIMSG_48, characterIndex);
        CreateButton({uX, v0 + 308}, {150, v0}, BUTTON_TYPE_NORMAL, 0, UIMSG_49, characterIndex);
        CreateButton(fmt::format("PartyCreation_RemoveSkill3_{}", characterIndex), {uX, 2 * v0 + 308}, {150, v0}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreationRemoveUpSkill, characterIndex);
        CreateButton(fmt::format("PartyCreation_RemoveSkill4_{}", characterIndex), {uX, 3 * v0 + 308}, {150, v0}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreationRemoveDownSkill, characterIndex);
        uX += 158;
    }

    CreateButton({5, 21}, {153, 365}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreation_SelectAttribute, 0, INPUT_ACTION_SELECT_CHAR_1);
    CreateButton({163, 21}, {153, 365}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreation_SelectAttribute, 1, INPUT_ACTION_SELECT_CHAR_2);
    CreateButton({321, 21}, {153, 365}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreation_SelectAttribute, 2, INPUT_ACTION_SELECT_CHAR_3);
    CreateButton({479, 21}, {153, 365}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreation_SelectAttribute, 3, INPUT_ACTION_SELECT_CHAR_4);

    uX = 23;
    int statY = isMm6 ? 162 : 169;
    int uControlParam = 2;
    do {
        CreateButton({uX, statY}, {120, 20}, BUTTON_TYPE_NORMAL, 0, UIMSG_0, uControlParam - 2);
        CreateButton({uX, v0 + statY}, {120, 20}, BUTTON_TYPE_NORMAL, 0, UIMSG_0, uControlParam - 1);
        CreateButton({uX, 2 * v0 + statY}, {120, 20}, BUTTON_TYPE_NORMAL, 0, UIMSG_0, uControlParam);
        CreateButton({uX, 3 * v0 + statY}, {120, 20}, BUTTON_TYPE_NORMAL, 0, UIMSG_0, uControlParam + 1);
        CreateButton({uX, 4 * v0 + statY}, {120, 20}, BUTTON_TYPE_NORMAL, 0, UIMSG_0, uControlParam + 2);
        CreateButton({uX, 5 * v0 + statY}, {120, 20}, BUTTON_TYPE_NORMAL, 0, UIMSG_0, uControlParam + 3);
        CreateButton({uX, 6 * v0 + statY}, {120, 20}, BUTTON_TYPE_NORMAL, 0, UIMSG_0, uControlParam + 4);

        uControlParam += 7;
        uX += 158;
    } while ((signed int)uControlParam < 30);

    setKeyboardControlGroup(28, true, 7, isMm6 ? 32 : 40); // MM6 has no voice buttons, so stats come earlier.

    if (isMm6) {
        for (int i = 0; i < static_cast<int>(kMm6Classes.size()); i++) {
            CreateButton(fmt::format("PartyCreation_Class{}", i), {60 + (i / 3) * 80, (i % 3) * v0 + 417}, {70, v0}, BUTTON_TYPE_NORMAL, 0,
                         UIMSG_PlayerCreationSelectClass, std::to_underlying(kMm6Classes[i]));
        }

        for (int i = 0; i < 9; ++i) {
            CreateButton(fmt::format("PartyCreation_AvailableSkill{}", i), {230 + 80 * (i / 3), v0 * (i % 3) + 417},
                         {80, v0}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreationSelectActiveSkill, i);
        }

        ui_partycreation_buttmake = assets->getIcon("BUTTMAKE");
        ui_partycreation_buttmake2 = nullptr;

        pPlayerCreationUI_BtnOK = CreateButton("PartyCreation_OK", {511, 438}, {63, 29}, BUTTON_TYPE_NORMAL, 0,
                                               UIMSG_PlayerCreationClickOK, 0, INPUT_ACTION_PARTY_CREATION_DONE, "",
                                               {ui_partycreation_buttmake});
        pPlayerCreationUI_BtnReset = nullptr;
        pPlayerCreationUI_BtnMinus = CreateButton("PartyCreation_Minus", {482, 392}, {20, 35}, BUTTON_TYPE_NORMAL, 0,
                                                  UIMSG_PlayerCreationClickMinus, 0, INPUT_ACTION_PARTY_CREATION_DEC, "",
                                                  {ui_partycreation_minus});
        pPlayerCreationUI_BtnPlus = CreateButton("PartyCreation_Plus", {580, 392}, {22, 35}, BUTTON_TYPE_NORMAL, 0,
                                                 UIMSG_PlayerCreationClickPlus, 1, INPUT_ACTION_PARTY_CREATION_INC, "",
                                                 {ui_partycreation_plus});
    } else {
        static constexpr std::array<Class, 9> classes = {CLASS_KNIGHT, CLASS_PALADIN, CLASS_RANGER, CLASS_CLERIC, CLASS_DRUID, CLASS_SORCERER, CLASS_ARCHER, CLASS_MONK, CLASS_THIEF};
        for (int i = 0; i < 9; i++) {
            CreateButton(fmt::format("PartyCreation_Class{}", i), {323 + i / 3 * 65, i % 3 * v0 + 417}, {65, v0}, BUTTON_TYPE_NORMAL, 0,
                         UIMSG_PlayerCreationSelectClass, std::to_underlying(classes[i]));
        }

        uControlParam = 0;
        do {
            uX = -5;
            if (uControlParam <= 3)
                uX = 0;
            CreateButton(fmt::format("PartyCreation_AvailableSkill{}", uControlParam), {100 * (uControlParam / 3) + uX + 17, v0 * (uControlParam % 3) + 417},
                         {100, v0}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreationSelectActiveSkill, uControlParam);
            ++uControlParam;
        } while (uControlParam < 9);

        ui_partycreation_buttmake = assets->getIcon("BUTTMAKE");
        ui_partycreation_buttmake2 = assets->getIcon("BUTTMAKE2");

        pPlayerCreationUI_BtnOK = CreateButton("PartyCreation_OK", {580, 431}, {51, 39}, BUTTON_TYPE_NORMAL, 0,
                                               UIMSG_PlayerCreationClickOK, 0, INPUT_ACTION_PARTY_CREATION_DONE, "",
                                               {ui_partycreation_buttmake});
        pPlayerCreationUI_BtnReset = CreateButton("PartyCreation_Clear", {527, 431}, {51, 39}, BUTTON_TYPE_NORMAL, 0,
                                                  UIMSG_PlayerCreationClickReset, 0, INPUT_ACTION_PARTY_CREATION_CLEAR, "",
                                                  {ui_partycreation_buttmake2});
        pPlayerCreationUI_BtnMinus = CreateButton("PartyCreation_Minus", {523, 393}, {20, 35}, BUTTON_TYPE_NORMAL, 0,
                                                  UIMSG_PlayerCreationClickMinus, 0, INPUT_ACTION_PARTY_CREATION_DEC, "",
                                                  {ui_partycreation_minus});
        pPlayerCreationUI_BtnPlus = CreateButton("PartyCreation_Plus", {613, 393}, {20, 35}, BUTTON_TYPE_NORMAL, 0,
                                                 UIMSG_PlayerCreationClickPlus, 1, INPUT_ACTION_PARTY_CREATION_INC, "",
                                                 {ui_partycreation_plus});
    }

    ui_partycreation_font = GUIFont::LoadFont("cchar.fnt");
}

GUIWindow_PartyCreation::~GUIWindow_PartyCreation() {
    keyboardInputHandler->EndTextInput(this); // Names are edited in place.
    assets->evict(std::move(main_menu_background));
}

//----- (00497526) --------------------------------------------------------
bool PartyCreationUI_LoopInternal() {
    Item item;

    pGUIWindow_CurrentMenu->keyboard_input_status = WINDOW_INPUT_NONE;
    uPlayerCreationUI_NameEditCharacter = -1;
    SetCurrentMenuID(MENU_CREATEPARTY);
    while (GetCurrentMenuID() == MENU_CREATEPARTY) {
        MessageLoopWithWait();

        animTimer->tick(); // This one is used for animations.

        // PlayerCreationUI_Draw();
        // MainMenu_EventLoop();
        CreateParty_EventLoop();
        render->BeginScene2D();
        GUI_UpdateWindows();
        render->Present();
        if (uGameState ==
            GAME_FINISHED) { // if click Esc in PlayerCreation Window
            SetCurrentMenuID(MENU_MAIN);
            continue;
        }
        if (uGameState ==
            GAME_STATE_STARTING_NEW_GAME) { // if click OK in PlayerCreation
                                            // Window
            uGameState = GAME_STATE_PLAYING;
            SetCurrentMenuID(MENU_NEWGAME);
            continue;
        }
    }

    pGUIWindow_CurrentMenu = nullptr;
    if (GetCurrentMenuID() == MENU_MAIN)
        return true;

    item.Reset();
    for (unsigned i = 0; i < 4; ++i) {
        if (pParty->pCharacters[i].classType == CLASS_KNIGHT)
            (engine->resources()->isMm6() ? pParty->pCharacters[i].sResMindBase : pParty->pCharacters[i].sResMagicBase) = 10;
        // TODO(pskelton): why just CHARACTER_BUFF_RESIST_WATER?
        pParty->pCharacters[i].pCharacterBuffs[CHARACTER_BUFF_RESIST_WATER].Reset();
        for (MagicSchool page : allMagicSchools()) {
            if (pParty->pCharacters[i].pActiveSkills[skillForMagicSchool(page)]) {
                pParty->pCharacters[i].lastOpenedSpellbookPage = page;
                break;
            }
        }
        if (engine->resources()->isMm6()) {
            pParty->pCharacters[i].portraitTimePassed = 0_ticks;
            pParty->pCharacters[i].giveMm6StartingItems(false);
        } else {
            pItemTable->generateItem(ITEM_TREASURE_LEVEL_2, RANDOM_ITEM_RING, &item);
            pParty->pCharacters[i].inventory.add(item);
        }

        pParty->pCharacters[i].health = pParty->pCharacters[i].GetMaxHealth();
        pParty->pCharacters[i].mana = pParty->pCharacters[i].GetMaxMana();
        if (engine->resources()->isMm6())
            continue;
        for (Skill j : allSkills()) {
            if (!pParty->pCharacters[i].pActiveSkills[j]) continue;

            switch (j) {
            case SKILL_STAFF:
                pParty->pCharacters[i].inventory.add(Item(ITEM_STAFF));
                break;
            case SKILL_SWORD:
                pParty->pCharacters[i].inventory.add(Item(ITEM_CRUDE_LONGSWORD));
                break;
            case SKILL_DAGGER:
                pParty->pCharacters[i].inventory.add(Item(ITEM_DAGGER));
                break;
            case SKILL_AXE:
                pParty->pCharacters[i].inventory.add(Item(ITEM_CRUDE_AXE));
                break;
            case SKILL_SPEAR:
                pParty->pCharacters[i].inventory.add(Item(ITEM_CRUDE_SPEAR));
                break;
            case SKILL_BOW:
                pParty->pCharacters[i].inventory.add(Item(ITEM_CROSSBOW));
                break;
            case SKILL_MACE:
                pParty->pCharacters[i].inventory.add(Item(ITEM_MACE));
                break;
            case SKILL_BLASTER:
                MM_ERROR("No blasters at startup :p");
                break;
            case SKILL_SHIELD:
                pParty->pCharacters[i].inventory.add(Item(ITEM_WOODEN_BUCKLER));
                break;
            case SKILL_LEATHER:
                pParty->pCharacters[i].inventory.add(Item(ITEM_LEATHER_ARMOR));
                break;
            case SKILL_CHAIN:
                pParty->pCharacters[i].inventory.add(Item(ITEM_CHAIN_MAIL));
                break;
            case SKILL_PLATE:
                pParty->pCharacters[i].inventory.add(Item(ITEM_PLATE_ARMOR));
                break;
            case SKILL_FIRE:
                pParty->pCharacters[i].inventory.add(Item(ITEM_SPELLBOOK_FIRE_BOLT));
                pParty->pCharacters[i].bHaveSpell[SPELL_FIRE_TORCH_LIGHT] = true;
                break;
            case SKILL_AIR:
                pParty->pCharacters[i].inventory.add(Item(ITEM_SPELLBOOK_FEATHER_FALL));
                pParty->pCharacters[i].bHaveSpell[SPELL_AIR_WIZARD_EYE] = true;
                break;
            case SKILL_WATER:
                pParty->pCharacters[i].inventory.add(Item(ITEM_SPELLBOOK_POISON_SPRAY));
                pParty->pCharacters[i].bHaveSpell[SPELL_WATER_AWAKEN] = true;
                break;
            case SKILL_EARTH:
                pParty->pCharacters[i].inventory.add(Item(ITEM_SPELLBOOK_SLOW));
                pParty->pCharacters[i].bHaveSpell[SPELL_EARTH_STUN] = true;
                break;
            case SKILL_SPIRIT:
                pParty->pCharacters[i].inventory.add(Item(ITEM_SPELLBOOK_BLESS));
                pParty->pCharacters[i].bHaveSpell[SPELL_SPIRIT_DETECT_LIFE] = true;
                break;
            case SKILL_MIND:
                pParty->pCharacters[i].inventory.add(Item(ITEM_SPELLBOOK_MIND_BLAST));
                pParty->pCharacters[i].bHaveSpell[SPELL_MIND_REMOVE_FEAR] = true;
                break;
            case SKILL_BODY:
                pParty->pCharacters[i].inventory.add(Item(ITEM_SPELLBOOK_HEAL));
                pParty->pCharacters[i].bHaveSpell[SPELL_BODY_CURE_WEAKNESS] = true;
                break;
            case SKILL_LIGHT:
            case SKILL_DARK:
                MM_ERROR("No light/dark magic at startup");
                break;
            case SKILL_DIPLOMACY:
                MM_ERROR("No diplomacy in mm7 (yet)");
                break;
            case SKILL_ITEM_ID:
            case SKILL_REPAIR:
            case SKILL_MEDITATION:
            case SKILL_PERCEPTION:
            case SKILL_TRAP_DISARM:
            case SKILL_LEARNING:
                pParty->pCharacters[i].inventory.add(Item(ITEM_POTION_BOTTLE));
                pParty->pCharacters[i].inventory.add(Item(grng->randomSample(allLevel1Reagents())));
                break;
            case SKILL_DODGE:
                pParty->pCharacters[i].inventory.add(Item(ITEM_LEATHER_BOOTS));
                break;
            case SKILL_UNARMED:
                pParty->pCharacters[i].inventory.add(Item(ITEM_GAUNTLETS));
                break;
            case SKILL_CLUB:
                // pParty->pCharacters[i].inventory.add(Item(ITEM_CLUB));
                break;
            default:
                break;
            }

            for (InventoryEntry entry : pParty->pCharacters[i].inventory.entries())
                entry->SetIdentified();
        }
    }

    pAudioPlayer->stopSounds();
    return false;
}
