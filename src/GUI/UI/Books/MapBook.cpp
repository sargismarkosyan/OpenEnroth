#include "MapBook.h"

#include <memory>
#include <utility>

#include "Engine/AssetsManager.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Localization.h"
#include "Engine/Party.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Engine.h"

#include "GUI/GUIButton.h"
#include "GUI/Widgets/MapBookWidget.h"

#include "Media/Audio/AudioPlayer.h"

std::shared_ptr<GraphicsImage> ui_book_map_background;

GUIWindow_MapBook::GUIWindow_MapBook() {
    this->eWindowType = WINDOW_MAPS_BOOK;
    bool isMm6 = engine->resources()->isMm6();
    viewparams->sViewCenterX = pParty->pos.x;
    viewparams->sViewCenterY = pParty->pos.y;
    viewparams->ClampMapViewPosition();
    pChildBooksOverlay = std::make_unique<GUIWindow_BooksButtonOverlay>(Pointi{546, 353}, Sizei{0, 0}, pBtn_Maps);

    if (!isMm6)
        ui_book_map_background = assets->getIcon("sbmap");
    ui_book_button1_on = assets->getIcon(isMm6 ? "zoom+off" : "zoom-on");
    ui_book_button2_on = assets->getIcon(isMm6 ? "zoom-off" : "zoot-on");
    ui_book_button3_on = assets->getIcon(isMm6 ? "tabNoff" : "tabNon");
    ui_book_button4_on = assets->getIcon(isMm6 ? "tabSoff" : "tabSon");
    ui_book_button5_on = assets->getIcon(isMm6 ? "tabEoff" : "tabEon");
    ui_book_button6_on = assets->getIcon(isMm6 ? "tabWoff" : "tabWon");
    ui_book_button1_off = assets->getIcon(isMm6 ? "zoom+on" : "zoom-off");
    ui_book_button2_off = assets->getIcon(isMm6 ? "zoom-on" : "zoot-off");
    ui_book_button3_off = assets->getIcon(isMm6 ? "tabNon" : "tabNoff");
    ui_book_button4_off = assets->getIcon(isMm6 ? "tabSon" : "tabSoff");
    ui_book_button5_off = assets->getIcon(isMm6 ? "tabEon" : "tabEoff");
    ui_book_button6_off = assets->getIcon(isMm6 ? "tabWon" : "tabWoff");

    pBtn_Book_1 = CreateButton("MapBook_ZoomIn", tabPosition(0, {398, 1}), {50, 34}, BUTTON_TYPE_NORMAL, 0, UIMSG_ClickBooksBtn,
         std::to_underlying(BOOK_ZOOM_IN), INPUT_ACTION_ZOOM_IN, localization->str(LSTR_ZOOM_IN), {ui_book_button1_on});
    pBtn_Book_2 = CreateButton("MapBook_ZoomOut", tabPosition(1, {398, 38}), {50, 34}, BUTTON_TYPE_NORMAL, 0, UIMSG_ClickBooksBtn,
         std::to_underlying(BOOK_ZOOM_OUT), INPUT_ACTION_ZOOM_OUT, localization->str(LSTR_ZOOM_OUT), {ui_book_button2_on});
    pBtn_Book_3 = CreateButton("MapBook_Up", tabPosition(3, {397, 113}), {50, 34}, BUTTON_TYPE_NORMAL, 0, UIMSG_ClickBooksBtn,
         std::to_underlying(BOOK_SCROLL_UP), INPUT_ACTION_DIALOG_UP, localization->str(LSTR_SCROLL_UP), {ui_book_button3_on});
    pBtn_Book_4 = CreateButton("MapBook_Down", tabPosition(4, {397, 150}), {50, 34}, BUTTON_TYPE_NORMAL, 0, UIMSG_ClickBooksBtn,
         std::to_underlying(BOOK_SCROLL_DOWN), INPUT_ACTION_DIALOG_DOWN, localization->str(LSTR_SCROLL_DOWN), {ui_book_button4_on});
    pBtn_Book_5 = CreateButton("MapBook_Right", tabPosition(6, {397, 188}), {50, 34}, BUTTON_TYPE_NORMAL, 0, UIMSG_ClickBooksBtn,
         std::to_underlying(BOOK_SCROLL_RIGHT), INPUT_ACTION_DIALOG_RIGHT, localization->str(LSTR_SCROLL_RIGHT), {ui_book_button5_on});
    pBtn_Book_6 = CreateButton("MapBook_Left", tabPosition(5, {397, 226}), {50, 34}, BUTTON_TYPE_NORMAL, 0, UIMSG_ClickBooksBtn,
         std::to_underlying(BOOK_SCROLL_LEFT), INPUT_ACTION_DIALOG_LEFT, localization->str(LSTR_SCROLL_LEFT), {ui_book_button6_on});
}

void GUIWindow_MapBook::Update() {
    bool isMm6 = engine->resources()->isMm6();
    drawBackground(ui_book_map_background);

    auto [minX, maxX] = viewparams->GetMapViewMinMaxX();
    auto [minY, maxY] = viewparams->GetMapViewMinMaxY();

    if ((_bookButtonClicked && _bookButtonAction == BOOK_ZOOM_IN) || viewparams->uMapBookMapZoom / 128 >= 12) {
        drawTab(0, ui_book_button1_off, true, {408, 2});
    } else {
        drawTab(0, ui_book_button1_on, false, {398, 1});
    }

    if ((_bookButtonClicked && _bookButtonAction == BOOK_ZOOM_OUT) || viewparams->uMapBookMapZoom / 128 <= 3) {
        drawTab(1, ui_book_button2_off, true, {408, 38});
    } else {
        drawTab(1, ui_book_button2_on, false, {398, 38});
    }

    if (_bookButtonClicked && _bookButtonAction == BOOK_SCROLL_UP || (!isMm6 && viewparams->sViewCenterY >= maxY)) {
        drawTab(3, ui_book_button3_off, true, {408, 113});
    } else {
        drawTab(3, ui_book_button3_on, false, {398, 113});
    }

    if (_bookButtonClicked && _bookButtonAction == BOOK_SCROLL_DOWN || (!isMm6 && viewparams->sViewCenterY <= minY)) {
        drawTab(4, ui_book_button4_off, true, {408, 150});
    } else {
        drawTab(4, ui_book_button4_on, false, {399, 150});
    }

    if (_bookButtonClicked && _bookButtonAction == BOOK_SCROLL_RIGHT || (!isMm6 && viewparams->sViewCenterX >= maxX)) {
        drawTab(6, ui_book_button5_off, true, {408, 188});
    } else {
        drawTab(6, ui_book_button5_on, false, {397, 188});
    }

    if (_bookButtonClicked && _bookButtonAction == BOOK_SCROLL_LEFT || (!isMm6 && viewparams->sViewCenterX <= minX)) {
        drawTab(5, ui_book_button6_off, true, {408, 226});
    } else {
        drawTab(5, ui_book_button6_on, false, {397, 226});
    }

    if (_bookButtonClicked == BOOK_BUTTON_PRESSED_FRAMES) {
        if (_bookButtonAction == BOOK_ZOOM_IN && viewparams->uMapBookMapZoom / 128 < 12) {
            pAudioPlayer->playUISound(SOUND_StartMainChoice02);
            viewparams->CenterOnPartyZoomIn();
        } else if (_bookButtonAction == BOOK_ZOOM_OUT && viewparams->uMapBookMapZoom / 128 > 3) {
            pAudioPlayer->playUISound(SOUND_StartMainChoice02);
            viewparams->CenterOnPartyZoomOut();
        } else if (_bookButtonAction == BOOK_SCROLL_UP && viewparams->sViewCenterY < maxY) {
            pAudioPlayer->playUISound(SOUND_StartMainChoice02);
            viewparams->MapViewUp();
        } else if (_bookButtonAction == BOOK_SCROLL_DOWN && viewparams->sViewCenterY > minY) {
            pAudioPlayer->playUISound(SOUND_StartMainChoice02);
            viewparams->MapViewDown();
        } else if (_bookButtonAction == BOOK_SCROLL_RIGHT && viewparams->sViewCenterX < maxX) {
            pAudioPlayer->playUISound(SOUND_StartMainChoice02);
            viewparams->MapViewRight();
        } else if (_bookButtonAction == BOOK_SCROLL_LEFT && viewparams->sViewCenterX > minX) {
            pAudioPlayer->playUISound(SOUND_StartMainChoice02);
            viewparams->MapViewLeft();
        }
    }

    if (_bookButtonClicked)
        _bookButtonClicked--;

    render->DrawQuad2D(ui_book_map_frame, {75, 22});
    DrawBook_Map_sub(97, 49, 361, 313);
    render->ResetUIClipRect();


    Recti map_window = pViewport;
    if (const MapData *map = engine->currentMapData())
        DrawTitleText(assets->pFontBookTitle.get(), isMm6 ? 0 : -14, 12, ui_book_map_title_color, map->name, 3, map_window);

    if (isMm6)
        return; // Doesn't show the coordinates.

    auto party_coordinates = localization->format(LSTR_X_D_Y_D, static_cast<int>(pParty->pos.x), static_cast<int>(pParty->pos.y));

    map_window.x = 0;
    DrawTitleText(assets->pFontComic.get(), 0, 320, ui_book_map_coordinates_color, party_coordinates, 0, map_window);
}
