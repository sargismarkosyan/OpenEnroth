#include "GUI/UI/UIMainMenu.h"

#include <algorithm>
#include <memory>
#include <string>
#include <utility>

#include "Engine/EngineGlobals.h"
#include "Engine/Localization.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Image.h"
#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/Resources/ResourceManager.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIFont.h"
#include "GUI/GUIMessageQueue.h"

#include "Io/Mouse.h"

#include "Library/Platform/Application/PlatformApplication.h"

namespace {

constexpr Pointi mm6ButtonPos(int index) {
    constexpr int kMm6ButtonY[4] = {9, 71, 133, 195};
    return {482, kMm6ButtonY[index]};
}

constexpr Pointi mm7ButtonPos(int index) {
    constexpr int kMm7ButtonY[4] = {172, 227, 282, 337};
    return {495, kMm7ButtonY[index]};
}

constexpr Sizei kMm6ButtonSize = {135, 45};

std::string mm6HoverPicture(int index) {
    int step = platform->tickCount() / 50 % 12; // The buttons glow up and down again.
    return fmt::format("start{:02}{}", std::min(step, 12 - step), static_cast<char>('a' + index));
}

} // namespace

GUIWindow_MainMenu::GUIWindow_MainMenu() :
    GUIWindow(WINDOW_MAIN_MENU, {0, 0}, render->GetRenderDimensions()) {
    main_menu_background = assets->getIcon("title.pcx");

    bool isMm6 = engine->resources()->isMm6();
    ui_mainmenu_new = assets->getIcon(isMm6 ? "mmnew1" : "title_new");
    ui_mainmenu_load = assets->getIcon(isMm6 ? "mmloa1" : "title_load");
    ui_mainmenu_credits = assets->getIcon(isMm6 ? "mmcre1" : "title_cred");
    ui_mainmenu_exit = assets->getIcon(isMm6 ? "mmesc1" : "title_exit");

    auto btnPos = [isMm6](int i) { return isMm6 ? mm6ButtonPos(i) : mm7ButtonPos(i); };
    auto btnSize = [isMm6](const std::shared_ptr<GraphicsImage> &img) {
        if (isMm6 && (!img || img->width() <= 1 || img->height() <= 1))
            return kMm6ButtonSize;
        return img->size();
    };

    pBtnNew = CreateButton("MainMenu_NewGame", btnPos(0), btnSize(ui_mainmenu_new), BUTTON_TYPE_NORMAL, 0,
                           UIMSG_MainMenu_ShowPartyCreationWnd, 0, INPUT_ACTION_NEW_GAME, "", {ui_mainmenu_new});
    pBtnLoad = CreateButton("MainMenu_LoadGame", btnPos(1), btnSize(ui_mainmenu_load), BUTTON_TYPE_NORMAL, 0,
                            UIMSG_MainMenu_ShowLoadWindow, 1, INPUT_ACTION_LOAD_GAME, "", {ui_mainmenu_load});
    pBtnCredits = CreateButton("MainMenu_Credits", btnPos(2), btnSize(ui_mainmenu_credits), BUTTON_TYPE_NORMAL, 0,
                               UIMSG_ShowCredits, 2, INPUT_ACTION_SHOW_CREDITS, "", {ui_mainmenu_credits});
    pBtnExit = CreateButton("MainMenu_ExitGame", btnPos(3), btnSize(ui_mainmenu_exit), BUTTON_TYPE_NORMAL, 0,
                            UIMSG_ExitToWindows, 3, INPUT_ACTION_EXIT_GAME, "", {ui_mainmenu_exit});
}

GUIWindow_MainMenu::~GUIWindow_MainMenu() {
    assets->evict(std::move(main_menu_background));
}

void GUIWindow_MainMenu::Update() {
    render->DrawQuad2D(main_menu_background, {0, 0});

    Pointi pt = mouse->position();
    bool isMm6 = engine->resources()->isMm6();

    for (GUIButton *pButton : vButtons) {
        if (pButton->Contains(pt.x, pt.y)) {
            int idx = pButton->msg_param;
            std::shared_ptr<GraphicsImage> pTexture;
            switch (idx) { // backlight for buttons
                case 0:
                    pTexture = ui_mainmenu_new;
                    break;
                case 1:
                    pTexture = ui_mainmenu_load;
                    break;
                case 2:
                    pTexture = ui_mainmenu_credits;
                    break;
                case 3:
                    pTexture = ui_mainmenu_exit;
                    break;
            }
            if (isMm6)
                pTexture = assets->getIcon(mm6HoverPicture(idx));
            if (pTexture && pTexture->width() > 1 && pTexture->height() > 1)
                render->DrawQuad2D(pTexture, isMm6 ? mm6ButtonPos(idx) : mm7ButtonPos(idx));
        }
    }
}

void GUIWindow_MainMenu::processMessage(UIMessageType message) {
    bool isMm6 = engine->resources()->isMm6();
    auto btnPos = [isMm6](int i) { return isMm6 ? mm6ButtonPos(i) : mm7ButtonPos(i); };

    // Play the sound and change visual connected to the related button
    switch (message) {
    case UIMSG_MainMenu_ShowPartyCreationWnd:
        new OnButtonClick(btnPos(0), {0, 0}, pBtnNew);
        break;
    case UIMSG_MainMenu_ShowLoadWindow:
        new OnButtonClick(btnPos(1), {0, 0}, pBtnLoad);
        break;
    case UIMSG_ShowCredits:
        new OnButtonClick(btnPos(2), {0, 0}, pBtnCredits);
        break;
    case UIMSG_ExitToWindows:
        new OnButtonClick(btnPos(3), {0, 0}, pBtnExit);
        break;
    default:
        break;
    }
}
