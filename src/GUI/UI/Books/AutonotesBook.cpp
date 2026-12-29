#include <memory>

#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/Localization.h"
#include "Engine/Party.h"
#include "Engine/Resources/ResourceManager.h"

#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/Tables/AutonoteTable.h"
#include "Engine/mm7_data.h"

#include "GUI/GUIButton.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/Books/AutonotesBook.h"

#include "Media/Audio/AudioPlayer.h"

std::shared_ptr<GraphicsImage> ui_book_autonotes_background;

AutonoteType autonoteBookDisplayType;

void GUIWindow_AutonotesBook::recalculateCurrentNotesTypePages() {
    _startingNotesIdx = 0;
    _currentPage = 0;
    _currentPageNotes = 0;
    _activeNotesIdx.clear();
    for (int i : pParty->_autonoteBits.indices())
        if (pParty->_autonoteBits[i] && autonoteBookDisplayType == pAutonoteTxt[i].eType && !pAutonoteTxt[i].pText.empty())
            _activeNotesIdx.push_back(i);
}

GUIWindow_AutonotesBook::GUIWindow_AutonotesBook() : GUIWindow_Book() {
    this->eWindowType = WINDOW_AUTONOTES_BOOK;

    pChildBooksOverlay = std::make_unique<GUIWindow_BooksButtonOverlay>(Pointi{527, 353}, Sizei{0, 0}, pBtn_Autonotes);
    bFlashAutonotesBook = false;
    bool isMm6 = engine->resources()->isMm6();

    ui_book_autonotes_background = assets->getIcon(isMm6 ? "note_bg" : "sbautnot");
    ui_book_quest_div_bar = assets->getIcon("divbar");

    ui_book_button1_on = assets->getIcon(isMm6 ? "tab--off" : "tab-an-6b");
    ui_book_button2_on = assets->getIcon(isMm6 ? "tab+off" : "tab-an-7b");
    ui_book_button3_on = assets->getIcon(isMm6 ? "anot1on" : "tab-an-1b");
    ui_book_button4_on = assets->getIcon(isMm6 ? "anot2on" : "tab-an-2b");
    ui_book_button5_on = assets->getIcon(isMm6 ? "anot3on" : "tab-an-3b");
    ui_book_button6_on = assets->getIcon(isMm6 ? "anot5on" : "tab-an-5b");
    ui_book_button7_on = assets->getIcon(isMm6 ? "anot4on" : "tab-an-4b");
    ui_book_button8_on = assets->getIcon("tab-an-8b");
    ui_book_button1_off = assets->getIcon(isMm6 ? "tab--on" : "tab-an-6a");
    ui_book_button2_off = assets->getIcon(isMm6 ? "tab+on" : "tab-an-7a");
    ui_book_button3_off = assets->getIcon(isMm6 ? "anot1off" : "tab-an-1a");
    ui_book_button4_off = assets->getIcon(isMm6 ? "anot2off" : "tab-an-2a");
    ui_book_button5_off = assets->getIcon(isMm6 ? "anot3off" : "tab-an-3a");
    ui_book_button6_off = assets->getIcon(isMm6 ? "anot5off" : "tab-an-5a");
    ui_book_button7_off = assets->getIcon(isMm6 ? "anot4off" : "tab-an-4a");
    ui_book_button8_off = assets->getIcon("tab-an-8a");

    pBtn_Book_1 = CreateButton("AutonotesBook_Previous", tabPosition(1, {398, 1}), {50, 34}, BUTTON_TYPE_NORMAL, 0,
        UIMSG_ClickBooksBtn, std::to_underlying(BOOK_PREV_PAGE), INPUT_ACTION_DIALOG_LEFT, localization->str(LSTR_SCROLL_DOWN), {ui_book_button1_on});
    pBtn_Book_2 = CreateButton("AutonotesBook_Next", tabPosition(0, {398, 38}), {50, 34}, BUTTON_TYPE_NORMAL, 0,
        UIMSG_ClickBooksBtn, std::to_underlying(BOOK_NEXT_PAGE), INPUT_ACTION_DIALOG_RIGHT, localization->str(LSTR_SCROLL_UP), {ui_book_button2_on});
    pBtn_Book_3 = CreateButton(tabPosition(3, {398, 113}), {50, 34}, BUTTON_TYPE_NORMAL, 0,
        UIMSG_ClickBooksBtn, std::to_underlying(BOOK_NOTES_POTION), INPUT_ACTION_INVALID, localization->str(LSTR_POTION_NOTES), {ui_book_button3_on});
    pBtn_Book_4 = CreateButton(tabPosition(4, {399, 150}), {50, 34}, BUTTON_TYPE_NORMAL, 0,
        UIMSG_ClickBooksBtn, std::to_underlying(BOOK_NOTES_FOUNTAIN), INPUT_ACTION_INVALID, localization->str(LSTR_FOUNTAIN_NOTES), {ui_book_button4_on});
    pBtn_Book_5 = CreateButton(tabPosition(5, {397, 188}), {50, 34}, BUTTON_TYPE_NORMAL, 0,
        UIMSG_ClickBooksBtn, std::to_underlying(BOOK_NOTES_OBELISK), INPUT_ACTION_INVALID, localization->str(LSTR_OBELISK_NOTES), {ui_book_button5_on});
    pBtn_Book_6 = CreateButton(tabPosition(6, {397, 226}), {50, 34}, BUTTON_TYPE_NORMAL, 0,
        UIMSG_ClickBooksBtn, std::to_underlying(BOOK_NOTES_SEER), INPUT_ACTION_INVALID, localization->str(LSTR_SEER_NOTES), {ui_book_button6_on});
    pBtn_Autonotes_Misc = CreateButton(tabPosition(7, {397, 264}), {50, 34}, BUTTON_TYPE_NORMAL, 0,
        UIMSG_ClickBooksBtn, std::to_underlying(BOOK_NOTES_MISC), INPUT_ACTION_INVALID, localization->str(LSTR_MISCELLANEOUS_NOTES), {ui_book_button7_on});
    if (!isMm6)
        pBtn_Autonotes_Instructors = CreateButton(pViewport.topLeft() + Pointi(397, 302), {50, 34}, BUTTON_TYPE_NORMAL, 0,
            UIMSG_ClickBooksBtn, std::to_underlying(BOOK_NOTES_INSTRUCTORS), INPUT_ACTION_INVALID, localization->str(LSTR_INSTRUCTORS), {ui_book_button8_on});

    recalculateCurrentNotesTypePages();
}

void GUIWindow_AutonotesBook::Update() {
    int pTextHeight;
    bool noteTypeChanged = false;

    drawBackground(ui_book_autonotes_background);
    if ((_bookButtonClicked && _bookButtonAction == BOOK_PREV_PAGE) || !_startingNotesIdx) {
        drawTab(1, ui_book_button1_off, true, {407, 2});
    } else {
        drawTab(1, ui_book_button1_on, false, {398, 1});
    }

    if ((_bookButtonClicked && _bookButtonAction == BOOK_NEXT_PAGE) || (_startingNotesIdx + _currentPageNotes) >= _activeNotesIdx.size()) {
        drawTab(0, ui_book_button2_off, true, {407, 38});
    } else {
        drawTab(0, ui_book_button2_on, false, {398, 38});
    }

    if (_bookButtonClicked && _bookButtonAction == BOOK_NOTES_POTION) {
        if (autonoteBookDisplayType == AUTONOTE_POTION_RECIPE) {
            drawTab(3, ui_book_button3_on, true, {398, 113});
        } else {
            pAudioPlayer->playUISound(SOUND_StartMainChoice02);
            autonoteBookDisplayType = AUTONOTE_POTION_RECIPE;
            noteTypeChanged = true;
            drawTab(3, ui_book_button3_on, true, {398, 113});
        }
    } else {
        if (autonoteBookDisplayType == AUTONOTE_POTION_RECIPE) {
            drawTab(3, ui_book_button3_on, true, {398, 113});
        } else {
            drawTab(3, ui_book_button3_off, false, {408, 113});
        }
    }

    if (_bookButtonClicked && _bookButtonAction == BOOK_NOTES_FOUNTAIN) {
        if (autonoteBookDisplayType == AUTONOTE_STAT_HINT) {
            drawTab(4, ui_book_button4_on, true, {399, 150});
        } else {
            pAudioPlayer->playUISound(SOUND_StartMainChoice02);
            autonoteBookDisplayType = AUTONOTE_STAT_HINT;
            noteTypeChanged = true;
            drawTab(4, ui_book_button4_on, true, {399, 150});
        }
    } else {
        if (autonoteBookDisplayType == AUTONOTE_STAT_HINT) {
            drawTab(4, ui_book_button4_on, true, {399, 150});
        } else {
            drawTab(4, ui_book_button4_off, false, {408, 150});
        }
    }

    if (_bookButtonClicked && _bookButtonAction == BOOK_NOTES_OBELISK) {
        if (autonoteBookDisplayType == AUTONOTE_OBELISK) {
            drawTab(5, ui_book_button5_on, true, {397, 188});
        } else {
            pAudioPlayer->playUISound(SOUND_StartMainChoice02);
            autonoteBookDisplayType = AUTONOTE_OBELISK;
            noteTypeChanged = true;
            drawTab(5, ui_book_button5_on, true, {397, 188});
        }
    } else {
        if (autonoteBookDisplayType == AUTONOTE_OBELISK) {
            drawTab(5, ui_book_button5_on, true, {397, 188});
        } else {
            drawTab(5, ui_book_button5_off, false, {408, 188});
        }
    }

    if (_bookButtonClicked && _bookButtonAction == BOOK_NOTES_SEER) {
        if (autonoteBookDisplayType == AUTONOTE_SEER) {
            drawTab(6, ui_book_button6_on, true, {397, 226});
        } else {
            pAudioPlayer->playUISound(SOUND_StartMainChoice02);
            autonoteBookDisplayType = AUTONOTE_SEER;
            noteTypeChanged = true;
            drawTab(6, ui_book_button6_on, true, {397, 226});
        }
    } else {
        if (autonoteBookDisplayType == AUTONOTE_SEER) {
            drawTab(6, ui_book_button6_on, true, {397, 226});
        } else {
            drawTab(6, ui_book_button6_off, false, {408, 226});
        }
    }

    if (_bookButtonClicked && _bookButtonAction == BOOK_NOTES_MISC) {
        if (autonoteBookDisplayType == AUTONOTE_MISC) {
            drawTab(7, ui_book_button7_on, true, {397, 264});
        } else {
            pAudioPlayer->playUISound(SOUND_StartMainChoice02);
            autonoteBookDisplayType = AUTONOTE_MISC;
            noteTypeChanged = true;
            drawTab(7, ui_book_button7_on, true, {397, 264});
        }
    } else {
        if (autonoteBookDisplayType == AUTONOTE_MISC) {
            drawTab(7, ui_book_button7_on, true, {397, 264});
        } else {
            drawTab(7, ui_book_button7_off, false, {408, 263});
        }
    }

    if (engine->resources()->isMm6()) {
        // Has no instructors tab.
    } else if (_bookButtonClicked && _bookButtonAction == BOOK_NOTES_INSTRUCTORS) {
        if (autonoteBookDisplayType == AUTONOTE_TEACHER) {
            drawTab(8, ui_book_button8_on, true, {397, 302});
        } else {
            pAudioPlayer->playUISound(SOUND_StartMainChoice02);
            autonoteBookDisplayType = AUTONOTE_TEACHER;
            noteTypeChanged = true;
            drawTab(8, ui_book_button8_on, true, {397, 302});
        }
    } else {
        if (autonoteBookDisplayType == AUTONOTE_TEACHER) {
            drawTab(8, ui_book_button8_on, true, {397, 302});
        } else {
            drawTab(8, ui_book_button8_off, false, {408, 302});
        }
    }

    // for title
    DrawTitleText(assets->pFontBookTitle.get(), 0, 22, ui_book_autonotes_title_color, localization->str(LSTR_AUTO_NOTES), 3, pViewport);

    // for other text
    Recti autonotes_frameRect(48, 70, 360, 264);

    if (_bookButtonClicked == BOOK_BUTTON_PRESSED_FRAMES) {
        if (_bookButtonAction >= BOOK_NOTES_POTION && _bookButtonAction <= BOOK_NOTES_INSTRUCTORS) {
            if (noteTypeChanged)
                recalculateCurrentNotesTypePages();
        } else {
            if (_bookButtonAction == BOOK_NEXT_PAGE && (_startingNotesIdx + _currentPageNotes) < _activeNotesIdx.size()) {
                pAudioPlayer->playUISound(SOUND_openbook);
                _startingNotesIdx += _currentPageNotes;
                _notesPerPage[_currentPage] = _currentPageNotes;
                _currentPage++;
            }
            if (_bookButtonAction == BOOK_PREV_PAGE && _startingNotesIdx) {
                pAudioPlayer->playUISound(SOUND_openbook);
                _currentPage--;
                _startingNotesIdx -= _notesPerPage[_currentPage];
            }
        }
    }

    if (_bookButtonClicked)
        _bookButtonClicked--;

    _currentPageNotes = 0;

    for (int i = _startingNotesIdx; i < _activeNotesIdx.size(); ++i) {
        _currentPageNotes++;

        DrawText(assets->pFontBookOnlyShadow.get(), {1, 0}, ui_book_autonotes_text_color, pAutonoteTxt[_activeNotesIdx[i]].pText, autonotes_frameRect);
        pTextHeight = assets->pFontBookOnlyShadow->CalcTextHeight(pAutonoteTxt[_activeNotesIdx[i]].pText, autonotes_frameRect.w, 1);
        if ((autonotes_frameRect.y + pTextHeight) > autonotes_frameRect.h)
            break;

        render->DrawQuad2D(ui_book_quest_div_bar, {100, autonotes_frameRect.y + pTextHeight + 12});
        autonotes_frameRect.y = (autonotes_frameRect.y + pTextHeight) + 24;
    }
}
