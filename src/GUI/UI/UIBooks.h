#pragma once

#include <memory>
#include <string>

#include "GUI/GUIWindow.h"

class GraphicsImage;

enum class BookButtonAction {
    BOOK_ZOOM_IN = 0,
    BOOK_ZOOM_OUT = 1,
    BOOK_SCROLL_UP = 2,
    BOOK_SCROLL_DOWN = 3,
    BOOK_SCROLL_RIGHT = 4,
    BOOK_SCROLL_LEFT = 5,
    BOOK_NOTES_POTION = 6,
    BOOK_NOTES_FOUNTAIN = 7,
    BOOK_NOTES_OBELISK = 8,
    BOOK_NOTES_SEER = 9,
    BOOK_NOTES_MISC = 10,
    BOOK_NOTES_INSTRUCTORS = 11,
    BOOK_NEXT_PAGE = 12,
    BOOK_PREV_PAGE = 13,

    BOOK_BUTTON_FIRST = BOOK_ZOOM_IN,
    BOOK_BUTTON_LAST = BOOK_PREV_PAGE
};
using enum BookButtonAction;

class GUIWindow_Book : public GUIWindow {
 public:
    GUIWindow_Book();
    virtual ~GUIWindow_Book();

    void bookButtonClicked(BookButtonAction action);

 protected:
    /**
     * Draws the book and the exit button.
     *
     * @param background                Background of the page, or null for an empty page of an MM6 book.
     */
    void drawBackground(const std::shared_ptr<GraphicsImage> &background);

    /**
     * @param row                       Row of the tab in an MM6 book, from the top.
     * @param mm7Offset                 Position of the tab in an MM7 book, relative to the viewport.
     * @return                          Position of the tab on the screen.
     */
    static Pointi tabPosition(int row, Pointi mm7Offset);

    /**
     * @param row                       Row of the tab in an MM6 book, from the top.
     * @param image                     Picture of the tab.
     * @param isPressed                 Whether the picture shows a pressed tab, MM6 draws these a bit to the left.
     * @param mm7Offset                 Position of the tab in an MM7 book, relative to the viewport.
     */
    static void drawTab(int row, const std::shared_ptr<GraphicsImage> &image, bool isPressed, Pointi mm7Offset);

    std::unique_ptr<GUIWindow> pChildBooksOverlay;

    std::shared_ptr<GraphicsImage> ui_book_button8_off;
    std::shared_ptr<GraphicsImage> ui_book_button8_on;
    std::shared_ptr<GraphicsImage> ui_book_button7_off;
    std::shared_ptr<GraphicsImage> ui_book_button7_on;
    std::shared_ptr<GraphicsImage> ui_book_button6_off;
    std::shared_ptr<GraphicsImage> ui_book_button6_on;
    std::shared_ptr<GraphicsImage> ui_book_button5_off;
    std::shared_ptr<GraphicsImage> ui_book_button5_on;
    std::shared_ptr<GraphicsImage> ui_book_button4_off;
    std::shared_ptr<GraphicsImage> ui_book_button4_on;
    std::shared_ptr<GraphicsImage> ui_book_button3_off;
    std::shared_ptr<GraphicsImage> ui_book_button3_on;
    std::shared_ptr<GraphicsImage> ui_book_button2_off;
    std::shared_ptr<GraphicsImage> ui_book_button2_on;
    std::shared_ptr<GraphicsImage> ui_book_button1_off;
    std::shared_ptr<GraphicsImage> ui_book_button1_on;

    std::shared_ptr<GraphicsImage> ui_book_map_frame;
    std::shared_ptr<GraphicsImage> ui_book_quest_div_bar;

    static constexpr int BOOK_BUTTON_PRESSED_FRAMES = 10; // How long a clicked book button stays drawn pressed.

    int _bookButtonClicked = 0; // Frames left to draw the pressed button, counts down from BOOK_BUTTON_PRESSED_FRAMES.
    BookButtonAction _bookButtonAction = BOOK_ZOOM_IN;

 private:
    /**
     * @offset 0x411AAA
     */
    void initializeFonts();

    std::shared_ptr<GraphicsImage> _mm6Book;
    std::shared_ptr<GraphicsImage> _mm6ExitTab;
};


class GUIWindow_BooksButtonOverlay : public GUIWindow {
 public:
    GUIWindow_BooksButtonOverlay(Pointi position, Sizei dimensions, GUIButton *button, std::string_view hint = {});

    virtual void Update() override;

 private:
    GUIButton *_button = nullptr;
};
