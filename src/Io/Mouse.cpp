#include "Mouse.h"

#include <algorithm>
#include <cstdlib>
#include <list>
#include <memory>
#include <utility>

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/EngineIocContainer.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Party.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/TurnEngine/TurnEngine.h"
#include "Engine/AssetsManager.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/UI/UIBooks.h"
#include "GUI/UI/UIBranchlessDialogue.h"
#include "GUI/UI/UISpell.h"
#include "GUI/UI/UIGameOver.h"
#include "GUI/UI/UISaveLoad.h"

#include "Media/Audio/AudioPlayer.h"

#include "Library/Logger/Logger.h"

std::shared_ptr<Io::Mouse> mouse = nullptr;

Pointi Io::Mouse::position() const {
    return _position;
}

Pointi Io::Mouse::setPosition(Pointi position) {
    // Crosshair is drawn at viewport center; keep _position in sync so that picking
    // and interaction hit-testing use the same point the player is aiming at.
    if (_mouseLook == MouseLookState::Enabled) {
        _position = pViewport.center();
    } else {
        _position = position;
    }

    return _position;
}

void Io::Mouse::SetCursorBitmapFromItemID(ItemId uItemID) {
    SetCursorImage(pItemTable->items[uItemID].iconName);
}

void Io::Mouse::SetCurrentCursorBitmap() { SetCursorImage(this->cursor_name); }

void Io::Mouse::SetCursorImage(std::string_view name) {
    if (!this->bInitialized)
        return;

    if (this->cursor_name != name)
        this->cursor_name = name;

    ClearCursor();
    if (name == "MICON1" && !engine->config->graphics.AlwaysCustomCursor.value()) { // Arrow cursor.
        this->_arrowCursor = true;
        platform->setCursorShown(true);
        this->cursor_img = nullptr;
    } else { // Cursor is item or another bitmap.
        this->cursor_img = assets->getIcon(name);
        this->AllocCursorSystemMem();
        this->_arrowCursor = false;
    }
}

void Io::Mouse::ClearCursor() {
    free(this->pCursorBitmap_sysmem);
    this->pCursorBitmap_sysmem = nullptr;
    free(this->pCursorBitmap2_sysmem);
    this->pCursorBitmap2_sysmem = nullptr;
}

void Io::Mouse::AllocCursorSystemMem() {
    if (!pCursorBitmap_sysmem)
        pCursorBitmap_sysmem = (uint16_t *)DoAllocCursorMem();
    if (!pCursorBitmap2_sysmem)
        pCursorBitmap2_sysmem = (uint8_t *)DoAllocCursorMem();
}

void *Io::Mouse::DoAllocCursorMem() { return nullptr; }

void Io::Mouse::Initialize() {
    this->bInitialized = true;

    // this->field_8 = 0; //Ritor1: result incorrect uMouseX,
    // this->uMouseY in _469AE4()

    this->pCursorBitmapPos.x = 0;
    this->pCursorBitmapPos.y = 0;
    this->pCursorBitmap_sysmem = nullptr;
    this->pCursorBitmap2_sysmem = nullptr;

    SetCursorImage("MICON3");
    SetCursorImage("MICON2");
    SetCursorImage("MICON1");

    if (engine->config->settings.MouseLookEnabled.value())
        SetMouseLook(MouseLookState::Suspended);
}

void Io::Mouse::DrawCursor() {
    // get mouse pos
    Pointi pos = this->position();

    // manage mouse look state - if only game screen is active and no overlay (console) is open, try enable
    if (lWindowList.size() == 1 && GetCurrentMenuID() == MENU_NONE && !engine->isOverlayOpen()) {
        RestoreMouseLook();
    } else {
        SetMouseLook(Suspended);
    }

    // for party held item
    if (pParty->pPickedItem.itemId != ITEM_NULL) {
        DrawPickedItem();
        // TODO(pskelton): consider this in future - hide cursor when holding item
        //platform->setCursorShown(false);
    } else {
        // for other cursor img ie target mouse
        if (this->cursor_img) {
            platform->setCursorShown(false);
            // draw image - needs centering
            pos.x -= (this->cursor_img->width()) / 2;
            pos.y -= (this->cursor_img->height()) / 2;

            render->DrawQuad2D(this->cursor_img, pos);
        } else if (_mouseLook == MouseLookState::Enabled) {
            platform->setCursorShown(false);
            std::shared_ptr<GraphicsImage> pointer = assets->getIcon("MICON2");
            render->DrawQuad2D(pointer, pViewport.center() - pointer->size() / 2);
        } else {
            platform->setCursorShown(true);
        }
    }

    /*
      if (this->bInitialized) {
        if (!this->field_8 && this->bActive && !this->_arrowCursor) //Uninitialized
    memory access(this->field_8) pMouse->_469AE4(); this->field_F4 = 1; if (this->_arrowCursor) { this->field_F4 =
    0; return;
        }

        if (this->uMouseX < 0 || this->uMouseY < 0 ||
    this->uMouseX > window->GetWidth() - 1 || this->uMouseY >
    window->GetHeight() - 1) { this->field_F4 = 0; return;
        }

        this->pCursorBitmapRect_x = this->uMouseX;
        this->pCursorBitmapRect_w = this->uMouseY + this->field_5C[0];
    //Ritor1: Maybe this->field_5C[0] - cursor width this->pCursorBitmapRect_y =
    this->uMouseY; this->pCursorBitmapRect_z = this->uMouseX +
    this->uCursorBitmapPitch; //Ritor1: Maybe this->uCursorBitmapPitch - cursor
    height if (this->uMouseX < 0) this->pCursorBitmapRect_x = 0; if
    (this->uMouseY < 0) this->pCursorBitmapRect_y = 0; if
    (this->pCursorBitmapRect_z > window->GetWidth()) this->pCursorBitmapRect_z =
    window->GetWidth(); if (this->pCursorBitmapRect_w > window->GetHeight())
          this->pCursorBitmapRect_w = window->GetHeight();
        this->bActive = false;
        this->uCursorBitmapWidth = this->pCursorBitmapRect_z -
    this->pCursorBitmapRect_x; this->uCursorBitmapHeight =
    this->pCursorBitmapRect_w - this->pCursorBitmapRect_y; if (this->bRedraw) {
          unsigned int v9 = 0;
          if (pMouse->ptr_90) {
            v9 = 2 * pMouse->uCursorBitmapPitch;
          }

          Vec2i point;
          point.x = pCursorBitmapPos.x;
          point.y = pCursorBitmapPos.y;

          Vec4_int_ rect;
          rect.x = pCursorBitmapRect_x;
          rect.y = pCursorBitmapRect_y;
          rect.w = pCursorBitmapRect_w;
          rect.z = pCursorBitmapRect_z;

    //      render->_4A6DF5(pCursorBitmap_sysmem, v9, &point, &rect);
    this->bRedraw = false;
        }
      }
    */
}

void Io::Mouse::DrawPickedItem() {
    if (pParty->pPickedItem.itemId == ITEM_NULL)
        return;

    std::shared_ptr<GraphicsImage> pTexture = assets->getIcon(pParty->pPickedItem.GetIconName());
    if (!pTexture) return;

    Pointi mousePos = this->position();
    Pointi drawPos = {mousePos.x + pickedItemOffset.x, mousePos.y + pickedItemOffset.y};

    if (pParty->pPickedItem.IsBroken()) {
        render->DrawQuad2D(pTexture, drawPos, colorTable.Red);
    } else if (!pParty->pPickedItem.IsIdentified()) {
        render->DrawQuad2D(pTexture, drawPos, colorTable.Green);
    } else {
        render->DrawQuad2D(pTexture, drawPos);
    }
}

void Io::Mouse::scrollWithWheel(int angle) {
    static constexpr int WHEEL_STEP = 120; // Angle between two notches of a regular mouse wheel.
    static constexpr std::pair<UIMessageType, int> UP_BUTTONS[] = {
        {UIMSG_ArrowUp, 0},
        {UIMSG_ClickAwardsUpBtn, 0},
        {UIMSG_ClickBooksBtn, std::to_underlying(BOOK_PREV_PAGE)},
        {UIMSG_ClickBooksBtn, std::to_underlying(BOOK_ZOOM_IN)}
    };
    static constexpr std::pair<UIMessageType, int> DOWN_BUTTONS[] = {
        {UIMSG_DownArrow, 0},
        {UIMSG_ClickAwardsDownBtn, 0},
        {UIMSG_ClickBooksBtn, std::to_underlying(BOOK_NEXT_PAGE)},
        {UIMSG_ClickBooksBtn, std::to_underlying(BOOK_ZOOM_OUT)}
    };

    if (GetCurrentMenuID() == MENU_NONE && current_screen_type == SCREEN_GAME) {
        _wheelAngle = 0;
        return;
    }

    _wheelAngle += angle; // Touchpads scroll by less than a notch at a time.
    int steps = _wheelAngle / WHEEL_STEP;
    _wheelAngle %= WHEEL_STEP;
    for (GUIWindow *window : lWindowList) {
        for (GUIButton *button : window->vButtons) {
            if (std::ranges::contains(steps > 0 ? UP_BUTTONS : DOWN_BUTTONS, std::pair(button->msg, static_cast<int>(button->msg_param)))) {
                for (int i = 0; i < std::abs(steps); i++)
                    engine->_messageQueue->addMessageCurrentFrame(button->msg, button->msg_param, 0);
                return;
            }
        }
    }
}

void Io::Mouse::UI_OnMouseLeftClick(bool isDoubleClick) {
    if (current_screen_type == SCREEN_VIDEO || isHoldingMouseRightButton())
        return;

    if (pGUIWindow_BranchlessDialogue && pGUIWindow_BranchlessDialogue->opcode() == EVENT_PressAnyKey) {
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
        return;
    }

    if (pGameOverWindow) {
        if (pGameOverWindow->toggleAndTestFinished())
            pGameOverWindow = nullptr;
        return;
    }

    Pointi mousePos = this->position();
    int x = mousePos.x;
    int y = mousePos.y;

    if (GetCurrentMenuID() != MENU_NONE || current_screen_type != SCREEN_GAME ||
        !keyboardInputHandler->IsStealingToggled() || !pViewport.contains(Pointi(x, y))) {
        std::list<GUIWindow*> targetedSpellUI = {pGUIWindow_CastTargetedSpell.get()};
        std::list<GUIWindow*> *checkWindowList = &lWindowList;
        if (pGUIWindow_CastTargetedSpell)
            checkWindowList = &targetedSpellUI; // Block regular UI if targeted spell casting is active.
        for (GUIWindow *win : *checkWindowList) {
            if (win->Contains(x, y)) {
                for (GUIButton *control : win->vButtons) {
                    if (control->uButtonType == BUTTON_TYPE_NORMAL) {
                        if (control->Contains(x, y)) {
                            control->field_2C_is_pushed = true;
                            engine->_messageQueue->clear();
                            engine->_messageQueue->addMessageCurrentFrame(
                                control->msg, control->msg_param, isDoubleClick);
                            return;
                        }
                        continue;
                    }
                    if (control->uButtonType == BUTTON_TYPE_CHARACTER) { // adventurers portraits click
                        if (control->containsOval(mousePos)) {
                            control->field_2C_is_pushed = true;
                            engine->_messageQueue->clear();
                            engine->_messageQueue->addMessageCurrentFrame(control->msg, control->msg_param, 0);
                            return;
                        }
                        continue;
                    }
                    if (control->uButtonType == BUTTON_TYPE_SKILLS) { // clicking skills
                        if (control->Contains(x, y)) {
                            control->field_2C_is_pushed = true;
                            engine->_messageQueue->clear();
                            engine->_messageQueue->addMessageCurrentFrame(control->msg, control->msg_param, 0);
                            return;
                        }
                        continue;
                    }
                }
                // absorb event if its within this windows boundary
                // prevent hidden buttons being pressed
                break;
            }
        }
        return;
    }

    Vis_PIDAndDepth picked_object = engine->PickMouseForInteraction();

    ObjectType type = picked_object.pid.type();
    if (type == OBJECT_Actor && pParty->hasActiveCharacter() &&
        pParty->activeCharacter().CanAct() &&
        pParty->activeCharacter().CanSteal()) {
        engine->_messageQueue->addMessageCurrentFrame(
            UIMSG_STEALFROMACTOR,
            picked_object.pid.id(),
            0
        );

        if (pParty->bTurnBasedModeOn && pTurnEngine->turn_stage == TE_MOVEMENT)
            pTurnEngine->flags |= TE_END_MOVEMENT_EARLY;
    }
}

void Io::Mouse::SetMouseLook(MouseLookState look) {
    if (look == MouseLookState::Suspended && _mouseLook == MouseLookState::Disabled) return;

    if (_mouseLook != look) {
        _position = pViewport.center();
        warpMouse(_position);
        window->setMouseRelative(look == MouseLookState::Enabled);
    }
    _mouseLook = look;
}

void Io::Mouse::ToggleMouseLook() {
    // Toggle between enabled and disabled - suspended is treated as enabled
    if (_mouseLook == MouseLookState::Disabled) {
        SetMouseLook(MouseLookState::Enabled);
    } else {
        SetMouseLook(MouseLookState::Disabled);
    }
    engine->config->settings.MouseLookEnabled.setValue(_mouseLook == MouseLookState::Enabled);
}

void Io::Mouse::DoMouseLook(Pointi relChange) {
    if (_mouseLook != MouseLookState::Enabled)
        return;

    if (isHoldingMouseRightButton() && engine->resources()->isMm6() && !engine->config->settings.MouseLookWhileRightClick.value())
        return;

    float modX = relChange.x * engine->config->settings.MouseLookSensitivity.value();
    float modY = relChange.y * engine->config->settings.MouseLookSensitivity.value() * engine->config->settings.MouseLookVerticalSensitivity.value();
    pParty->_viewPitch -= modY;
    pParty->_viewPitch = std::clamp(pParty->_viewPitch, -320, 320);
    pParty->_viewYaw -= modX;
    pParty->_viewYaw &= TrigLUT.uDoublePiMask;
}

void Io::Mouse::RestoreMouseLook() {
    if (_mouseLook == MouseLookState::Suspended)
        SetMouseLook(MouseLookState::Enabled);
}

/**
 * @param window                        Window with a menu.
 * @param index                         Index of a menu item.
 * @return                              Whether the item is there and not hidden, like a coach that doesn't leave today.
 */
static bool isMenuItemVisible(GUIWindow *window, int index) {
    GUIButton *button = window->GetControl(index);
    return button && button->rect.h > 0;
}

/**
 * Moves the selection to the next visible item of a menu, and from one end to the other.
 *
 * @param window                        Window with the menu.
 * @param step                          1 to go down, -1 to go up.
 */
static void moveMenuSelection(GUIWindow *window, int step) {
    for (int i = 0; i < window->pNumPresenceButton; i++) {
        int item = window->pCurrentPosActiveItem - window->pStartingPosActiveItem + step;
        window->pCurrentPosActiveItem = window->pStartingPosActiveItem + (item + window->pNumPresenceButton) % window->pNumPresenceButton;
        if (isMenuItemVisible(window, window->pCurrentPosActiveItem))
            break;
    }
}

// TODO(pskelton): Move this to keyboard
bool UI_OnKeyDown(PlatformKey key) {
    for (GUIWindow *win : lWindowList) {
        if (win->eWindowType == WINDOW_LOAD || win->eWindowType == WINDOW_SAVE) {
            bool isUp = keyboardActionMapping->isBound(INPUT_ACTION_DIALOG_UP, key);
            if (isUp || keyboardActionMapping->isBound(INPUT_ACTION_DIALOG_DOWN, key))
                static_cast<GUIWindow_SaveLoad *>(win)->moveSelection(isUp ? -1 : 1);
            return true;
        }
        if (!win->receives_keyboard_input)
            continue;

        if (keyboardActionMapping->isBound(INPUT_ACTION_DIALOG_LEFT, key)) {
            if (win->pCurrentPosActiveItem - win->pStartingPosActiveItem - win->_selectStep >= 0) {
                win->pCurrentPosActiveItem -= win->_selectStep;
                if (current_screen_type == SCREEN_PARTY_CREATION)
                    pAudioPlayer->playUISound(SOUND_SelectingANewCharacter);
            }
            if (win->_msgOnKeyboardSelect) {
                GUIButton *pButton = win->GetControl(win->pCurrentPosActiveItem);
                engine->_messageQueue->addMessageCurrentFrame(pButton->msg, pButton->msg_param, 0);
            }
            break;
        } else if (keyboardActionMapping->isBound(INPUT_ACTION_DIALOG_RIGHT, key)) {
            int newPos = win->pCurrentPosActiveItem + win->_selectStep;
            if (newPos < win->pNumPresenceButton + win->pStartingPosActiveItem) {
                win->pCurrentPosActiveItem = newPos;
                if (current_screen_type == SCREEN_PARTY_CREATION)
                    pAudioPlayer->playUISound(SOUND_SelectingANewCharacter);
            }
            if (win->_msgOnKeyboardSelect) {
                GUIButton *pButton = win->GetControl(win->pCurrentPosActiveItem);
                engine->_messageQueue->addMessageCurrentFrame(pButton->msg, pButton->msg_param, 0);
            }
            break;
        } else if (keyboardActionMapping->isBound(INPUT_ACTION_DIALOG_DOWN, key)) {
            moveMenuSelection(win, 1);
            if (win->_msgOnKeyboardSelect) {
                GUIButton *pButton = win->GetControl(win->pCurrentPosActiveItem);
                engine->_messageQueue->addMessageCurrentFrame(pButton->msg, pButton->msg_param, 0);
            }
            return true;
        } else if (key == PlatformKey::KEY_SELECT) {
            Pointi mousePos = EngineIocContainer::ResolveMouse()->position();
            int uClickX = mousePos.x;
            int uClickY = mousePos.y;
            int v4 = win->pStartingPosActiveItem;
            int v28 = v4 + win->pNumPresenceButton;
            if (v4 < v4 + win->pNumPresenceButton) {
                while (true) {
                    GUIButton *pButton = win->GetControl(v4);
                    if (pButton->Contains(uClickX, uClickY)) // test for StatsTab in PlayerCreation Window
                        break;
                    ++v4;
                    if (v4 >= v28)
                        return false;
                }
                win->pCurrentPosActiveItem = v4;
                return true;
            }
            break;
        } else if (keyboardActionMapping->isBound(INPUT_ACTION_DIALOG_UP, key)) {
            moveMenuSelection(win, -1);
            if (win->_msgOnKeyboardSelect) {
                GUIButton *pButton = win->GetControl(win->pCurrentPosActiveItem);
                engine->_messageQueue->addMessageCurrentFrame(pButton->msg, pButton->msg_param, 0);
            }
            return true;
        } else if (keyboardActionMapping->isBound(INPUT_ACTION_DIALOG_PRESS, key)) {
            if (!isMenuItemVisible(win, win->pCurrentPosActiveItem))
                continue;
            GUIButton *pButton = win->GetControl(win->pCurrentPosActiveItem);
            engine->_messageQueue->addMessageCurrentFrame(pButton->msg, pButton->msg_param, 0);
        } else if (key == PlatformKey::KEY_PAGEDOWN) { // not button event from user, but a call from GUI_UpdateWindows to track mouse
            if (!win->_msgOnKeyboardSelect) {
                Pointi mousePos = EngineIocContainer::ResolveMouse()->position();
                int uClickX = mousePos.x;
                int uClickY = mousePos.y;
                int v29 = win->pStartingPosActiveItem + win->pNumPresenceButton;
                for (int v4 = win->pStartingPosActiveItem; v4 < v29; ++v4) {
                    GUIButton *pButton = win->GetControl(v4);
                    if (!pButton)
                        continue;
                    if (pButton->Contains(uClickX, uClickY)) {
                        win->pCurrentPosActiveItem = v4;
                        return true;
                    }
                }
            }
            break;
        }
    }

    return 0;
}

void Io::Mouse::warpMouse(Pointi position) {
    // Map position to output window coords
    Pointi pos = render->MapToPresent(position);
    window->warpMouse(pos);
}
