#include "UIStatusBar.h"

#include <string>

#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Localization.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/mm7_data.h"

#include "Engine/Graphics/Renderer/Renderer.h"

#include "GUI/GUIFont.h"

#include "GUI/UI/UIGame.h"

const std::string &StatusBar::get() {
    if (_eventStatusExpireTime) {
        return _eventStatusString;
    } else {
        return _statusString;
    }
}

GUIFont *StatusBar::font(std::string_view str) {
    if (!engine->resources()->isMm6() || assets->pFontLucida->GetLineWidth(str) <= STATUS_BAR_TEXT_WIDTH)
        return assets->pFontLucida.get();

    if (!assets->pFontBookLloyds)
        assets->pFontBookLloyds = GUIFont::LoadFont("spell.fnt");
    if (assets->pFontBookLloyds->GetLineWidth(str) <= STATUS_BAR_TEXT_WIDTH)
        return assets->pFontBookLloyds.get();

    if (!assets->pFontHint)
        assets->pFontHint = GUIFont::LoadFont("spell.fnt", -1);
    return assets->pFontHint.get();
}

void StatusBar::draw() {
    render->DrawQuad2D(game_ui_statusbar, {0, 352});

    const std::string &status = get();
    int textY = engine->resources()->isMm6() ? 355 : 357;
    GUIFont *textFont = font(status);
    if (status.length() > 0)
        GUIWindow::DrawText(textFont, { textFont->AlignText_Center(STATUS_BAR_TEXT_WIDTH, status) + 11, textY}, uGameUIFontMain, status, pPrimaryWindow->frameRect, 0, uGameUIFontShadow);
}

void StatusBar::drawForced(std::string_view str, Color color) {
    render->DrawQuad2D(game_ui_statusbar, {0, 352});
    int textY = engine->resources()->isMm6() ? 355 : 357;
    GUIFont *textFont = font(str);
    GUIWindow::DrawText(textFont, { textFont->AlignText_Center(STATUS_BAR_TEXT_WIDTH, str) + 11, textY}, color, str, pPrimaryWindow->frameRect);
}

void StatusBar::update() {
    // Was also checking that event timer is not stopped
    if (_eventStatusExpireTime && platform->tickCount() >= _eventStatusExpireTime)
        _eventStatusExpireTime = 0;
}

void StatusBar::setPermanent(std::string_view str) {
    if (str.length() > 0 && _eventStatusExpireTime == 0)
        _statusString = str;
}

void StatusBar::clearPermanent() {
    _statusString.clear();
}

void StatusBar::clearAll() {
    _statusString.clear();
    clearEvent();
}

void StatusBar::setEvent(std::string_view str) {
    _eventStatusString = str;
    _eventStatusExpireTime = platform->tickCount() + EVENT_DURATION;
}

void StatusBar::setEventShort(std::string_view str) {
    _eventStatusString = str;
    _eventStatusExpireTime = platform->tickCount() + EVENT_DURATION_SHORT;
}

void StatusBar::clearEvent() {
    _eventStatusExpireTime = 0;
}

void StatusBar::nothingHere() {
    if (_eventStatusExpireTime == 0)
        setEvent(LSTR_NOTHING_HERE);
}
