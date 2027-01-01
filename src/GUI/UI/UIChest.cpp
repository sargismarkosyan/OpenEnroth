#include "UIChest.h"

#include <memory>

#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Localization.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Timer.h"
#include "Engine/Party.h"
#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Tables/ChestTable.h"

#include "GUI/GUIButton.h"
#include "GUI/UI/ItemGrid.h"
#include "GUI/Widgets/PaperdollWidget.h"

#include "Io/Mouse.h"

GUIWindow_Chest::GUIWindow_Chest(int chestId) : GUIWindow(WINDOW_CHEST, {0, 0}, render->GetRenderDimensions()), _chestId(chestId) {
    CreateCharacterButtons();

    bool isMm6 = engine->resources()->isMm6();
    pBtn_ExitCancel = CreateButton(isMm6 ? Pointi(392, 318) : Pointi(471, 445), isMm6 ? Sizei(75, 33) : Sizei(169, 35), BUTTON_TYPE_NORMAL, 0, UIMSG_Escape, 0, INPUT_ACTION_INVALID,
                                   localization->str(LSTR_EXIT_DIALOGUE), {ui_exit_cancel_button_background});
    CreateButton({7, 8}, {460, 343}, BUTTON_TYPE_NORMAL, 0, UIMSG_CHEST_ClickItem, 0);
    if (isMm6 && engine->config->settings.PaperDollInChests.value()) {
        bRingsShownInCharScreen = 0;
        CharacterUI_LoadPaperdollTextures();
        CreateButton({476, 0}, {164, 345}, BUTTON_TYPE_NORMAL, 0, UIMSG_ClickPaperdoll, 0);
    }
    current_screen_type = SCREEN_CHEST;
    gameTimer->setPaused(true);
}

bool isPaperDollShownAtChest() {
    if (!engine->resources()->isMm6() || !pParty->hasActiveCharacter())
        return false;

    int setting = engine->config->settings.PaperDollInChests.value();
    return (current_screen_type == SCREEN_CHEST_INVENTORY && setting >= 1) || (current_screen_type == SCREEN_CHEST && setting == 2);
}

void clickPaperDollAtChest() {
    Recti ringsButton = bRingsShownInCharScreen ? Recti(558, 300, 64, 32) : Recti(600, 300, 30, 30); // Hand or magnifier.
    if (ringsButton.contains(mouse->position())) {
        bRingsShownInCharScreen = !bRingsShownInCharScreen;
    } else {
        OnPaperdollLeftClick();
    }
}

void GUIWindow_Chest::Update() {
    if (current_screen_type == SCREEN_CHEST_INVENTORY && pParty->hasActiveCharacter()) {
        draw_leather();
        CharacterUI_InventoryTab_Draw(&pParty->activeCharacter(), true);
        render->DrawQuad2D(ui_exit_cancel_button_background, pBtn_ExitCancel->rect.topLeft());
    } else if (current_screen_type == SCREEN_CHEST) {
        int uChestID = _chestId;
        int chestDescId = vChests[uChestID].chestTypeId;
        int chest_offs_x = chestTable[chestDescId].inventoryTopLeft.x;
        int chest_offs_y = chestTable[chestDescId].inventoryTopLeft.y;
        int chestWidthCells = chestTable[chestDescId].size.w;
        int chestHeghtCells = chestTable[chestDescId].size.h;

        std::shared_ptr<GraphicsImage> chest_background = assets->getIcon(chestTable[chestDescId].textureName);
        render->DrawQuad2D(chest_background, {8, 8});

        render->SetUIClipRect({ chest_offs_x, chest_offs_y, 32 * chestWidthCells, 32 * chestHeghtCells });
        if (!engine->resources()->isMm6()) // The item won't go where the mouse is.
            CharacterUI_DrawPickedItemUnderlay({ chest_offs_x, chest_offs_y });
        render->ResetUIClipRect();

        for (InventoryEntry entry : vChests[uChestID].inventory.entries()) {
            if (entry.zone() != INVENTORY_ZONE_GRID)
                continue;

            std::shared_ptr<GraphicsImage> item_texture = assets->getIcon(entry->GetIconName());
            int X_offset = itemOffset(item_texture->width());
            int Y_offset = itemOffset(item_texture->height());
            int itemPixelPosX = chest_offs_x + 32 * entry.geometry().x + X_offset;
            int itemPixelPosY = chest_offs_y + 32 * entry.geometry().y + Y_offset;

            assert(0 < itemPixelPosX && itemPixelPosX < 640);
            assert(0 < itemPixelPosY && itemPixelPosY < 480);
            render->DrawQuad2D(item_texture, {itemPixelPosX, itemPixelPosY});
        }

        render->DrawQuad2D(ui_exit_cancel_button_background, pBtn_ExitCancel->rect.topLeft());
    }

    if (isPaperDollShownAtChest())
        CharacterUI_DrawPaperdoll(&pParty->activeCharacter());
}
