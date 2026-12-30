#include "GUI/GUIProgressBar.h"

#include <algorithm>
#include <utility>

#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/Party.h"

#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Tables/IconFrameTable.h"
#include "Engine/Random/Random.h"

#include "GUI/GUIWindow.h"

#include "Media/MediaPlayer.h"

#include "Utility/IndexedArray.h"

static constexpr IndexedArray<const char *, PartyAlignment_Good, PartyAlignment_Evil> ProgressBarResourceByAlignment = {
    {PartyAlignment_Good, "bardata-b"},
    {PartyAlignment_Neutral, "bardata"},
    {PartyAlignment_Evil, "bardata-c"}
};

GUIProgressBar *pGameLoadingUI_ProgressBar = new GUIProgressBar();

bool GUIProgressBar::Initialize(Type type) {
    if (loading_bg)
        return false;

    Release();

    if (type == TYPE_None)
        return true;
    assert(type == TYPE_Box || type == TYPE_Fullscreen);
    uType = type;

    turnHourIconId = pIconsFrameTable->animationId("turnhour");

    if (uType == TYPE_Fullscreen && engine->resources()->isMm6()) {
        loading_bg = assets->getIcon("loading.pcx");
        _mm6Pictures = {assets->getIcon("womover.pcx"), assets->getIcon("womover2.pcx"), assets->getIcon("demover.pcx"),
                        assets->getIcon("demover2.pcx"), assets->getIcon("fireball")};
    } else if (uType == TYPE_Fullscreen) {
        loading_bg = assets->getIcon(fmt::format("loading{}.pcx", vrng->random(5) + 1));

        uProgressCurrent = 0;
        uX = 122;
        uY = 151;
        uWidth = 449;
        uHeight = 56;
        uProgressMax = 8;

        progressbar_loading = assets->getIcon("loadprog");
        Draw();
        return true;
    } else {
        progressbar_dungeon = assets->getIcon(ProgressBarResourceByAlignment[pParty->alignment]);
    }

    uProgressCurrent = 0;
    uProgressMax = 8;
    Draw();
    return true;
}

void GUIProgressBar::Reset(int maxProgress) {
    uProgressCurrent = 0;
    uProgressMax = maxProgress;
}

void GUIProgressBar::Progress() {
    uProgressCurrent = std::min(uProgressCurrent + 1, uProgressMax);
    Draw();
}

void GUIProgressBar::Release() {
    assets->evict(std::move(loading_bg));

    if (uType != TYPE_None) // Initialize() ends up here too, with a screen that was just kept.
        _mm6Screen = nullptr;
    uType = TYPE_None;
}

void GUIProgressBar::keepScreenMm6() {
    if (_mm6Screen)
        return;

    pMediaPlayer->HouseMovieLoop();
    engine->drawWorld();
    render->BeginScene2D();
    GUI_UpdateWindows();
    render->flushAndScale();
    _mm6Screen = GraphicsImage::Create(render->MakeFullScreenshot());
}

void GUIProgressBar::drawMm6() {
    render->DrawQuad2D(loading_bg, {0, 0});
    if (uProgressCurrent <= 1)
        render->DrawQuad2D(_mm6Pictures[uProgressCurrent], {122, 151});

    int stepsLeft = uProgressMax - uProgressCurrent;
    if (stepsLeft <= 1) {
        render->DrawQuad2D(_mm6Pictures[3 - stepsLeft], {449, 56});
    } else if (uProgressCurrent > 1) {
        float flown = (uProgressCurrent - 1.0f) / (uProgressMax - 3);
        int distance = 303 - 2 * _mm6Pictures[4]->width();
        render->DrawQuad2D(_mm6Pictures[4], {static_cast<int>(205 + flown * distance), static_cast<int>(173 + flown * 10)});
    }
}

void GUIProgressBar::Draw() {
    // render->BeginScene3D();
    render->BeginScene2D();

    if (uType != TYPE_Fullscreen) {
        if (!engine->resources()->isMm6()) {
            engine->DrawGUI();
            GUI_UpdateWindows();
            pParty->updateCharactersAndHirelingsEmotions();
        }

        if (_mm6Screen)
            render->DrawImage(_mm6Screen, Recti({0, 0}, render->GetRenderDimensions()));
        render->DrawQuad2D(progressbar_dungeon, {80, 122});
        if (engine->resources()->isMm6()) {
            drawSprite2D(pSpriteFrameTable->FastFindSprite("newglas1"), 16_ticks * uProgressCurrent, {138, 190});
        } else {
            render->DrawQuad2D(pIconsFrameTable->animationFrame(turnHourIconId, 0_ticks), {100, 146});
        }
        render->FillRect(Recti(174, 164, floorf((double)(113 * uProgressCurrent) / (double)uProgressMax + 0.5f), 16), colorTable.Red);
    } else if (engine->resources()->isMm6()) {
        if (loading_bg)
            drawMm6();
    } else {
        if (loading_bg)
            render->DrawQuad2D(loading_bg, {0, 0});
        render->SetUIClipRect(Recti(172, 459, (double)(300 * uProgressCurrent) / (double)uProgressMax, 12));
        render->DrawQuad2D(progressbar_loading, {172, 459});
        render->ResetUIClipRect();
    }

    render->Present();
}

bool GUIProgressBar::IsActive() {
    return uType != TYPE_None;
}
