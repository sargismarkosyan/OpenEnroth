#pragma once

#include <string>
#include <utility>

#include "Engine/Localization.h"

#include "Library/Color/Color.h"

class GUIFont;

class StatusBar {
 public:
    static const int EVENT_DURATION = 2000; // 2s
    static const int EVENT_DURATION_SHORT = 500; // 0.5s
    static const int STATUS_BAR_TEXT_WIDTH = 450;

    const std::string &get();

    /**
     * @param str                       Text to show in the status bar.
     * @return                          Font to draw the text with. MM6 has narrower ones for long texts.
     */
    static GUIFont *font(std::string_view str);

    void draw();
    void drawForced(std::string_view str, Color color);
    void update();
    void clearAll();

    void setPermanent(std::string_view str);
    void clearPermanent();

    void setEvent(std::string_view str);
    void setEventShort(std::string_view str);
    void clearEvent();

    template<class... Args> void setPermanent(LstrId locId, Args &&... args) {
        setPermanent(localization->format(locId, std::forward<Args>(args)...));
    }

    template<class... Args> void setEvent(LstrId locId, Args &&... args) {
        setEvent(localization->format(locId, std::forward<Args>(args)...));
    }

    template<class... Args> void setEventShort(LstrId locId, Args &&... args) {
        setEventShort(localization->format(locId, std::forward<Args>(args)...));
    }

    // TODO(captainurist): this only shows in some cases. Clicking the sky, terrain, a far away face or a building wall
    // is silent, and so is Space with nothing in reach. Make it consistent.
    void nothingHere();

 private:
    std::string _statusString = "";
    std::string _eventStatusString = "";
    int _eventStatusExpireTime = 0;
};
