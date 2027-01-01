#include "Game.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <string>
#include <string_view>
#include <utility>
#include <memory>

#include "Arcomage/Arcomage.h"

#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/EngineCallObserver.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Interaction.h"
#include "Engine/Data/AwardEnums.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/DecalBuilder.h"
#include "Engine/Graphics/ParticleEngine.h"
#include "Engine/Graphics/LightsStack.h"
#include "Engine/Graphics/Lighting.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Overlays.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/TurnBasedOverlay.h"
#include "Engine/Localization.h"
#include "Engine/PartyPlacement.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Objects/NPC.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/SaveLoad.h"
#include "Engine/SpellFxRenderer.h"
#include "Engine/Random/Random.h"
#include "Engine/Spells/CastSpellInfo.h"
#include "Engine/Spells/SpellEnumFunctions.h"
#include "Engine/Timer.h"
#include "Engine/TurnEngine/TurnEngine.h"
#include "Engine/MapEnumFunctions.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Resources/LOD.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Library/Snapshots/SnapshotSerialization.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/UI/Books/AutonotesBook.h"
#include "GUI/UI/Books/CalendarBook.h"
#include "GUI/UI/Books/JournalBook.h"
#include "GUI/UI/Books/LloydsBook.h"
#include "GUI/UI/Books/MapBook.h"
#include "GUI/UI/Books/PortalBooksMm6.h"
#include "GUI/UI/Books/QuestBook.h"
#include "GUI/UI/Books/TownPortalBook.h"
#include "GUI/UI/ItemGrid.h"
#include "GUI/UI/UISpellbook.h"
#include "GUI/UI/UIBooks.h"
#include "GUI/UI/UICharacter.h"
#include "GUI/UI/UIDialogue.h"
#include "GUI/UI/UIDialogueMm6.h"
#include "GUI/UI/UIBranchlessDialogue.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/Houses/Tavern.h"
#include "GUI/UI/UITransition.h"
#include "GUI/UI/UIMainMenu.h"
#include "GUI/UI/UIGameOver.h"
#include "GUI/UI/UIPartyCreation.h"
#include "GUI/UI/UIQuickReference.h"
#include "GUI/UI/UIRest.h"
#include "GUI/UI/UISaveLoad.h"
#include "GUI/UI/UIStatusBar.h"
#include "GUI/UI/UISpell.h"
#include "GUI/UI/UIChest.h"

#include "Io/Mouse.h"
#include "Io/KeyboardInputHandler.h"

#include "Media/Audio/AudioPlayer.h"
#include "Media/MediaPlayer.h"

#include "Library/Platform/Application/PlatformApplication.h"
#include "Library/Image/Png.h"
#include "Library/Logger/Logger.h"
#include "Library/Fsm/Fsm.h"

#include "Utility/String/Format.h"
#include "Utility/ScopeGuard.h"

#include "Application/GameStates/GameFsmBuilder.h"

#include "GameWindowHandler.h"
#include "GameMenu.h"
#include "Mm6MapViewer.h"

/**
 * Sets the minimap zoom and stores it in the config entry for the current level type.
 *
 * @param zoom                          New zoom, gets clamped to the limits of the current level type.
 */
static void setMinimapZoom(int zoom) {
    if (uCurrentlyLoadedLevelType == LEVEL_INDOOR) {
        zoom = std::clamp(zoom, 256, 4096);
        engine->config->settings.MinimapZoomIndoor.setValue(zoom);
    } else {
        zoom = std::clamp(zoom, 512, 2048);
        engine->config->settings.MinimapZoomOutdoor.setValue(zoom);
    }
    viewparams->uMinimapZoom = zoom;
}

Game::Game(PlatformApplication *application, std::shared_ptr<GameConfig> config) {
    _application = application;
    _config = config;
    _menu = std::make_unique<Menu>();
    _decalBuilder = EngineIocContainer::ResolveDecalBuilder();
}

Game::~Game() = default;

int Game::run() {
    window->activate();
    ::eventLoop->processMessages(eventHandler);

    std::string_view startingState = "Start";
    // Need to have this do/while external loop till we remove entirely all the states
    do {
        {
            Fsm *fsm = application->installComponent(GameFsmBuilder::buildFsm(startingState));
            MM_AT_SCOPE_EXIT(application->removeComponent<Fsm>());
            while (!fsm->hasReachedExitState() && uGameState != GAME_FINISHED) {
                render->ClearTarget();
                render->BeginScene2D();

                fsm->update();

                // This method should be interpreted as a future RetainedUISystem::update()
                // It does update all the GUIWindow alive + it does various hacks
                GUI_UpdateWindows();
                render->flushAndScale();
                engine->drawOverlay();
                render->swapBuffers();

                MessageLoopWithWait();
            }
        }

        if (uGameState == GAME_FINISHED)
            break;

        // Here we're still running the rest of the loops as usual.
        uGameState = GAME_STATE_PLAYING;
        if (!loop()) {
            break;
        } else {
            startingState = "MainMenu";
        }
    } while (true);

    // Clean up primary window should be the only one left now
    assert(lWindowList.size() == 1);
    pPrimaryWindow = nullptr;

    return 0;
}

void Game::runMm6Map(const std::string &mapName, bool exitAfterStart) {
    window->activate();
    engine->SecondaryInitialization();
    pParty->Reset();
    pParty->createDefaultParty();
    do {
        uGameState = GAME_STATE_PLAYING;
        mm6GameLoop(mapName, exitAfterStart);
    } while (uGameState == GAME_STATE_LOADING_GAME);
    pPrimaryWindow = nullptr;
}

bool Game::loop() {
    while (true) {
        if (uGameState == GAME_FINISHED ||
            GetCurrentMenuID() == MENU_EXIT_GAME) {
            return false;
        } else if (GetCurrentMenuID() == MENU_LoadingProcInMainMenu) {
            uGameState = GAME_STATE_PLAYING;
            if (engine->resources()->isMm6()) {
                mm6GameLoop();
            } else {
                gameLoop();
            }
            if (uGameState == GAME_STATE_NEWGAME_OUT_GAMEMENU) {
                SetCurrentMenuID(MENU_NEWGAME);
                uGameState = GAME_STATE_PLAYING;
                continue;
            }
            if (uGameState != GAME_STATE_LOADING_GAME)
                break;
        } else if (GetCurrentMenuID() == MENU_NEWGAME) {
            pActiveOverlayList->Reset();

            if (engine->resources()->isMm6()) {
                Mm6NewGameSegueChoice segue = Mm6NewGameSegueLoop();
                if (segue == Mm6NewGameSegueChoice::SEGUE_BACK || uGameState == GAME_FINISHED)
                    break;
                if (segue == Mm6NewGameSegueChoice::SEGUE_QUICK_START) {
                    pParty->Reset();
                    pParty->createDefaultParty();
                    pNPCStats->pNPCData = pNPCStats->pOriginalNPCData;
                    pNPCStats->pGroups = pNPCStats->pOriginalGroups;
                } else {
                    if (!PartyCreationUI_Loop())
                        break;
                }
                pParty->pPickedItem.itemId = ITEM_NULL;
                engine->_pendingLoadFileName.clear();
                engine->_lastLoadedSaveFileName.clear();
                pMapDeltas.clear();
                uGameState = GAME_STATE_PLAYING;
                mm6GameLoop();
            } else {
                if (!PartyCreationUI_Loop())
                    break;

                pParty->pPickedItem.itemId = ITEM_NULL;
                engine->_pendingTransition = MapDestination(MAP_EMERALD_ISLAND, MAP_START_POINT_PARTY);

                bFlashQuestBook = true;
                pMediaPlayer->PlayFullscreenMovie("Intro Post");
                saveNewGame();
                if (engine->config->debug.NoMargaret.value())
                    pParty->_questBits.set(QBIT_EMERALD_ISLAND_MARGARET_TOUR_OFF);

                gameLoop();
            }
            if (uGameState == GAME_STATE_NEWGAME_OUT_GAMEMENU) {
                SetCurrentMenuID(MENU_NEWGAME);
                uGameState = GAME_STATE_PLAYING;
                continue;
            } else if (uGameState == GAME_STATE_LOADING_GAME) {
                SetCurrentMenuID(MENU_5);
                uGameState = GAME_STATE_PLAYING;
                continue;
            } else if (uGameState == GAME_STATE_GAME_QUITTING_TO_MAIN_MENU) {
                break;
            } else if (uGameState == GAME_FINISHED) {
                return false;
            }
            assert(false && "Invalid game state");
        } else if (GetCurrentMenuID() == MENU_5 || GetCurrentMenuID() == MENU_LoadingProcInMainMenu) {
            uGameState = GAME_STATE_PLAYING;
            if (engine->resources()->isMm6()) {
                mm6GameLoop();
            } else {
                gameLoop();
            }
        }
        if (uGameState == GAME_STATE_LOADING_GAME) {
            SetCurrentMenuID(MENU_5);
            uGameState = GAME_STATE_PLAYING;
            continue;
        }
        if (uGameState == GAME_STATE_NEWGAME_OUT_GAMEMENU) {
            SetCurrentMenuID(MENU_NEWGAME);
            uGameState = GAME_STATE_PLAYING;
            continue;
        }
        if (uGameState == GAME_STATE_GAME_QUITTING_TO_MAIN_MENU) { // from the loaded game
            uGameState = GAME_STATE_PLAYING;
            break;
        }
    }

    return true;
}

/**
 * @return                              How many times faster than normal the game should run.
 */
static float gameSpeed() {
    float result = keyboardInputHandler->isDoubleSpeed() ? 2.0f : 1.0f;
    if (pParty->bTurnBasedModeOn)
        result *= (pTurnEngine->turn_stage == TE_WAIT ? engine->config->settings.TurnBasedMonsterSpeed : engine->config->settings.TurnBasedPartySpeed).value();
    return result;
}

/**
 * Prince Nicolai runs away while the party that travels with him rests.
 */
static void maybeLoseNicolaiMm6() {
    if (!pParty->_questBits[QBIT_MM6_NICOLAI_IN_PARTY] || !pNPCStats->pNPCData[13].Hired())
        return;
    current_npc_text.clear();
    runEvent(EvtContext(EVT_SOURCE_GLOBAL, 20));
}

void Game::mm6GameLoop(std::string mapName, bool exitAfterStart) {
    bool isLoadingSave = !engine->_pendingLoadFileName.empty();
    std::optional<int> reputation = 0;
    if (isLoadingSave && !loadMm6Game(std::exchange(engine->_pendingLoadFileName, ""), &mapName, &reputation)) {
        uGameState = GAME_STATE_GAME_QUITTING_TO_MAIN_MENU;
        return;
    }

    Mm6MapViewer viewer(mapName);
    viewer.load(isLoadingSave, reputation);
    GameUI_LoadPlayerPortraitsAndVoices();

    SetCurrentMenuID(MENU_NONE);
    current_screen_type = SCREEN_GAME;
    gameTimer->setPaused(false);
    pGUIWindow_CurrentMenu = nullptr;

    keyboardInputHandler->stopAutoRun();

    int framesLeft = 10; // The first frames have no time step yet.
    while (uGameState == GAME_STATE_PLAYING || uGameState == GAME_STATE_CHANGE_LOCATION) {
        MessageLoopWithWait();
        keyboardInputHandler->GenerateInputActions();
        gameTimer->setSpeed(gameSpeed());
        gameTimer->tick();
        animTimer->tick();

        if (current_screen_type == SCREEN_GAME || current_screen_type == SCREEN_CHEST || current_screen_type == SCREEN_CHEST_INVENTORY ||
            current_screen_type == SCREEN_CHARACTERS || current_screen_type == SCREEN_BRANCHLESS_NPC_DIALOG || current_screen_type == SCREEN_BOOKS ||
            current_screen_type == SCREEN_REST || current_screen_type == SCREEN_QUICK_REFERENCE || current_screen_type == SCREEN_SPELL_BOOK ||
            current_screen_type == SCREEN_HOUSE || current_screen_type == SCREEN_SHOP_INVENTORY || current_screen_type == SCREEN_NPC_DIALOGUE ||
            current_screen_type == SCREEN_CASTING || current_screen_type == SCREEN_GAMEOVER_WINDOW || current_screen_type == SCREEN_INPUT_BLV ||
            current_screen_type == SCREEN_CHANGE_LOCATION) {
            processMm6Messages();
            if (current_screen_type == SCREEN_GAME)
                viewer.update();
            if (current_screen_type == SCREEN_GAME && uGameState == GAME_STATE_PLAYING && std::exchange(pParty->hasRestedMm6, false))
                maybeLoseNicolaiMm6();
            if (uGameState == GAME_STATE_PARTY_DIED && viewer.isWorldDoomed()) {
                viewer.changeMap();
            } else if (uGameState == GAME_STATE_PARTY_DIED) {
                passWeekAfterPartyDeath();
                engine->_pendingTransition = MapDestination(pMapTable->GetMapInfo("oute3.odm"), PartyPlacement(Vec3f(-9728, -11319, 160), 512, 0, 0));
                viewer.changeMap();
                engine->_statusBar->setEvent(LSTR_ONCE_AGAIN_YOUVE_CHEATED_DEATH);
            }
            GameUI_WritePointedObjectStatusString();
            engine->_statusBar->update();
            turnBasedOverlay.update(animTimer->dt(), pTurnEngine->turn_stage);
        } else {
            _menu->EventLoop();
            if (current_screen_type == SCREEN_GAME)
                pGUIWindow_CurrentMenu = nullptr;
        }

        pMediaPlayer->HouseMovieLoop();
        updateHouseSceneMm6();
        engine->drawWorld();
        render->BeginScene2D();
        GUI_UpdateWindows();
        mouse->DrawCursor();
        render->flushAndScale();
        engine->drawOverlay();

        if (exitAfterStart && --framesLeft == 0) {
            std::string path = fmt::format("screenshots/{}.png", mapName);
            ufs->write(path, png::encode(render->MakeFullScreenshot()));
            MM_INFO("Saved '{}'.", ufs->displayPath(path));
            break;
        }

        render->swapBuffers();
    }

    if (window_SpeakInHouse)
        pMediaPlayer->Unload();
    pDialogueWindow = nullptr;
    CastSpellInfoHelpers::clearSpellQueue();
    window_SpeakInHouse = nullptr;
    pGUIWindow_BranchlessDialogue = nullptr;
    pGameOverWindow = nullptr;
    pGUIWindow_CurrentChest = nullptr;
    pGUIWindow_CurrentMenu = nullptr;
    current_screen_type = SCREEN_GAME;

    pTurnEngine->End(false); // The queue points at monsters of this map.
    pParty->bTurnBasedModeOn = false;
}

/**
 * Spends skill points of the active character to raise a skill by one level.
 *
 * @param skill                         Skill to raise.
 */
static void raiseSkill(Skill skill) {
    Character *character = &pParty->activeCharacter();
    CombinedSkillValue skillValue = character->getSkillValue(skill);
    int cost = skillValue.level() + 1;

    if (character->uSkillPoints < cost) {
        engine->_statusBar->setEvent(LSTR_YOU_DONT_HAVE_ENOUGH_SKILL_POINTS);
    } else if (skillValue.level() < skills_max_level[skill]) {
        character->setSkillValue(skill, CombinedSkillValue::increaseLevel(skillValue));
        character->uSkillPoints -= cost;
        character->playReaction(SPEECH_SKILL_INCREASE);
        pAudioPlayer->playUISound(SOUND_quest);
    } else {
        engine->_statusBar->setEvent(LSTR_YOU_HAVE_ALREADY_MASTERED_THIS_SKILL);
    }
}

/**
 * Handles a message of the MM6 character screen.
 *
 * @param msg                           Message.
 * @param param                         Its parameter.
 */
static void processMm6CharacterMessage(UIMessageType msg, int param) {
    GUIWindow_CharacterRecord *window = static_cast<GUIWindow_CharacterRecord *>(pGUIWindow_CurrentMenu.get());
    switch (msg) {
    case UIMSG_ClickStatsBtn:
        window->ShowStatsTab();
        break;
    case UIMSG_ClickSkillsBtn:
        window->ShowSkillsTab();
        break;
    case UIMSG_ClickInventoryBtn:
        window->ShowInventoryTab();
        break;
    case UIMSG_ClickAwardsBtn:
        window->ShowAwardsTab();
        break;
    case UIMSG_ClickExitCharacterWindowBtn:
        new OnCancel2(pCharacterScreen_ExitBtn->rect.topLeft(), {0, 0}, pCharacterScreen_ExitBtn);
        break;
    case UIMSG_ClickAwardsUpBtn:
        new OnButtonClick3(WINDOW_CHARACTER_AWARDS, pBtn_Up->rect.topLeft(), {0, 0}, pBtn_Up);
        window->clickAwardsUp();
        break;
    case UIMSG_ClickAwardsDownBtn:
        new OnButtonClick3(WINDOW_CHARACTER_AWARDS, pBtn_Down->rect.topLeft(), {0, 0}, pBtn_Down);
        window->clickAwardsDown();
        break;
    case UIMSG_ClickAwardScrollBar:
        window->clickAwardsScroll(mouse->position().y);
        break;
    case UIMSG_ChangeDetaliz:
        window->ToggleRingsOverlay();
        break;
    case UIMSG_ClickPaperdoll:
        OnPaperdollLeftClick();
        break;
    case UIMSG_InventoryLeftClick:
        pParty->activeCharacter().OnInventoryLeftClick();
        break;
    case UIMSG_SkillUp:
        raiseSkill(static_cast<Skill>(param));
        break;
    default:
        break;
    }
}

/**
 * Handles a message of the rest screen.
 *
 * @param msg                           Message.
 */
static void processMm6RestMessage(UIMessageType msg) {
    switch (msg) {
    case UIMSG_ExitRest:
        new OnCancel(pButton_RestUI_Exit->rect.topLeft(), {0, 0}, pButton_RestUI_Exit, localization->str(LSTR_EXIT_REST));
        break;
    case UIMSG_Rest8Hour:
        startRestAndHeal();
        break;
    case UIMSG_WaitTillDawn:
        waitTillDawn();
        break;
    case UIMSG_Wait1Hour:
        wait1Hour();
        break;
    case UIMSG_Wait5Minutes:
        wait5Minutes();
        break;
    default:
        break;
    }
}

/**
 * Opens the page of the next magic school that the active character knows, or of the previous one if Shift is pressed.
 */
static void turnSpellbookPage() {
    std::array<MagicSchool, 9> spellbookPages = {};
    int skill_count = 0;
    int uAction = 0;
    for (MagicSchool page : allMagicSchools()) {
        Skill skill = skillForMagicSchool(page);
        if (pParty->activeCharacter().pActiveSkills[skill] || engine->config->debug.AllMagic.value()) {
            if (pParty->activeCharacter().lastOpenedSpellbookPage == page)
                uAction = skill_count;
            spellbookPages[skill_count++] = page;
        }
    }
    if (!skill_count) {
        pAudioPlayer->playUISound(vrng->randomBool() ? SOUND_TurnPage2 : SOUND_TurnPage1);
    } else {
        if (keyboardInputHandler->IsSpellBackcycleToggled()) {
            --uAction;
            if (uAction < 0)
                uAction = skill_count - 1;
        } else {
            ++uAction;
            if (uAction >= skill_count)
                uAction = 0;
        }
        (dynamic_cast<GUIWindow_Spellbook*>(pGUIWindow_CurrentMenu.get()))->openSpellbookPage(spellbookPages[uAction]);
    }
}

static bool canActNow(const Character &character) {
    return character.CanAct() && !character.timeToRecovery;
}

/**
 * Handles attacks, casting and picking targets for spells, in the same way for all games.
 *
 * @param msg                           Message.
 * @param param                         Parameter of the message.
 * @param param2                        Second parameter of the message.
 */
static void processCombatMessage(UIMessageType msg, int param, int param2) {
    if (engine->resources()->isMm6() && !pParty->bTurnBasedModeOn && pParty->hasActiveCharacter() && !canActNow(pParty->activeCharacter())) {
        if (msg == UIMSG_Attack || msg == UIMSG_CastQuickSpell || msg == UIMSG_CastQuickSpellAtActor) {
            pParty->switchToNextActiveCharacter();
            if (!pParty->hasActiveCharacter() || !canActNow(pParty->activeCharacter()))
                return;
        } else if (msg == UIMSG_CastSpellFromBook) {
            engine->_statusBar->setEvent(LSTR_PLAYER_IS_NOT_ACTIVE);
            pAudioPlayer->playUISound(SOUND_error);
            return;
        }
    }

    switch (msg) {
    case UIMSG_CastSpell_Telekinesis: {
        engine->_messageQueue->clear();
        Pid pid = engine->PickMouseForTargeting().pid;
        ObjectType type = pid.type();
        int id = pid.id();
        bool interactionPossible = false;
        if (type == OBJECT_Actor)
            interactionPossible = pActors[id].aiState == Dead;
        if (type == OBJECT_Sprite)
            interactionPossible = !(pObjectTable->pObjects[pSpriteObjects[id].uObjectDescID].uFlags & OBJECT_DESC_UNPICKABLE);
        if (type == OBJECT_Decoration)
            interactionPossible = pLevelDecorations[id].uEventID != 0 || pLevelDecorations[id].IsInteractive();
        if (type == OBJECT_Face) {
            if (uCurrentlyLoadedLevelType == LEVEL_OUTDOOR) {
                BLVFace *pBLVFace = &pOutdoor->faces[id];
                interactionPossible = (pBLVFace->Clickable() && pBLVFace->eventId);
            } else { // Indoor
                BLVFace *pBLVFace = &pIndoor->faces[id];
                interactionPossible = pBLVFace->Clickable() && pBLVFace->eventId;
            }
        }
        if (interactionPossible) {
            spellTargetPicked(pid, -1);
            closeTargetedSpellWindow();
        }
        return;
    }
    case UIMSG_CastSpell_TargetCharacter:
        engine->_messageQueue->clear();
        if (IsEnchantingInProgress) {
            // Change character while enchanting is active
            // TODO(Nik-RE-dev): need separate message type
            pParty->setActiveCharacterIndex(param);
        } else {
            spellTargetPicked(Pid(), param);
            closeTargetedSpellWindow();
        }
        return;
    case UIMSG_CastQuickSpell:
    case UIMSG_CastQuickSpellAtActor: {
        if (engine->IsUnderwater()) {
            engine->_statusBar->setEvent(LSTR_YOU_CAN_NOT_DO_THAT_WHILE_YOU_ARE);
            pAudioPlayer->playUISound(SOUND_error);
            return;
        }
        if (!pParty->hasActiveCharacter() || pParty->activeCharacter().timeToRecovery)
            return;
        Pid target = msg == UIMSG_CastQuickSpellAtActor ? Pid(OBJECT_Actor, param) : Pid();
        pushSpellOrRangedAttack(pParty->activeCharacter().uQuickSpell, pParty->activeCharacterIndex(),
                                CombinedSkillValue::none(), ON_CAST_CastViaQuickSpell, target);
        return;
    }

    case UIMSG_CastSpell_TargetActorBuff:
    case UIMSG_CastSpell_TargetActor: {
        Pid pid = engine->PickMouseForTargeting().pid;
        if (pid.type() == OBJECT_Actor) {
            spellTargetPicked(pid, -1);
            closeTargetedSpellWindow();
        }
        return;
    }
    case UIMSG_Attack: {
        if (!pParty->hasActiveCharacter()) return;
        if (pParty->bTurnBasedModeOn &&
            (pTurnEngine->turn_stage == TE_WAIT || pTurnEngine->turn_stage == TE_MOVEMENT || (pTurnEngine->flags & TE_HAVE_PENDING_ACTIONS)))
            return;
        SpellId attackSpell = engine->resources()->isMm6() ? pParty->activeCharacter().castableAttackSpell() : SPELL_NONE;
        if (attackSpell == SPELL_NONE) {
            Character::_42ECB5_CharacterAttacksActor();
        } else if (!pParty->activeCharacter().timeToRecovery) {
            pushSpellOrRangedAttack(attackSpell, pParty->activeCharacterIndex(), CombinedSkillValue::none(), ON_CAST_CastViaQuickSpell);
        }
        return;
    }
    case UIMSG_CastSpellFromBook:
        if (pTurnEngine->turn_stage != TE_MOVEMENT)
            pushSpellOrRangedAttack(static_cast<SpellId>(param), param2, CombinedSkillValue::none(), 0);
        return;

    case UIMSG_SpellScrollUse:
        if (pTurnEngine->turn_stage != TE_MOVEMENT)
            pushScrollSpell(static_cast<SpellId>(param), param2);
        return;
    default:
        assert(false);
        return;
    }
}

/**
 * @param msg                           Message.
 * @return                              Whether `processCombatMessage` handles it.
 */
static bool isCombatMessage(UIMessageType msg) {
    switch (msg) {
    case UIMSG_CastSpell_Telekinesis:
    case UIMSG_CastSpell_TargetCharacter:
    case UIMSG_CastQuickSpell:
    case UIMSG_CastQuickSpellAtActor:
    case UIMSG_CastSpell_TargetActorBuff:
    case UIMSG_CastSpell_TargetActor:
    case UIMSG_Attack:
    case UIMSG_CastSpellFromBook:
    case UIMSG_SpellScrollUse:
        return true;
    default:
        return false;
    }
}

/**
 * Closes the inventory that a spell opened to pick an item.
 */
static void closeCastingScreen() {
    if (enchantingActiveCharacter != -1) {
        pParty->setActiveCharacterIndex(enchantingActiveCharacter);
        pParty->switchToNextActiveCharacter();
        enchantingActiveCharacter = -1;
        if (pParty->bTurnBasedModeOn)
            pTurnEngine->ApplyPlayerAction();
        AfterEnchClickEventId = UIMSG_0;
        AfterEnchClickEventSecondParam = 0;
        AfterEnchClickEventTimeout = 0_ticks;
    }
    if (ptr_50C9A4_ItemToEnchant &&
        ptr_50C9A4_ItemToEnchant->itemId != ITEM_NULL) {
        ptr_50C9A4_ItemToEnchant->flags &= ~ITEM_ENCHANT_ANIMATION_MASK;
        ItemEnchantmentTimer = 0_ticks;
        ptr_50C9A4_ItemToEnchant = nullptr;
    }
    onEscape();
}

/**
 * Casts the spells in the queue, and closes the screen for picking an item some time after the cast.
 *
 * @param dt                            Time step.
 */
static void castQueuedSpells(Duration dt) {
    if (AfterEnchClickEventId != UIMSG_0) {
        AfterEnchClickEventTimeout = std::max(0_ticks, AfterEnchClickEventTimeout - dt);
        if (!AfterEnchClickEventTimeout) {
            engine->_messageQueue->addMessageCurrentFrame(AfterEnchClickEventId, AfterEnchClickEventSecondParam, 0);
            AfterEnchClickEventId = UIMSG_0;
            AfterEnchClickEventSecondParam = 0;
        }
    }
    CastSpellInfoHelpers::castSpell();
}

/**
 * Handles a message of the MM6 spell book.
 *
 * @param msg                           Message.
 * @param param                         Parameter of the message.
 */
static void processMm6SpellbookMessage(UIMessageType msg, int param) {
    Character &character = pParty->activeCharacter();
    switch (msg) {
    case UIMSG_SpellBook_PressTab:
        turnSpellbookPage();
        break;
    case UIMSG_OpenSpellbookPage:
        if (static_cast<MagicSchool>(param) != character.lastOpenedSpellbookPage)
            static_cast<GUIWindow_Spellbook *>(pGUIWindow_CurrentMenu.get())->openSpellbookPage(static_cast<MagicSchool>(param));
        break;
    case UIMSG_SelectSpell:
        if (spellbookSelectedSpell == static_cast<SpellId>(param)) {
            onEscape();
            engine->_messageQueue->addMessageNextFrame(UIMSG_CastSpellFromBook, param, pParty->activeCharacterIndex());
        } else {
            spellbookSelectedSpell = static_cast<SpellId>(param);
        }
        break;
    case UIMSG_ClickInstallRemoveQuickSpellBtn:
        if (param == MM6_SPELLBOOK_ATTACK_SPELL) {
            if (spellbookSelectedSpell == SPELL_NONE || spellbookSelectedSpell == character.attackSpell) {
                character.attackSpell = SPELL_NONE;
                pAudioPlayer->playUISound(SOUND_fizzle);
            } else {
                character.attackSpell = spellbookSelectedSpell;
                character.playReaction(SPEECH_SET_QUICK_SPELL);
            }
        } else if (param == MM6_SPELLBOOK_NO_QUICK_SPELL || spellbookSelectedSpell == SPELL_NONE || spellbookSelectedSpell == character.uQuickSpell) {
            character.uQuickSpell = SPELL_NONE;
            spellbookSelectedSpell = SPELL_NONE;
            pAudioPlayer->playUISound(SOUND_fizzle);
        } else {
            character.uQuickSpell = spellbookSelectedSpell;
            character.playReaction(SPEECH_SET_QUICK_SPELL);
            onEscape();
        }
        break;
    default:
        break;
    }
}

/**
 * @param msg                           Message.
 * @return                              Type of the window that the message opens or closes, or `WINDOW_NULL` if
 *                                      it is about something else.
 */
static WindowType mm6WindowType(UIMessageType msg) {
    switch (msg) {
    case UIMSG_OpenQuestBook: return WINDOW_QUEST_BOOK;
    case UIMSG_OpenAutonotes: return WINDOW_AUTONOTES_BOOK;
    case UIMSG_OpenMapBook: return WINDOW_MAPS_BOOK;
    case UIMSG_OpenCalendar: return WINDOW_CALENDAR_BOOK;
    case UIMSG_QuickReference: return WINDOW_QUICK_REFERENCE;
    case UIMSG_SpellBookWindow: return WINDOW_SPELL_BOOK;
    default: return WINDOW_NULL;
    }
}

/**
 * Closes the current window and opens another one, unless that one is what was open.
 *
 * @param type                          Type of the window, see `mm6WindowType`.
 */
static void toggleMm6Window(WindowType type) {
    bool wasOpen = pGUIWindow_CurrentMenu && pGUIWindow_CurrentMenu->eWindowType == type;
    onEscape();
    engine->_statusBar->clearAll();
    if (wasOpen)
        return;
    if (type == WINDOW_SPELL_BOOK && (!pParty->hasActiveCharacter() || pParty->activeCharacter().timeToRecovery))
        return;

    if (type == WINDOW_QUEST_BOOK) {
        pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_QuestBook>();
    } else if (type == WINDOW_AUTONOTES_BOOK) {
        pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_AutonotesBook>();
    } else if (type == WINDOW_MAPS_BOOK) {
        pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_MapBook>();
    } else if (type == WINDOW_QUICK_REFERENCE) {
        new OnButtonClick(pBtn_QuickReference->rect.topLeft(), {0, 0}, pBtn_QuickReference);
        pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_QuickReference>();
    } else if (type == WINDOW_SPELL_BOOK) {
        new OnButtonClick(pBtn_CastSpell->rect.topLeft(), {0, 0}, pBtn_CastSpell);
        pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_Spellbook>();
    } else {
        pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_CalendarBook>();
    }
}

void Game_StartDialogue(int actor_id) {
    if (pParty->hasActiveCharacter()) {
        engine->_messageQueue->clear();

        initializeNPCDialogue(pActors[actor_id].npcId, true, &pActors[actor_id]);
    }
}

void Game_StartHirelingDialogue(int hireling_id) {
    assert(hireling_id == 0 || hireling_id == 1);

    if (isHirelingsBlockedOnMap(engine->_currentLoadedMapId) || current_screen_type != SCREEN_GAME)
        return;

    engine->_messageQueue->clear();

    FlatHirelings buf;
    buf.Prepare();

    int index = hireling_id + pParty->hirelingScrollPosition;
    if (index < buf.Size()) {
        if (buf.GetSacrificeStatus(index) && buf.GetSacrificeStatus(index)->inProgress)
            return; // Hireling is being dark sacrificed.

        initializeNPCDialogue(-1 - pParty->hirelingScrollPosition - hireling_id, true);
    }
}

/**
 * Handles a message of an MM6 house.
 *
 * @param msg                           Message.
 * @param param                         Parameter of the message.
 */
static void processMm6HouseMessage(UIMessageType msg, int param) {
    switch (msg) {
    case UIMSG_Escape:
        if (houseDialogueGoBack())
            break;
        window_SpeakInHouse->playHouseGoodbyeSpeech();
        pAudioPlayer->playHouseSound(SOUND_WoodDoorClosing, false);
        pMediaPlayer->Unload();
        pDialogueWindow = nullptr;
        onEscape();
        break;
    case UIMSG_CloseDialogueWindow:
        pDialogueWindow = nullptr;
        break;
    case UIMSG_ClickHouseNPCPortrait:
        updateHouseNPCTopics(param);
        break;
    case UIMSG_HouseTransitionConfirmation: {
        static const std::array<PartyPlacement, 6> sewerPlacements = {{
            {Vec3f(-6575, 13740, 177), 1536, 0, 0},
            {Vec3f(4234, 13224, -767), 512, 0, 0},
            {Vec3f(8316, 5128, 273), 512, 0, 0},
            {Vec3f(8853, 764, 1), 1024, 0, 0},
            {Vec3f(7557, -4224, 257), 1536, 0, 0},
            {Vec3f(-8171, -7633, 17), 512, 0, 0}
        }};

        pAudioPlayer->playUISound(SOUND_StartMainChoice02);
        autoSave();
        MapId map = houseNpcs[currentHouseNpc].targetMapID;
        int restriction = houseTable[window_SpeakInHouse->houseId()].exitRestriction;
        engine->_pendingTransition = restriction < 0 ? MapDestination(map, sewerPlacements[-restriction - 1])
                                                     : MapDestination(map, MAP_START_POINT_PARTY);
        uGameState = GAME_STATE_CHANGE_LOCATION;
        pMediaPlayer->Unload();
        pDialogueWindow = nullptr;
        onEscape();
        break;
    }
    case UIMSG_HouseScreenClick:
        window_SpeakInHouse->houseScreenClick();
        break;
    case UIMSG_SelectProprietorDialogueOption:
        selectProprietorDialogueOption(static_cast<DialogueId>(param));
        break;
    case UIMSG_SelectHouseNPCDialogueOption:
        selectHouseNPCDialogueOption(static_cast<DialogueId>(param));
        break;
    case UIMSG_RentRoom:
        rentRoom(static_cast<HouseId>(param));
        break;
    default:
        break;
    }
}

/**
 * Plays the videos of an ending and shows its last picture.
 *
 * @param isWon                         Whether it's the good ending.
 */
static void showEndingMm6(bool isWon) {
    pMediaPlayer->PlayFullscreenMovie("comped");
    pMediaPlayer->PlayFullscreenMovie(isWon ? "end_dome" : "planetxp");
    if (isWon)
        pMediaPlayer->PlayFullscreenMovie("end_seq1");
    pGameOverWindow = std::make_unique<GUIWindow_GameOver>(isWon ? UIMSG_OnGameOverWindowClose : UIMSG_Quit);
}

static bool doesClosingClickMm6(ScreenType screen) {
    return screen == SCREEN_NPC_DIALOGUE || screen == SCREEN_CHEST || screen == SCREEN_CHEST_INVENTORY || screen == SCREEN_HOUSE ||
           screen == SCREEN_SHOP_INVENTORY || screen == SCREEN_QUICK_REFERENCE;
}

void Game::processMm6Messages() {
    while (engine->_messageQueue->haveMessages()) {
        UIMessageType msg = UIMSG_0;
        int param = 0;
        int param2 = 0;
        engine->_messageQueue->popMessage(&msg, &param, &param2);
        bool inGame = current_screen_type == SCREEN_GAME;

        if (msg == UIMSG_Escape && doesClosingClickMm6(current_screen_type))
            PlayButtonClickSound();

        if (pGameOverWindow) {
            if (msg == UIMSG_Escape)
                pGameOverWindow = nullptr;
        } else if (current_screen_type == SCREEN_INPUT_BLV) {
            GUIWindow_IndoorEntryExit *window = static_cast<GUIWindow_IndoorEntryExit *>(pDialogueWindow.get());
            if (msg == UIMSG_OnIndoorEntryExit) {
                window->playMm6AnswerSound(true);
                enterOrLeave(window->destination(), window->continuation());
                break;
            } else if (msg == UIMSG_CancelIndoorEntryExit || msg == UIMSG_Escape) {
                window->playMm6AnswerSound(false);
                cancelIndoorEntryExit();
            }
        } else if (current_screen_type == SCREEN_CHANGE_LOCATION) {
            if (msg == UIMSG_OnTravelByFoot) {
                travelByFoot();
                break;
            } else if (msg == UIMSG_CancelTravelByFoot || msg == UIMSG_Escape) {
                cancelTravelByFoot();
            }
        } else if (msg == UIMSG_OnGameOverWindowClose) {
            engine->_pendingTransition = MapDestination(pMapTable->GetMapInfo("oute3.odm"), MAP_START_POINT_PARTY);
        } else if (msg == UIMSG_Quit) {
            uGameState = GAME_STATE_GAME_QUITTING_TO_MAIN_MENU;
        } else if (pGUIWindow_CastTargetedSpell && (msg == UIMSG_Escape || msg == UIMSG_ClickExitCharacterWindowBtn)) {
            if (current_screen_type == SCREEN_CASTING)
                closeCastingScreen();
            CastSpellInfoHelpers::cancelSpellCastInProgress();
        } else if (current_screen_type == SCREEN_CASTING) {
            if (msg == UIMSG_InventoryLeftClick) {
                pParty->activeCharacter().OnInventoryLeftClick();
            } else if (msg == UIMSG_ClickPaperdoll) {
                OnPaperdollLeftClick();
            } else if (msg == UIMSG_SelectCharacter && IsEnchantingInProgress) {
                pParty->setActiveCharacterIndex(param);
            }
        } else if (inGame && isCombatMessage(msg)) {
            processCombatMessage(msg, param, param2);
        } else if (inGame && (msg == UIMSG_Escape || msg == UIMSG_GameMenuButton)) {
            gameTimer->setPaused(true);
            current_screen_type = SCREEN_MENU;
            pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_GameMenu>();
            break;
        } else if (current_screen_type == SCREEN_BRANCHLESS_NPC_DIALOG) {
            if (msg == UIMSG_Escape) {
                engine->_statusBar->clearEvent();
                releaseBranchlessDialogue();
            }
        } else if (current_screen_type == SCREEN_HOUSE && msg != UIMSG_SelectCharacter && msg != UIMSG_CycleCharacters) {
            processMm6HouseMessage(msg, param);
        } else if (current_screen_type == SCREEN_NPC_DIALOGUE && msg == UIMSG_Escape) {
            pDialogueWindow = nullptr;
        } else if (current_screen_type == SCREEN_NPC_DIALOGUE && msg == UIMSG_SelectNPCDialogueOption) {
            static_cast<GUIWindow_Mm6Dialogue *>(pDialogueWindow.get())->selectOption(static_cast<DialogueId>(param));
        } else if (msg == UIMSG_StartNPCDialogue && inGame) {
            Game_StartDialogue(param);
        } else if (msg == UIMSG_StartHireling1Dialogue || msg == UIMSG_StartHireling2Dialogue) {
            Game_StartHirelingDialogue(msg == UIMSG_StartHireling1Dialogue ? 0 : 1);
        } else if (msg == UIMSG_ScrollNPCPanel && inGame) {
            FlatHirelings hirelings;
            hirelings.Prepare();
            int lastPosition = std::max(static_cast<int>(hirelings.Size()) - 2, 0);
            pParty->hirelingScrollPosition = std::clamp(pParty->hirelingScrollPosition + (param ? 1 : -1), 0, lastPosition);
        } else if (msg == UIMSG_Escape && current_screen_type == SCREEN_CHEST_INVENTORY) {
            current_screen_type = SCREEN_CHEST;
        } else if (msg == UIMSG_Escape && current_screen_type == SCREEN_SHOP_INVENTORY) {
            pGUIWindow_CurrentMenu = nullptr;
            current_screen_type = SCREEN_HOUSE;
        } else if (msg == UIMSG_Escape) {
            if (current_screen_type == SCREEN_REST)
                finishRest();
            pGUIWindow_CurrentChest = nullptr;
            pGUIWindow_CurrentMenu = nullptr;
            current_screen_type = SCREEN_GAME;
            gameTimer->setPaused(false);
        } else if (msg == UIMSG_Game_Action && inGame) {
            onPressSpace();
        } else if (msg == UIMSG_Game_Action && current_screen_type == SCREEN_CHEST) {
            Chest::GrabItem(keyboardInputHandler->IsTakeAllToggled());
        } else if (msg == UIMSG_MouseLeftClickInGame && inGame) {
            engine->onGameViewportClick();
        } else if (msg == UIMSG_CHEST_ClickItem && current_screen_type == SCREEN_CHEST) {
            Chest::OnChestLeftClick();
        } else if (msg == UIMSG_ClickPaperdoll && isPaperDollShownAtChest()) {
            clickPaperDollAtChest();
        } else if (msg == UIMSG_CHEST_ClickItem && current_screen_type == SCREEN_CHEST_INVENTORY) {
            pParty->activeCharacter().OnInventoryLeftClick();
        } else if (msg == UIMSG_ClickZoomInBtn && inGame) {
            setMinimapZoom(viewparams->uMinimapZoom * 2);
        } else if (msg == UIMSG_ClickZoomOutBtn && inGame) {
            setMinimapZoom(viewparams->uMinimapZoom / 2);
        } else if (msg == UIMSG_SelectCharacter && pParty->hasActiveCharacter()) {
            GameUI_OnPlayerPortraitLeftClick(param);
        } else if (msg == UIMSG_CycleCharacters && pParty->hasActiveCharacter()) {
            pParty->setActiveCharacterIndex(cycleCharacter(keyboardInputHandler->IsAdventurerBackcycleToggled()));
        } else if (msg == UIMSG_OpenInventory && inGame && pParty->hasActiveCharacter()) {
            pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_CharacterRecord>(SCREEN_CHARACTERS);
            static_cast<GUIWindow_CharacterRecord *>(pGUIWindow_CurrentMenu.get())->ShowInventoryTab();
        } else if (WindowType type = mm6WindowType(msg); type != WINDOW_NULL && (inGame || current_screen_type == SCREEN_BOOKS ||
                   current_screen_type == SCREEN_CHARACTERS || current_screen_type == SCREEN_QUICK_REFERENCE || current_screen_type == SCREEN_SPELL_BOOK)) {
            toggleMm6Window(type);
        } else if (msg == UIMSG_ClickBooksBtn && current_screen_type == SCREEN_BOOKS) {
            static_cast<GUIWindow_Book *>(pGUIWindow_CurrentMenu.get())->bookButtonClicked(BookButtonAction(param));
        } else if (msg == UIMSG_OnCastTownPortal && inGame) {
            if (param < 0) {
                teleportToLastTownMm6();
            } else {
                pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_Mm6TownPortal>(param, param2);
            }
        } else if (msg == UIMSG_OnCastLloydsBeacon && inGame) {
            pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_Mm6Beacons>(param, param2 & 0xFF, static_cast<Mastery>(param2 >> 8 & 0xFF), param2 >> 16);
        } else if (msg == UIMSG_ClickTownInTP && current_screen_type == SCREEN_BOOKS) {
            static_cast<GUIWindow_Mm6TownPortal *>(pGUIWindow_CurrentMenu.get())->clickTown(param);
        } else if (msg == UIMSG_LloydBookFlipButton && current_screen_type == SCREEN_BOOKS) {
            static_cast<GUIWindow_Mm6Beacons *>(pGUIWindow_CurrentMenu.get())->flipPage(param != 0);
        } else if (msg == UIMSG_InstallOrRecallBeacon && current_screen_type == SCREEN_BOOKS) {
            static_cast<GUIWindow_Mm6Beacons *>(pGUIWindow_CurrentMenu.get())->clickBeacon(param);
        } else if (msg == UIMSG_RestWindow && inGame) {
            openRest();
        } else if (msg == UIMSG_QuickSave && inGame && isInArena()) {
            engine->_statusBar->setEvent(LSTR_NO_SAVING_IN_THE_ARENA);
            pAudioPlayer->playUISound(SOUND_error);
        } else if (msg == UIMSG_QuickSave && inGame) {
            quickSaveGame();
        } else if (msg == UIMSG_ShowGameOverWindow) {
            showEndingMm6(param);
        } else if (msg == UIMSG_QuickLoad && inGame) {
            quickLoadGame();
        } else if (current_screen_type == SCREEN_REST) {
            processMm6RestMessage(msg);
        } else if (current_screen_type == SCREEN_SPELL_BOOK) {
            processMm6SpellbookMessage(msg, param);
        } else if (current_screen_type == SCREEN_CHARACTERS || current_screen_type == SCREEN_SHOP_INVENTORY) {
            processMm6CharacterMessage(msg, param);
        }
    }
    engine->_messageQueue->clear(); // A new screen drops what is left for the old one.
    engine->_messageQueue->swapFrames();
    castQueuedSpells(animTimer->dt());
    updateEnchantmentAnimation(animTimer->dt());
}

std::unique_ptr<GraphicsImage> gamma_preview_image; // 506E40

bool IsWindowSwitchable() {
    if (current_screen_type == SCREEN_NPC_DIALOGUE || current_screen_type == SCREEN_HOUSE
        || current_screen_type == SCREEN_INPUT_BLV || current_screen_type == SCREEN_CHANGE_LOCATION) {
        return false;
    }
    return true;
}

void Game::processQueuedMessages() {
    bool playButtonSoundOnEscape = true;

    if (bDialogueUI_InitializeActor_NPC_ID) {
        initializeNPCDialogue(bDialogueUI_InitializeActor_NPC_ID, false);
        bDialogueUI_InitializeActor_NPC_ID = 0;
    }

    UIMessageType uMessage = UIMSG_0;
    int uMessageParam = 0;
    int uMessageParam2 = 0;
    while (engine->_messageQueue->haveMessages()) {
        engine->_messageQueue->popMessage(&uMessage, &uMessageParam, &uMessageParam2);
        if (engine->callObserver)
            engine->callObserver->notify(CALL_PROCESS_UIMSG, uMessage);
        switch (uMessage) {
            case UIMSG_ChangeGameState:
                uGameState = GAME_FINISHED;
                continue;
            case UIMSG_PlayArcomage:
                BackToHouseMenu();
                pArcomageGame->_gameInProgress = true;
                ArcomageGame::PrepareArcomage();
                continue;

            case UIMSG_StartNPCDialogue:
                Game_StartDialogue(uMessageParam);
                continue;
            case UIMSG_StartHireling1Dialogue:
            case UIMSG_StartHireling2Dialogue:
                Game_StartHirelingDialogue(uMessage == UIMSG_StartHireling1Dialogue ? 0 : 1);
                continue;
            case UIMSG_HouseScreenClick:
                if (window_SpeakInHouse)
                    window_SpeakInHouse->houseScreenClick();
                continue;
            case UIMSG_SelectHouseNPCDialogueOption:
                selectHouseNPCDialogueOption((DialogueId)uMessageParam);
                continue;
            case UIMSG_SelectProprietorDialogueOption:
                selectProprietorDialogueOption((DialogueId)uMessageParam);
                continue;
            case UIMSG_SelectNPCDialogueOption:
                selectNPCDialogueOption((DialogueId)uMessageParam);
                continue;
            case UIMSG_CloseDialogueWindow:
                pDialogueWindow = nullptr;
                continue;
            case UIMSG_ClickHouseNPCPortrait:
                updateHouseNPCTopics(uMessageParam);
                continue;
                // case UIMSG_StartNewGame:
                // Game_StartNewGameWhilePlaying(uMessageParam); continue;
                // case UIMSG_Game_OpenLoadGameDialog:
                // Game_OpenLoadGameDialog(); continue; case UIMSG_Quit:
                // Game_QuitGameWhilePlaying(uMessageParam); continue;
            case UIMSG_Cancel:
                new OnCancel({350, 302}, {106, 42}, pBtnCancel);
                continue;
            case UIMSG_OpenQuestBook:
                engine->_messageQueue->clear();
                // toggle
                if (current_screen_type == SCREEN_BOOKS && pGUIWindow_CurrentMenu->eWindowType == WINDOW_QUEST_BOOK) {
                    engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
                    continue;
                }
                // cant open screen - talking or in shop or map transition
                if (!IsWindowSwitchable()) {
                    continue;
                } else {
                    // close out current window
                    back_to_game();
                    onEscape();
                    engine->_statusBar->clearAll();
                }
                // open window
                pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_QuestBook>();
                continue;
            case UIMSG_OpenAutonotes:
                engine->_messageQueue->clear();
                // toggle
                if (current_screen_type == SCREEN_BOOKS && pGUIWindow_CurrentMenu->eWindowType == WINDOW_AUTONOTES_BOOK) {
                    engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
                    continue;
                }
                // cant open screen - talking or in shop or map transition
                if (!IsWindowSwitchable()) {
                    continue;
                } else {
                    // close out current window
                    back_to_game();
                    onEscape();
                    engine->_statusBar->clearAll();
                }
                // open window
                pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_AutonotesBook>();
                continue;
            case UIMSG_OpenMapBook:
                engine->_messageQueue->clear();
                // toggle
                if (current_screen_type == SCREEN_BOOKS && pGUIWindow_CurrentMenu->eWindowType == WINDOW_MAPS_BOOK) {
                    engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
                    continue;
                }
                // cant open screen - talking or in shop or map transition
                if (!IsWindowSwitchable()) {
                    continue;
                } else {
                    // close out current window
                    back_to_game();
                    onEscape();
                    engine->_statusBar->clearAll();
                }
                // open window;
                pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_MapBook>();
                continue;
            case UIMSG_OpenCalendar:
                engine->_messageQueue->clear();
                // toggle
                if (current_screen_type == SCREEN_BOOKS && pGUIWindow_CurrentMenu->eWindowType == WINDOW_CALENDAR_BOOK) {
                    engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
                    continue;
                }
                // cant open screen - talking or in shop or map transition
                if (!IsWindowSwitchable()) {
                    continue;
                } else {
                    // close out current window
                    back_to_game();
                    onEscape();
                    engine->_statusBar->clearAll();
                }
                // open window
                pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_CalendarBook>();
                continue;
            case UIMSG_OpenHistoryBook:
                engine->_messageQueue->clear();
                // toggle
                if (current_screen_type == SCREEN_BOOKS && pGUIWindow_CurrentMenu->eWindowType == WINDOW_JOURNAL_BOOK) {
                    engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
                    continue;
                }
                // cant open screen - talking or in shop or map transition
                if (!IsWindowSwitchable()) {
                    continue;
                } else {
                    // close out current window
                    back_to_game();
                    onEscape();
                    engine->_statusBar->clearAll();
                }
                // open window
                pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_JournalBook>();
                continue;
            case UIMSG_Escape:
                back_to_game();
                engine->_messageQueue->clear();
                switch (current_screen_type) {
                    case SCREEN_SHOP_INVENTORY:
                    case SCREEN_NPC_DIALOGUE:
                    case SCREEN_CHEST:
                    case SCREEN_CHEST_INVENTORY:
                    case SCREEN_CHANGE_LOCATION:
                    case SCREEN_INPUT_BLV:
                    case SCREEN_QUICK_REFERENCE:
                        if (playButtonSoundOnEscape) {
                            PlayButtonClickSound();
                            uMessageParam = 1;
                        }
                        break;
                    case SCREEN_HOUSE:
                        if (playButtonSoundOnEscape) {
                            PlayButtonClickSound();
                            uMessageParam = 1;
                            break;
                        }
                        break;
                    default:
                        break;
                }

                if (pGameOverWindow) {
                    if (pGameOverWindow->toggleAndTestFinished())
                        pGameOverWindow = nullptr;
                    continue;
                }

                if (current_screen_type == SCREEN_GAME) {
                    if (!pGUIWindow_CastTargetedSpell) { // Draw Menu
                        new OnButtonClick({602, 450}, {0, 0}, pBtn_GameSettings, std::string(), false);

                        engine->_messageQueue->clear();
                        _menu->MenuLoop();
                    } else {
                        pGUIWindow_CastTargetedSpell = nullptr;
                        mouse->SetCursorImage("MICON1");
                        engine->_statusBar->clearEvent();
                        IsEnchantingInProgress = false;
                        back_to_game();
                    }
                    continue;
                } else if (current_screen_type == SCREEN_MENU) {
                    break;
                } else if (
                    current_screen_type == SCREEN_SAVEGAME ||
                    current_screen_type == SCREEN_LOADGAME) {
                    break;
                } else if (current_screen_type == SCREEN_OPTIONS) {
                    break;
                } else if (current_screen_type == SCREEN_VIDEO_OPTIONS) {
                    break;
                } else if (current_screen_type == SCREEN_KEYBOARD_OPTIONS) {
                    break;
                } else {
                    if (current_screen_type > SCREEN_67) {
                        if (current_screen_type == SCREEN_QUICK_REFERENCE) {
                            onEscape();
                            continue;
                        }
                    } else {
                        if (current_screen_type < SCREEN_64) {
                            switch (current_screen_type) {
                                case SCREEN_CASTING:
                                    closeCastingScreen();
                                    continue;
                                case SCREEN_BOOKS:
                                    gameTimer->setPaused(false);
                                    onEscape();
                                    continue;
                                case SCREEN_CHEST_INVENTORY:
                                    current_screen_type = SCREEN_CHEST;
                                    continue;
                                case SCREEN_CHEST:
                                    pGUIWindow_CurrentChest = nullptr;
                                    current_screen_type = SCREEN_GAME;
                                    gameTimer->setPaused(false);
                                    continue;
                                case SCREEN_REST: // close rest screen
                                    finishRest();
                                    onEscape();
                                    continue;
                                case SCREEN_SHOP_INVENTORY:
                                    pGUIWindow_CurrentMenu = nullptr;
                                    current_screen_type = SCREEN_HOUSE;
                                    continue;
                                case SCREEN_HOUSE:
                                    if (uGameState == GAME_STATE_CHANGE_LOCATION) {
                                        houseDialogueGoBackToTop();
                                    } else {
                                        if (houseDialogueGoBack())
                                            continue;
                                    }
                                    window_SpeakInHouse->playHouseGoodbyeSpeech();
                                    pAudioPlayer->playHouseSound(SOUND_WoodDoorClosing, false);
                                    pMediaPlayer->Unload();

                                    onEscape();
                                    continue;
                                case SCREEN_INPUT_BLV: // click escape
                                    if (uCurrentHouse_Animation == 153) // TODO(Nik-RE-dev): what is this? Btw, 153 == HOUSE_EARTH_GUILD_STONE_CITY.
                                        playHouseSound(HOUSE_EARTH_GUILD_STONE_CITY, HOUSE_SOUND_MAGIC_GUILD_MEMBERS_ONLY);
                                    pMediaPlayer->Unload();
                                    if (npcIdToDismissAfterDialogue) {
                                        pParty->hirelingScrollPosition = 0;
                                        pNPCStats->pNPCData[npcIdToDismissAfterDialogue].flags &= ~NPC_HIRED;
                                        pParty->CountHirelings();
                                        npcIdToDismissAfterDialogue = 0;
                                    }
                                    DialogueEnding();
                                    current_screen_type = SCREEN_GAME;
                                    continue;
                                case SCREEN_NPC_DIALOGUE: // click escape
                                    if (npcIdToDismissAfterDialogue) {
                                        pParty->hirelingScrollPosition = 0;
                                        pNPCStats->pNPCData[npcIdToDismissAfterDialogue].flags &= ~NPC_HIRED;
                                        pParty->CountHirelings();
                                        npcIdToDismissAfterDialogue = 0;
                                    }
                                    // goto LABEL_317;
                                    DialogueEnding();
                                    current_screen_type = SCREEN_GAME;
                                    continue;
                                case SCREEN_BRANCHLESS_NPC_DIALOG: // click escape
                                    engine->_statusBar->clearEvent();

                                    releaseBranchlessDialogue();
                                    continue;
                                case SCREEN_CHANGE_LOCATION: // escape
                                    pParty->pos.x = std::clamp(pParty->pos.x, -maxPartyAxisDistance, maxPartyAxisDistance);
                                    pParty->pos.y = std::clamp(pParty->pos.y, -maxPartyAxisDistance, maxPartyAxisDistance);
                                    pMediaPlayer->Unload();
                                    DialogueEnding();
                                    onEscape();
                                    continue;
                                case SCREEN_VIDEO:
                                    pMediaPlayer->Unload();
                                    continue;
                                case SCREEN_CHARACTERS:
                                    (dynamic_cast<GUIWindow_CharacterRecord*>(pGUIWindow_CurrentMenu.get()))->releaseAwardsScrollBar();
                                    onEscape();
                                    continue;
                                case SCREEN_SPELL_BOOK:
                                    onEscape();
                                    continue;

                                default:
                                    assert(false); // which GAME_MENU is this?
                                    onEscape();
                                    continue;
                            }
                            assert(false); // which GAME_MENU is this?
                            onEscape();
                            continue;
                        }
                        assert(false); // which GAME_MENU is this?
                    }
                    // assert(false); // which GAME_MENU is this? debug / fallback
                    onEscape();
                    continue;
                }
                continue;

            case UIMSG_ScrollNPCPanel: // Right and Left button for NPCPanel
                if (uMessageParam) {
                    new OnButtonClick({626, 179 + 2 * (pParty->alignment == PartyAlignment::PartyAlignment_Evil) }, {0, 0}, pBtn_NPCRight);
                    int maxScrollPosition = (!pParty->pHirelings[0].name.empty()) +
                                            (!pParty->pHirelings[1].name.empty()) +
                                            (uint8_t)pParty->cNonHireFollowers - 2;
                    if (pParty->hirelingScrollPosition < maxScrollPosition)
                        ++pParty->hirelingScrollPosition;
                } else {
                    new OnButtonClick({469, 179}, {0, 0}, pBtn_NPCLeft);
                    if (pParty->hirelingScrollPosition > 0)
                        --pParty->hirelingScrollPosition;
                }
                GameUI_DrawHiredNPCs();
                continue;

            case UIMSG_OnIndoorEntryExit: {
                if (!pDialogueWindow)
                    continue; // A No in the same frame has closed it.
                assert(pDialogueWindow->eWindowType == WINDOW_INDOOR_ENTRY_EXIT);
                playButtonSoundOnEscape = false;
                GUIWindow_IndoorEntryExit *window = static_cast<GUIWindow_IndoorEntryExit *>(pDialogueWindow.get());
                enterOrLeave(window->destination(), window->continuation());
                continue;
            }
            case UIMSG_CancelIndoorEntryExit:
                cancelIndoorEntryExit();
                continue;
            case UIMSG_CycleCharacters:
                if (pParty->hasActiveCharacter())
                    pParty->setActiveCharacterIndex(cycleCharacter(keyboardInputHandler->IsAdventurerBackcycleToggled()));
                continue;
            case UIMSG_OnTravelByFoot:
                playButtonSoundOnEscape = false;
                travelByFoot();
                continue;
            case UIMSG_CancelTravelByFoot:
                cancelTravelByFoot();
                continue;
            case UIMSG_CastSpell_Hireling: {
                FlatHirelings buf;
                buf.Prepare();
                int flatHirelingId = pParty->hirelingScrollPosition + uMessageParam;
                if (flatHirelingId >= buf.Size())
                    continue; // Can't cast sacrifice on an empty slot.

                engine->_messageQueue->clear();
                spellTargetPicked(Pid(), uMessageParam);
                closeTargetedSpellWindow();
                continue;
            }
            case UIMSG_OnCastTownPortal:
                pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_TownPortalBook>(Pid::fromPacked(uMessageParam), static_cast<SpellCastFlags>(uMessageParam2));
                continue;

            case UIMSG_OnCastLloydsBeacon:
                pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_LloydsBook>(Pid::fromPacked(uMessageParam), static_cast<SpellCastFlags>(uMessageParam2));
                continue;

            case UIMSG_LloydBookFlipButton:
                if (pGUIWindow_CurrentMenu)
                    (dynamic_cast<GUIWindow_LloydsBook*>(pGUIWindow_CurrentMenu.get()))->flipButtonClicked(uMessageParam != 0);
                continue;

            case UIMSG_CloseAfterInstallBeacon:
                playButtonSoundOnEscape = false;
                engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
                continue;

            case UIMSG_InstallOrRecallBeacon:
                if (pGUIWindow_CurrentMenu)
                    (dynamic_cast<GUIWindow_LloydsBook*>(pGUIWindow_CurrentMenu.get()))->installOrRecallBeacon(uMessageParam);
                continue;

            case UIMSG_ClickTownInTP:
                if (pGUIWindow_CurrentMenu)
                    (dynamic_cast<GUIWindow_TownPortalBook*>(pGUIWindow_CurrentMenu.get()))->clickTown(uMessageParam);
                continue;

            case UIMSG_ShowGameOverWindow: {
                pGameOverWindow = std::make_unique<GUIWindow_GameOver>();
                uGameState = GAME_STATE_FINAL_WINDOW;
                continue;
            }
            case UIMSG_OnGameOverWindowClose:
                pAudioPlayer->stopSounds();
                autoSave();

                pParty->pos = Vec3f(-17331, 12547, 465); // respawn point in Harmondale
                pParty->velocity = Vec3f();
                pParty->_viewYaw = 0;
                pParty->uFallStartZ = pParty->pos.z;
                pParty->_viewPitch = 0;

                // change map to Harmondale
                engine->_pendingTransition = MapDestination(MAP_HARMONDALE, PartyPlacement(pParty->pos, pParty->_viewYaw, pParty->_viewPitch, 0));
                PrepareWorld(1);
                Actor::InitializeActors();

                uGameState = GAME_STATE_PLAYING;

                for (Character &character : pParty->pCharacters)
                    character.playEmotion(PORTRAIT_WIDE_SMILE, 0_ticks);

                // strcpy((char *)userInputHandler->pPressedKeysBuffer, "2");
                // assert(false); // missed break/continue?
                continue;

            case UIMSG_CastSpell_Telekinesis:
            case UIMSG_CastSpell_TargetCharacter:
            case UIMSG_CastQuickSpell:
            case UIMSG_CastQuickSpellAtActor:
            case UIMSG_CastSpell_TargetActorBuff:
            case UIMSG_CastSpell_TargetActor:
            case UIMSG_Attack:
            case UIMSG_CastSpellFromBook:
            case UIMSG_SpellScrollUse:
                processCombatMessage(uMessage, uMessageParam, uMessageParam2);
                continue;
            case UIMSG_STEALFROMACTOR:
                if (!pParty->hasActiveCharacter() || !pParty->activeCharacter().CanSteal()) continue;
                if (!pParty->bTurnBasedModeOn) {
                    if (pActors[uMessageParam].aiState == AIState::Dead) {
                        pActors[uMessageParam].LootActor();
                    } else {
                        Actor::StealFrom(uMessageParam);
                    }
                    continue;
                }
                if (pTurnEngine->turn_stage == TE_WAIT ||
                    pTurnEngine->turn_stage == TE_MOVEMENT)
                    continue;
                if (!(pTurnEngine->flags & TE_HAVE_PENDING_ACTIONS)) {
                    if (pActors[uMessageParam].aiState == AIState::Dead) {
                        pActors[uMessageParam].LootActor();
                    } else {
                        Actor::StealFrom(uMessageParam);
                    }
                }
                continue;

            case UIMSG_ExitRest:
                new OnCancel(pButton_RestUI_Exit->rect.topLeft(), {0, 0}, pButton_RestUI_Exit, localization->str(LSTR_EXIT_REST));
                continue;
            case UIMSG_Wait5Minutes:
                wait5Minutes();
                continue;
            case UIMSG_Wait1Hour:
                wait1Hour();
                continue;
            case UIMSG_RentRoom:
                rentRoom(static_cast<HouseId>(uMessageParam));
                continue;
            case UIMSG_RestWindow:
                openRest();
                continue;
            case UIMSG_Rest8Hour:
                startRestAndHeal();
                continue;
            case UIMSG_WaitTillDawn:
                waitTillDawn();
                continue;

            case UIMSG_ClickInstallRemoveQuickSpellBtn: {
                new OnButtonClick(pBtn_InstallRemoveSpell->rect.topLeft(), {0, 0}, pBtn_InstallRemoveSpell);
                if (!pParty->hasActiveCharacter())
                    continue;
                Character *character = &pParty->activeCharacter();
                if (spellbookSelectedSpell == SPELL_NONE || spellbookSelectedSpell == character->uQuickSpell) {
                    character->uQuickSpell = SPELL_NONE;
                    spellbookSelectedSpell = SPELL_NONE;
                    pAudioPlayer->playUISound(SOUND_fizzle);
                    continue;
                }
                pParty->activeCharacter().uQuickSpell = spellbookSelectedSpell;
                if (pParty->hasActiveCharacter())
                    character->playReaction(SPEECH_SET_QUICK_SPELL);
                continue;
            }

            case UIMSG_SpellBook_PressTab: {
                if (!pParty->hasActiveCharacter()) continue;
                turnSpellbookPage();
                continue;
            }
            case UIMSG_OpenSpellbookPage:
                if (pTurnEngine->turn_stage == TE_MOVEMENT ||
                    !pParty->hasActiveCharacter() ||
                    static_cast<MagicSchool>(uMessageParam) == pParty->activeCharacter().lastOpenedSpellbookPage) {
                    continue;
                }
                (dynamic_cast<GUIWindow_Spellbook*>(pGUIWindow_CurrentMenu.get()))->openSpellbookPage(static_cast<MagicSchool>(uMessageParam));
                continue;
            case UIMSG_SelectSpell: {
                if (pTurnEngine->turn_stage == TE_MOVEMENT)
                    continue;
                if (!pParty->hasActiveCharacter())
                    continue;

                Character *character = &pParty->activeCharacter();
                SpellId selectedSpell = static_cast<SpellId>(uMessageParam);
                if (character->bHaveSpell[selectedSpell] || engine->config->debug.AllMagic.value()) {
                    if (spellbookSelectedSpell == selectedSpell) {
                        pGUIWindow_CurrentMenu = nullptr; // spellbook close
                        gameTimer->setPaused(false);
                        current_screen_type = SCREEN_GAME;
                        // Processing must happen on next frame because need to close spell book and update
                        // drawing object list which is used to count actors for some spells
                        engine->_messageQueue->addMessageNextFrame(UIMSG_CastSpellFromBook, std::to_underlying(selectedSpell), pParty->activeCharacterIndex());
                    } else {
                        spellbookSelectedSpell = selectedSpell;
                    }
                }
                continue;
            }

            case UIMSG_SpellBookWindow:
                if (pTurnEngine->turn_stage == TE_MOVEMENT)
                    continue;
                if (engine->IsUnderwater()) {
                    engine->_statusBar->setEvent(LSTR_YOU_CAN_NOT_DO_THAT_WHILE_YOU_ARE);
                    pAudioPlayer->playUISound(SOUND_error);
                } else {
                    engine->_messageQueue->clear();
                    if (pParty->hasActiveCharacter()) {
                        if (!pParty->activeCharacter().timeToRecovery) {
                            // toggle
                            if (current_screen_type == SCREEN_SPELL_BOOK) {
                                engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
                                continue;
                            }
                            // cant open screen - talking or in shop or map transition
                            if (!IsWindowSwitchable()) {
                                continue;
                            } else {
                                // close out current window
                                back_to_game();
                                onEscape();
                                engine->_statusBar->clearAll();
                            }
                            // open window
                            new OnButtonClick({ 476, 450 }, { 0, 0 }, pBtn_CastSpell);
                            pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_Spellbook>();
                            continue;
                        }
                    }
                }
                continue;
            case UIMSG_QuickReference:
                engine->_messageQueue->clear();
                // toggle
                if (current_screen_type == SCREEN_QUICK_REFERENCE) {
                    engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
                    continue;
                }
                // cant open screen - talking or in shop or map transition
                if (!IsWindowSwitchable()) {
                    continue;
                } else {
                    // close out current window
                    back_to_game();
                    onEscape();
                    engine->_statusBar->clearAll();
                }
                // open window
                new OnButtonClick({560, 450}, {0, 0}, pBtn_QuickReference);
                pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_QuickReference>();
                continue;
            case UIMSG_GameMenuButton:
                if (current_screen_type != SCREEN_GAME) {
                    pGUIWindow_CurrentMenu = nullptr;
                    gameTimer->setPaused(false);
                    current_screen_type = SCREEN_GAME;
                }

                gamma_preview_image = GraphicsImage::Create(render->MakeViewportScreenshot(155, 117));

                new OnButtonClick({602, 450}, {0, 0}, pBtn_GameSettings);
                engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
                continue;
            case UIMSG_ClickAwardScrollBar:
                ((GUIWindow_CharacterRecord *)pGUIWindow_CurrentMenu.get())->clickAwardsScroll(mouse->position().y);
                pAudioPlayer->playUISound(SOUND_StartMainChoice02);
                continue;
            case UIMSG_ClickAwardsUpBtn:
                new OnButtonClick3(WINDOW_CHARACTER_AWARDS, pBtn_Up->rect.topLeft(), {0, 0}, pBtn_Up);
                ((GUIWindow_CharacterRecord *)pGUIWindow_CurrentMenu.get())->clickAwardsUp();
                continue;
            case UIMSG_ClickAwardsDownBtn:
                new OnButtonClick3(WINDOW_CHARACTER_AWARDS, pBtn_Down->rect.topLeft(), {0, 0}, pBtn_Down);
                ((GUIWindow_CharacterRecord *)pGUIWindow_CurrentMenu.get())->clickAwardsDown();
                continue;
            case UIMSG_ChangeDetaliz:
                ((GUIWindow_CharacterRecord *)pGUIWindow_CurrentMenu.get())->ToggleRingsOverlay();
                continue;
            case UIMSG_ClickPaperdoll:
                OnPaperdollLeftClick();
                continue;
            case UIMSG_SkillUp:
                raiseSkill(static_cast<Skill>(uMessageParam));
                continue;
            case UIMSG_ClickStatsBtn:
                ((GUIWindow_CharacterRecord *)pGUIWindow_CurrentMenu.get())->ShowStatsTab();
                continue;
            case UIMSG_ClickSkillsBtn:
                ((GUIWindow_CharacterRecord *)pGUIWindow_CurrentMenu.get())->ShowSkillsTab();
                continue;
            case UIMSG_ClickInventoryBtn:
                ((GUIWindow_CharacterRecord *)pGUIWindow_CurrentMenu.get())->ShowInventoryTab();
                continue;
            case UIMSG_ClickAwardsBtn:
                ((GUIWindow_CharacterRecord *)pGUIWindow_CurrentMenu.get())->ShowAwardsTab();
                continue;
            case UIMSG_ClickExitCharacterWindowBtn:
                new OnCancel2(pCharacterScreen_ExitBtn->rect.topLeft(), {0, 0}, pCharacterScreen_ExitBtn);
                continue;
            case UIMSG_ClickBooksBtn:
                assert(uMessageParam >= std::to_underlying(BOOK_BUTTON_FIRST) && uMessageParam <= std::to_underlying(BOOK_BUTTON_LAST) && "Invalid book button action");
                ((GUIWindow_Book *)pGUIWindow_CurrentMenu.get())->bookButtonClicked(BookButtonAction(uMessageParam));
                continue;
            case UIMSG_SelectCharacter:
                engine->_messageQueue->clear();
                GameUI_OnPlayerPortraitLeftClick(uMessageParam);
                continue;
            case UIMSG_CHEST_ClickItem:
                if (current_screen_type == SCREEN_CHEST_INVENTORY) {
                    pParty->activeCharacter().OnInventoryLeftClick();
                    continue;
                }
                Chest::OnChestLeftClick();
                continue;
            case UIMSG_InventoryLeftClick:
                pParty->activeCharacter().OnInventoryLeftClick();
                continue;
            case UIMSG_MouseLeftClickInGame:
                engine->_messageQueue->clear();
                engine->_messageQueue->addMessageCurrentFrame(UIMSG_MouseLeftClickInScreen, 0, 0);
                continue;
            case UIMSG_MouseLeftClickInScreen:
                engine->_messageQueue->clear();
                engine->onGameViewportClick();
                continue;
            case UIMSG_Game_Action:
                engine->_messageQueue->clear();
                // if currently in a chest
                if (current_screen_type == SCREEN_CHEST) {
                    Chest::GrabItem(keyboardInputHandler->IsTakeAllToggled());
                } else {
                    onPressSpace();
                }
                continue;
            case UIMSG_ClickZoomInBtn:
                if (!(current_screen_type == SCREEN_GAME)) continue;
                new OnButtonClick({519, 136}, {0, 0}, pBtn_ZoomIn);

                setMinimapZoom(viewparams->uMinimapZoom * 2);

                break;
            case UIMSG_ClickZoomOutBtn:
                if (!(current_screen_type == SCREEN_GAME)) continue;
                new OnButtonClick({574, 136}, {0, 0}, pBtn_ZoomOut);

                setMinimapZoom(viewparams->uMinimapZoom / 2);

                break;

            case UIMSG_OpenInventory: {
                if (pParty->hasActiveCharacter()) {
                    pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_CharacterRecord>(SCREEN_CHARACTERS);
                    ((GUIWindow_CharacterRecord *)pGUIWindow_CurrentMenu.get())->ShowInventoryTab();
                }
                break;
            }
            case UIMSG_QuickSave:
                if (isInArena()) {
                    engine->_statusBar->setEvent(LSTR_NO_SAVING_IN_THE_ARENA);
                    pAudioPlayer->playUISound(SOUND_error);
                } else {
                    quickSaveGame();
                }
                continue;
            case UIMSG_QuickLoad:
                quickLoadGame();
                continue;
            default:
                MM_WARNING("Game::processQueuedMessages - Unhandled message type: {}", static_cast<int>(uMessage));
                continue;
        }
    }

    engine->_messageQueue->swapFrames();

    castQueuedSpells(gameTimer->dt());
}

//----- (0046A14B) --------------------------------------------------------
void Game::onPressSpace() {
    Pid pid = engine->PickKeyboard(engine->config->gameplay.KeyboardInteractionDepth.value(),
                                    &vis_decoration_noevent_filter, &vis_door_filter).pid;
    if (pid)
        DoInteractionWithTopmostZObject(pid);
}

void Game::passWeekAfterPartyDeath() {
    pAudioPlayer->stopSounds();
    pParty->pHirelings[0] = NPCData();
    pParty->pHirelings[1] = NPCData();
    for (int i = 0; i < (signed int)pNPCStats->uNumNewNPCs; ++i)
        if (pNPCStats->pNPCData[i].field_24)
            pNPCStats->pNPCData[i].flags &= ~NPC_HIRED;
    if (engine->config->settings.DeathMovie.value()) {
        if (engine->resources()->isMm6())
            pAudioPlayer->playUISound(SOUND_MM6_DEATH);
        pMediaPlayer->PlayFullscreenMovie("losegame");
    }
    if (pMovie_Track)
        pMediaPlayer->Unload();
    ++pParty->uNumDeaths;
    for (Character &character : pParty->pCharacters)
        character.giveAward(engine->resources()->isMm6() ? AWARD_MM6_DEATHS : AWARD_DEATHS);
    pParty->days_played_without_rest = 0;
    pParty->GetPlayingTime() += Duration::fromDays(7);
    pParty->last_regenerated = pParty->GetPlayingTime(); // No regeneration over the skipped week.
    pParty->uFlags &= ~(PARTY_FLAG_WATER_DAMAGE | PARTY_FLAG_BURNING);
    SpellBuff &angel = pParty->pPartyBuffs[PARTY_BUFF_MM6_GUARDIAN_ANGEL];
    Mastery angelMastery = engine->resources()->isMm6() && angel.Active() ? angel.skillMastery : MASTERY_NONE;
    pParty->SetGold(angelMastery == MASTERY_NONE ? 0 : pParty->GetGold() / 2);
    pActiveOverlayList->Reset();
    pParty->pPartyBuffs.fill(SpellBuff());

    if (pParty->bTurnBasedModeOn) {
        pTurnEngine->End(true);
        pParty->bTurnBasedModeOn = false;
    }
    for (Character &character : pParty->pCharacters) {
        character.resetAllConditions();
        character.pCharacterBuffs.fill(
            SpellBuff()); // ???
                          // memset(pParty->pCharacters[i].conditions_times.data(),
                          // 0, 0xA0u); //(pConditions, 0, 160)
                          // memset(pParty->pCharacters[i].pCharacterBuffs.data(),
                          // 0, 0x180u); //(pCharacterBuffs[0], 0, 384)
        character.health = 1; // TODO(captainurist): MM8 respawns with full HP and SP, implement that for MM8.
        if (angelMastery == MASTERY_EXPERT)
            character.health = character.GetMaxHealth() / 2;
        else if (angelMastery == MASTERY_MASTER)
            character.health = character.GetMaxHealth();
    }
    pParty->setActiveCharacterIndex(0);
}

void Game::gameLoop() {
    bool bLoading;
    MapId mapid;

    bLoading = sCurrentMenuID == MENU_LoadingProcInMainMenu;
    SetCurrentMenuID(MENU_NONE);
    if (bLoading) {
        uGameState = GAME_STATE_PLAYING;
        assert(!engine->_pendingLoadFileName.empty());
        loadGame(std::exchange(engine->_pendingLoadFileName, {}));
    }

    extern bool use_music_folder;
    GameUI_LoadPlayerPortraitsAndVoices();
    engine->spell_fx_renedrer->resetPlayerBuffAnims();
    // pAudioPlayer->SetMusicVolume(engine->config->music_level);

    while (true) {
        engine->_messageQueue->clear();

        pPartyActionQueue->uNumActions = 0;

        pTurnEngine->End(false);
        pParty->bTurnBasedModeOn = false; // Make sure turn engine and party turn based mode flag are in sync.

        DoPrepareWorld(bLoading, 1);
        gameTimer->setPaused(false);
        engineFlags |= ENGINE_SKIP_NEXT_USER_INPUT;
        // uGame_if_0_else_ui_id__11_save__else_load__8_drawSpellInfoPopup__22_final_window__26_keymapOptions__2_options__28_videoOptions
        // = 0;
        current_screen_type = SCREEN_GAME;

        bool game_finished = false;
        do {
            MessageLoopWithWait();

            engine->particle_engine->UpdateParticles();
            engine->decal_builder->bloodsplat_container->uNumBloodsplats = 0;
            if (engine->uNumStationaryLights_in_pStationaryLightsStack != pStationaryLightsStack->uNumLightsActive)
                engine->uNumStationaryLights_in_pStationaryLightsStack = pStationaryLightsStack->uNumLightsActive;

            keyboardInputHandler->GenerateInputActions();
            processQueuedMessages();
            if (pArcomageGame->_gameInProgress) {
                ArcomageGame::Loop();
                render->Present();
                continue;
            }

            pMediaPlayer->HouseMovieLoop();

            gameTimer->setSpeed(gameSpeed());
            gameTimer->tick();
            animTimer->tick();

            if (animTimer->isPaused() && !gameTimer->isPaused())
                animTimer->setPaused(false);
            if (gameTimer->isTurnBased() && !pParty->bTurnBasedModeOn)
                gameTimer->setTurnBased(false);
            if (!gameTimer->isPaused() && uGameState == GAME_STATE_PLAYING) {
                onTimer();

                if (!gameTimer->isTurnBased()) {
                    _494035_timed_effects__water_walking_damage__etc(gameTimer->dt());
                } else {
                    // Need to process party death in turn-based mode.
                    maybeWakeSoloSurvivor();
                    updatePartyDeathState();
                    if (engine->config->gameplay.TurnBasedFocusSkipsIncapacitated.value())
                        dropFocusFromIncapacitatedCharacter();
                }

                if (engineFlags & ENGINE_SKIP_NEXT_WORLD_UPDATE) {
                    engineFlags &= ~ENGINE_SKIP_NEXT_WORLD_UPDATE;
                } else {
                    Actor::UpdateActorAI();
                    UpdateUserInput_and_MapSpecificStuff();
                }
            }

            pAudioPlayer->UpdateSounds();

            GameUI_WritePointedObjectStatusString();
            engine->_statusBar->update();
            turnBasedOverlay.update(animTimer->dt(), pTurnEngine->turn_stage);
            updateEnchantmentAnimation(gameTimer->dt());

            if (uGameState == GAME_STATE_PLAYING) {
                engine->Draw();
                continue;
            }

            if (uGameState == GAME_STATE_CHANGE_LOCATION) {
                pAudioPlayer->stopSounds();
                PrepareWorld(0);
                uGameState = GAME_STATE_PLAYING;
                continue;
            }

            // if ((signed int)uGameState <= GAME_STATE_5 || uGameState ==
            // GAME_STATE_GAME_QUITTING_TO_MAIN_MENU) //GAME_STATE_NEWGAME_OUT_GAMEMENU,
            // GAME_STATE_LOADING_GAME
            if (uGameState == GAME_STATE_LOADING_GAME ||
                uGameState == GAME_STATE_NEWGAME_OUT_GAMEMENU ||
                uGameState == GAME_STATE_5 ||
                uGameState == GAME_STATE_GAME_QUITTING_TO_MAIN_MENU ||
                uGameState == GAME_FINISHED) {
                game_finished = true;
                continue;
            }
            if (uGameState == GAME_STATE_FINAL_WINDOW) {
                render->BeginScene2D();
                GUI_UpdateWindows();
                render->Present();
                continue;
            }
            if (uGameState != GAME_STATE_PARTY_DIED) {
                engine->Draw(); // when could this occur - can it be dropped?
                continue;
            }
            if (uGameState == GAME_STATE_PARTY_DIED) {
                passWeekAfterPartyDeath();

                if (pParty->_questBits[QBIT_ESCAPED_EMERALD_ISLE]) {
                    pParty->pos = Vec3f(-17331, 12547, 465); // respawn in harmondale
                    pParty->_viewYaw = 0;
                    mapid = MAP_HARMONDALE;
                } else {
                    pParty->pos = Vec3f(12552, 1816, 193); // respawn on emerald isle
                    pParty->_viewYaw = 512;
                    mapid = MAP_EMERALD_ISLAND;
                }
                pParty->uFallStartZ = pParty->pos.z;
                pParty->_viewPitch = 0;
                pParty->velocity = Vec3f();
                // change map
                if (engine->_currentLoadedMapId != mapid) {
                    engine->_pendingTransition = MapDestination(mapid, PartyPlacement(pParty->pos, pParty->_viewYaw, pParty->_viewPitch, 0));
                    PrepareWorld(1);
                }
                animTimer->setPaused(false);
                gameTimer->setPaused(false);

                Actor::InitializeActors();

                int playerId = pParty->getRandomActiveCharacterId(vrng);

                if (playerId != -1)
                    pParty->pCharacters[playerId].playReaction(SPEECH_CHEATED_DEATH);

                engine->_statusBar->setEvent(LSTR_ONCE_AGAIN_YOUVE_CHEATED_DEATH);
                uGameState = GAME_STATE_PLAYING;

                // need to clear messages here??
            }
        } while (!game_finished);

        gameTimer->setPaused(true);
        engine->ResetCursor_Palettes_LODs_Level_Audio_SFT_Windows();
        if (uGameState == GAME_STATE_LOADING_GAME) {
            GameUI_LoadPlayerPortraitsAndVoices();
            uGameState = GAME_STATE_PLAYING;
            bLoading = true;
            continue;
        }
        break;
    }
    current_screen_type = SCREEN_VIDEO;
}
