#include <algorithm>
#include <string>
#include <memory>
#include <utility>

#include "GameOver.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/AssetsManager.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Localization.h"
#include "Engine/Party.h"
#include "Engine/mm7_data.h"

#include "GUI/GUIFont.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIHouses.h"

#include "Media/Audio/AudioPlayer.h"

#include "Core/Time/Time.h"

#include "Library/Image/Pcx.h"

#include "Utility/String/Transformations.h"


//----- (004BF91E) --------------------------------------------------------
void GameOver_Setup() {
    engineFlags &= ~ENGINE_ESCAPE_ENABLED;
    GameOverNoSound = true;
    pAudioPlayer->stopSounds();

    // break out of house and dialogue
    window_SpeakInHouse = nullptr;
    pDialogueWindow = nullptr;
}

std::unique_ptr<GraphicsImage> CreateWinnerCertificate(bool isWon) {
    bool isMm6 = engine->resources()->isMm6();
    render->Present();
    render->BeginScene2D();
    std::shared_ptr<GraphicsImage> background = assets->getIcon(isWon ? "winbg.pcx" : "losebg.pcx");
    render->DrawQuad2D(background, {0, 0});

    std::unique_ptr<GUIWindow> tempwindow_SpeakInHouse = std::make_unique<GUIWindow>(WINDOW_WINNER_CERTIFICATE, Pointi{ 0, 0 }, render->GetRenderDimensions());
    Recti frameRect(75, 60, isMm6 ? 495 : 469, 338);
    std::unique_ptr<GUIFont> pFont = GUIFont::LoadFont("endgame.fnt");

    std::string pInString;
    if (isMm6) {
        std::string text = replaceAll(engine->resources()->eventsText(isWon ? "win.str" : "lose.str").str(), '\0', '\n');
        pInString = trim(text);
    } else if (pParty->isPartyGood()) {
        pInString = localization->str(LSTR_GOOD_ENDING);
    } else if (pParty->isPartyEvil()) {
        pInString = localization->str(LSTR_EVIL_ENDING);
    } else {
        assert(false);
    }

    Duration play_time = pParty->GetPlayingTime() - gameStartingTime;

    int totalDays = play_time.days();
    if (!totalDays) totalDays = 1;

    LongCivilDuration duration = play_time.toLongCivilDuration();
    int years = duration.years;
    int months = duration.months;
    int days = duration.days;

    GUIWindow::DrawTitleText(
        pFont.get(), 1, 0x23, colorTable.Black, localization->str(LSTR_CONGRATULATIONS), 3, frameRect
    );
    if (isWon) {
        uint64_t v23 = 0ull;
        int v20 = 0;
        for (int i = 0; i < 4; i++) {
            GUIWindow::DrawTitleText(
                pFont.get(), 1,
                i * (pFont->GetHeight() - 2) + pFont->GetHeight() + 46,
                colorTable.Black,
                localization->format(
                    LSTR_S_THE_LEVEL_U_S,
                    pParty->pCharacters[i].name,
                    pParty->pCharacters[i].GetBaseLevel(),
                    localization->className(pParty->pCharacters[i].classType)),
                3, frameRect);
            v23 += pParty->pCharacters[i].experience;
        }
        v23 = (int64_t)v23 / totalDays;
        std::string v6 = pFont->WrapText(pInString, frameRect.w, 12);
        int textY = 5 * (pFont->GetHeight() + 11);
        int textEndY = textY + pFont->CalcTextHeight(v6, frameRect.w, 0) + pFont->GetHeight() / 2;
        GUIWindow::DrawTitleText(pFont.get(), 1, textY, colorTable.Black, v6, 0, frameRect);

        std::string v7 = localization->str(LSTR_DAY_CAPITALIZED);
        if (days != 1) v7 = localization->str(LSTR_DAYS);

        std::string v8 = localization->str(LSTR_MONTH);
        if (months != 1) v8 = localization->str(LSTR_MONTHS);

        std::string v9 = localization->str(LSTR_YEAR);
        if (years != 1) v9 = localization->str(LSTR_YEARS);

        GUIWindow::DrawTitleText(
            pFont.get(), 1, std::max(frameRect.h - 2 * pFont->GetHeight() - 5, textEndY), colorTable.Black,
            fmt::format("{} {} {}, {} {}, {} {} ", localization->str(LSTR_TOTAL_TIME), years, v9, months, v8, days, v7), 3, frameRect);

        GUIWindow::DrawTitleText(pFont.get(), 1, frameRect.h, colorTable.Black,
            localization->format(LSTR_YOUR_SCORE_LU, v23), 3, frameRect);
    } else {
        GUIWindow::DrawTitleText(pFont.get(), 1, 110, colorTable.Black, pFont->WrapText(pInString, frameRect.w, 12), 0, frameRect);
    }
    engineFlags |= ENGINE_ESCAPE_ENABLED;

    // flush draw buffer so cert is drawn
    render->DrawTwodVerts();
    render->EndLines2D();
    render->EndTextNew();

    RgbaImage pixels = render->MakeFullScreenshot();
    ufs->write(isMm6 ? "MM6_Win.Pcx" : "MM7_Win.Pcx", pcx::encode(pixels));
    std::unique_ptr<GraphicsImage> result = GraphicsImage::Create(std::move(pixels));

    assets->evict(std::move(background));

    return result;
}
