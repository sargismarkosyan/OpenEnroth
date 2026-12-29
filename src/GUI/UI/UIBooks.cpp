#include <cstdlib>
#include <memory>

#include "Engine/Engine.h"
#include "Engine/Localization.h"
#include "Engine/AssetsManager.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Timer.h"

#include "GUI/GUIFont.h"
#include "GUI/GUIButton.h"
#include "GUI/UI/UIBooks.h"
#include "GUI/UI/UIGame.h"

#include "Media/Audio/AudioPlayer.h"

GUIWindow_Book::~GUIWindow_Book() {
    pAudioPlayer->playUISound(SOUND_closebook);

    pChildBooksOverlay = nullptr;
}

GUIWindow_Book::GUIWindow_Book() : GUIWindow(WINDOW_BOOK, {0, 0}, render->GetRenderDimensions()) {
    initializeFonts();
    bool isMm6 = engine->resources()->isMm6();
    if (isMm6) {
        _mm6Book = assets->getIcon("book");
        _mm6ExitTab = assets->getIcon("tabexit");
        frameRect.w = 468; // Leaves the buttons of the other books clickable.
    }
    CreateButton(isMm6 ? Pointi(360, 332) : Pointi(475, 445), isMm6 ? Sizei(55, 17) : Sizei(158, 34), BUTTON_TYPE_NORMAL, 0, UIMSG_Escape, 0,
                 INPUT_ACTION_INVALID, localization->str(LSTR_EXIT_DIALOGUE));
    current_screen_type = SCREEN_BOOKS;
    gameTimer->setPaused(true);
}

void GUIWindow_Book::initializeFonts() {
    pAudioPlayer->playUISound(SOUND_openbook);

    ui_book_map_frame = assets->getIcon("mapbordr");

    if (!assets->pFontBookCalendar)
        assets->pFontBookCalendar = GUIFont::LoadFont("book.fnt");
    if (!assets->pFontBookTitle)
        assets->pFontBookTitle = GUIFont::LoadFont("book2.fnt");
    if (!assets->pFontBookOnlyShadow)
        assets->pFontBookOnlyShadow = GUIFont::LoadFont("autonote.fnt");
    if (!assets->pFontBookLloyds)
        assets->pFontBookLloyds = GUIFont::LoadFont("spell.fnt");
}

void GUIWindow_Book::drawBackground(const std::shared_ptr<GraphicsImage> &background) {
    if (engine->resources()->isMm6()) {
        render->DrawQuad2D(_mm6Book, {8, 8});
        render->DrawQuad2D(_mm6ExitTab, {360, 332});
        if (background)
            render->DrawQuad2D(background, {47, 22});
    } else {
        render->DrawQuad2D(ui_exit_cancel_button_background, {471, 445});
        render->DrawQuad2D(background, pViewport.topLeft());
    }
}

Pointi GUIWindow_Book::tabPosition(int row, Pointi mm7Offset) {
    return engine->resources()->isMm6() ? Pointi(415, 13 + 35 * row) : pViewport.topLeft() + mm7Offset;
}

void GUIWindow_Book::drawTab(int row, const std::shared_ptr<GraphicsImage> &image, bool isPressed, Pointi mm7Offset) {
    Pointi position = tabPosition(row, mm7Offset);
    if (engine->resources()->isMm6() && !isPressed)
        position.x += 3;
    render->DrawQuad2D(image, position);
}

void GUIWindow_Book::bookButtonClicked(BookButtonAction action) {
    _bookButtonClicked = BOOK_BUTTON_PRESSED_FRAMES;
    _bookButtonAction = action;
}

GUIWindow_BooksButtonOverlay::GUIWindow_BooksButtonOverlay(Pointi position, Sizei dimensions, GUIButton *button, std::string_view hint) :
    GUIWindow(WINDOW_BOOKS_BUTTON_OVERLAY, position, dimensions, hint),
    _button(button)
{}

void GUIWindow_BooksButtonOverlay::Update() {
    render->DrawQuad2D(_button->vTextures[0], engine->resources()->isMm6() ? _button->rect.topLeft() : frameRect.topLeft());
}
