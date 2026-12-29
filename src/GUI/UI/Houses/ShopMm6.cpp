#include "ShopMm6.h"

#include <algorithm>
#include <array>
#include <string>
#include <vector>

#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Localization.h"
#include "Engine/Party.h"
#include "Engine/Random/Random.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MerchantTable.h"

#include "GUI/GUIFont.h"
#include "GUI/UI/UIStatusBar.h"

#include "Io/Mouse.h"

#include "Media/Audio/AudioPlayer.h"

struct Mm6ShopStock {
    ItemTreasureLevel level;
    std::array<RandomItemType, 4> kinds; // One of these is picked for every item.
};

static constexpr int FIRST_WEAPON_SHOP = 1;
static constexpr std::array<std::array<Mm6ShopStock, 2>, 14> weaponShopStock = {{ // By house and isSpecial, MM6.exe 0x4C43DC and 0x4C45F8.
    {{{ITEM_TREASURE_LEVEL_1, {RANDOM_ITEM_WEAPON, RANDOM_ITEM_WEAPON, RANDOM_ITEM_WEAPON, RANDOM_ITEM_WEAPON}},
      {ITEM_TREASURE_LEVEL_2, {RANDOM_ITEM_DAGGER, RANDOM_ITEM_DAGGER, RANDOM_ITEM_DAGGER, RANDOM_ITEM_DAGGER}}}},
    {{{ITEM_TREASURE_LEVEL_2, {RANDOM_ITEM_WEAPON, RANDOM_ITEM_WEAPON, RANDOM_ITEM_WEAPON, RANDOM_ITEM_WEAPON}},
      {ITEM_TREASURE_LEVEL_2, {RANDOM_ITEM_MACE, RANDOM_ITEM_MACE, RANDOM_ITEM_MACE, RANDOM_ITEM_MACE}}}},
    {{{ITEM_TREASURE_LEVEL_1, {RANDOM_ITEM_SWORD, RANDOM_ITEM_SWORD, RANDOM_ITEM_DAGGER, RANDOM_ITEM_DAGGER}},
      {ITEM_TREASURE_LEVEL_2, {RANDOM_ITEM_SWORD, RANDOM_ITEM_SWORD, RANDOM_ITEM_DAGGER, RANDOM_ITEM_DAGGER}}}},
    {{{ITEM_TREASURE_LEVEL_1, {RANDOM_ITEM_BOW, RANDOM_ITEM_BOW, RANDOM_ITEM_BOW, RANDOM_ITEM_BOW}},
      {ITEM_TREASURE_LEVEL_2, {RANDOM_ITEM_BOW, RANDOM_ITEM_BOW, RANDOM_ITEM_BOW, RANDOM_ITEM_BOW}}}},
    {{{ITEM_TREASURE_LEVEL_1, {RANDOM_ITEM_STAFF, RANDOM_ITEM_SPEAR, RANDOM_ITEM_SPEAR, RANDOM_ITEM_SPEAR}},
      {ITEM_TREASURE_LEVEL_2, {RANDOM_ITEM_STAFF, RANDOM_ITEM_SPEAR, RANDOM_ITEM_SPEAR, RANDOM_ITEM_SPEAR}}}},
    {{{ITEM_TREASURE_LEVEL_1, {RANDOM_ITEM_MACE, RANDOM_ITEM_AXE, RANDOM_ITEM_MACE, RANDOM_ITEM_CLUB}},
      {ITEM_TREASURE_LEVEL_2, {RANDOM_ITEM_MACE, RANDOM_ITEM_AXE, RANDOM_ITEM_MACE, RANDOM_ITEM_CLUB}}}},
    {{{ITEM_TREASURE_LEVEL_2, {RANDOM_ITEM_SWORD, RANDOM_ITEM_SWORD, RANDOM_ITEM_DAGGER, RANDOM_ITEM_DAGGER}},
      {ITEM_TREASURE_LEVEL_3, {RANDOM_ITEM_SWORD, RANDOM_ITEM_SWORD, RANDOM_ITEM_DAGGER, RANDOM_ITEM_DAGGER}}}},
    {{{ITEM_TREASURE_LEVEL_2, {RANDOM_ITEM_BOW, RANDOM_ITEM_BOW, RANDOM_ITEM_BOW, RANDOM_ITEM_BOW}},
      {ITEM_TREASURE_LEVEL_3, {RANDOM_ITEM_BOW, RANDOM_ITEM_BOW, RANDOM_ITEM_BOW, RANDOM_ITEM_BOW}}}},
    {{{ITEM_TREASURE_LEVEL_2, {RANDOM_ITEM_STAFF, RANDOM_ITEM_SPEAR, RANDOM_ITEM_SPEAR, RANDOM_ITEM_SPEAR}},
      {ITEM_TREASURE_LEVEL_3, {RANDOM_ITEM_STAFF, RANDOM_ITEM_SPEAR, RANDOM_ITEM_SPEAR, RANDOM_ITEM_SPEAR}}}},
    {{{ITEM_TREASURE_LEVEL_2, {RANDOM_ITEM_MACE, RANDOM_ITEM_AXE, RANDOM_ITEM_MACE, RANDOM_ITEM_CLUB}},
      {ITEM_TREASURE_LEVEL_3, {RANDOM_ITEM_MACE, RANDOM_ITEM_AXE, RANDOM_ITEM_MACE, RANDOM_ITEM_CLUB}}}},
    {{{ITEM_TREASURE_LEVEL_2, {RANDOM_ITEM_SWORD, RANDOM_ITEM_SWORD, RANDOM_ITEM_DAGGER, RANDOM_ITEM_DAGGER}},
      {ITEM_TREASURE_LEVEL_4, {RANDOM_ITEM_SWORD, RANDOM_ITEM_SWORD, RANDOM_ITEM_DAGGER, RANDOM_ITEM_DAGGER}}}},
    {{{ITEM_TREASURE_LEVEL_2, {RANDOM_ITEM_BOW, RANDOM_ITEM_BOW, RANDOM_ITEM_BOW, RANDOM_ITEM_BOW}},
      {ITEM_TREASURE_LEVEL_4, {RANDOM_ITEM_BOW, RANDOM_ITEM_BOW, RANDOM_ITEM_BOW, RANDOM_ITEM_BOW}}}},
    {{{ITEM_TREASURE_LEVEL_2, {RANDOM_ITEM_STAFF, RANDOM_ITEM_SPEAR, RANDOM_ITEM_SPEAR, RANDOM_ITEM_SPEAR}},
      {ITEM_TREASURE_LEVEL_4, {RANDOM_ITEM_STAFF, RANDOM_ITEM_SPEAR, RANDOM_ITEM_SPEAR, RANDOM_ITEM_SPEAR}}}},
    {{{ITEM_TREASURE_LEVEL_2, {RANDOM_ITEM_MACE, RANDOM_ITEM_AXE, RANDOM_ITEM_MACE, RANDOM_ITEM_CLUB}},
      {ITEM_TREASURE_LEVEL_4, {RANDOM_ITEM_MACE, RANDOM_ITEM_AXE, RANDOM_ITEM_MACE, RANDOM_ITEM_CLUB}}}}
}};

static constexpr int FIRST_ARMOR_SHOP = 15;
static constexpr std::array<RandomItemType, 4> armorShopTopRow = {RANDOM_ITEM_HELMET, RANDOM_ITEM_HELMET, RANDOM_ITEM_GAUNTLETS, RANDOM_ITEM_GAUNTLETS};
static constexpr std::array<std::array<Mm6ShopStock, 2>, 14> armorShopStock = {{ // Bottom row, by house and isSpecial, MM6.exe 0x4C4472 and 0x4C468E.
    {{{ITEM_TREASURE_LEVEL_1, {RANDOM_ITEM_LEATHER_ARMOR, RANDOM_ITEM_LEATHER_ARMOR, RANDOM_ITEM_CHAIN_ARMOR, RANDOM_ITEM_SHIELD}},
      {ITEM_TREASURE_LEVEL_2, {RANDOM_ITEM_LEATHER_ARMOR, RANDOM_ITEM_LEATHER_ARMOR, RANDOM_ITEM_LEATHER_ARMOR, RANDOM_ITEM_SHIELD}}}},
    {{{ITEM_TREASURE_LEVEL_2, {RANDOM_ITEM_LEATHER_ARMOR, RANDOM_ITEM_LEATHER_ARMOR, RANDOM_ITEM_CHAIN_ARMOR, RANDOM_ITEM_SHIELD}},
      {ITEM_TREASURE_LEVEL_3, {RANDOM_ITEM_LEATHER_ARMOR, RANDOM_ITEM_LEATHER_ARMOR, RANDOM_ITEM_CHAIN_ARMOR, RANDOM_ITEM_SHIELD}}}},
    {{{ITEM_TREASURE_LEVEL_2, {RANDOM_ITEM_LEATHER_ARMOR, RANDOM_ITEM_LEATHER_ARMOR, RANDOM_ITEM_CHAIN_ARMOR, RANDOM_ITEM_SHIELD}},
      {ITEM_TREASURE_LEVEL_3, {RANDOM_ITEM_LEATHER_ARMOR, RANDOM_ITEM_LEATHER_ARMOR, RANDOM_ITEM_LEATHER_ARMOR, RANDOM_ITEM_LEATHER_ARMOR}}}},
    {{{ITEM_TREASURE_LEVEL_2, {RANDOM_ITEM_LEATHER_ARMOR, RANDOM_ITEM_LEATHER_ARMOR, RANDOM_ITEM_CHAIN_ARMOR, RANDOM_ITEM_SHIELD}},
      {ITEM_TREASURE_LEVEL_3, {RANDOM_ITEM_CHAIN_ARMOR, RANDOM_ITEM_CHAIN_ARMOR, RANDOM_ITEM_CHAIN_ARMOR, RANDOM_ITEM_CHAIN_ARMOR}}}},
    {{{ITEM_TREASURE_LEVEL_2, {RANDOM_ITEM_LEATHER_ARMOR, RANDOM_ITEM_LEATHER_ARMOR, RANDOM_ITEM_CHAIN_ARMOR, RANDOM_ITEM_SHIELD}},
      {ITEM_TREASURE_LEVEL_3, {RANDOM_ITEM_SHIELD, RANDOM_ITEM_SHIELD, RANDOM_ITEM_SHIELD, RANDOM_ITEM_SHIELD}}}},
    {{{ITEM_TREASURE_LEVEL_2, {RANDOM_ITEM_LEATHER_ARMOR, RANDOM_ITEM_LEATHER_ARMOR, RANDOM_ITEM_CHAIN_ARMOR, RANDOM_ITEM_SHIELD}},
      {ITEM_TREASURE_LEVEL_3, {RANDOM_ITEM_PLATE_ARMOR, RANDOM_ITEM_PLATE_ARMOR, RANDOM_ITEM_PLATE_ARMOR, RANDOM_ITEM_PLATE_ARMOR}}}},
    {{{ITEM_TREASURE_LEVEL_3, {RANDOM_ITEM_PLATE_ARMOR, RANDOM_ITEM_LEATHER_ARMOR, RANDOM_ITEM_CHAIN_ARMOR, RANDOM_ITEM_SHIELD}},
      {ITEM_TREASURE_LEVEL_4, {RANDOM_ITEM_LEATHER_ARMOR, RANDOM_ITEM_LEATHER_ARMOR, RANDOM_ITEM_LEATHER_ARMOR, RANDOM_ITEM_LEATHER_ARMOR}}}},
    {{{ITEM_TREASURE_LEVEL_3, {RANDOM_ITEM_PLATE_ARMOR, RANDOM_ITEM_LEATHER_ARMOR, RANDOM_ITEM_CHAIN_ARMOR, RANDOM_ITEM_SHIELD}},
      {ITEM_TREASURE_LEVEL_4, {RANDOM_ITEM_CHAIN_ARMOR, RANDOM_ITEM_CHAIN_ARMOR, RANDOM_ITEM_CHAIN_ARMOR, RANDOM_ITEM_CHAIN_ARMOR}}}},
    {{{ITEM_TREASURE_LEVEL_3, {RANDOM_ITEM_PLATE_ARMOR, RANDOM_ITEM_LEATHER_ARMOR, RANDOM_ITEM_CHAIN_ARMOR, RANDOM_ITEM_SHIELD}},
      {ITEM_TREASURE_LEVEL_4, {RANDOM_ITEM_SHIELD, RANDOM_ITEM_SHIELD, RANDOM_ITEM_SHIELD, RANDOM_ITEM_SHIELD}}}},
    {{{ITEM_TREASURE_LEVEL_3, {RANDOM_ITEM_PLATE_ARMOR, RANDOM_ITEM_LEATHER_ARMOR, RANDOM_ITEM_CHAIN_ARMOR, RANDOM_ITEM_SHIELD}},
      {ITEM_TREASURE_LEVEL_4, {RANDOM_ITEM_PLATE_ARMOR, RANDOM_ITEM_PLATE_ARMOR, RANDOM_ITEM_PLATE_ARMOR, RANDOM_ITEM_PLATE_ARMOR}}}},
    {{{ITEM_TREASURE_LEVEL_3, {RANDOM_ITEM_PLATE_ARMOR, RANDOM_ITEM_LEATHER_ARMOR, RANDOM_ITEM_CHAIN_ARMOR, RANDOM_ITEM_SHIELD}},
      {ITEM_TREASURE_LEVEL_4, {RANDOM_ITEM_LEATHER_ARMOR, RANDOM_ITEM_LEATHER_ARMOR, RANDOM_ITEM_LEATHER_ARMOR, RANDOM_ITEM_LEATHER_ARMOR}}}},
    {{{ITEM_TREASURE_LEVEL_3, {RANDOM_ITEM_PLATE_ARMOR, RANDOM_ITEM_LEATHER_ARMOR, RANDOM_ITEM_CHAIN_ARMOR, RANDOM_ITEM_SHIELD}},
      {ITEM_TREASURE_LEVEL_4, {RANDOM_ITEM_CHAIN_ARMOR, RANDOM_ITEM_CHAIN_ARMOR, RANDOM_ITEM_CHAIN_ARMOR, RANDOM_ITEM_CHAIN_ARMOR}}}},
    {{{ITEM_TREASURE_LEVEL_3, {RANDOM_ITEM_PLATE_ARMOR, RANDOM_ITEM_LEATHER_ARMOR, RANDOM_ITEM_CHAIN_ARMOR, RANDOM_ITEM_SHIELD}},
      {ITEM_TREASURE_LEVEL_4, {RANDOM_ITEM_SHIELD, RANDOM_ITEM_SHIELD, RANDOM_ITEM_SHIELD, RANDOM_ITEM_SHIELD}}}},
    {{{ITEM_TREASURE_LEVEL_4, {RANDOM_ITEM_PLATE_ARMOR, RANDOM_ITEM_LEATHER_ARMOR, RANDOM_ITEM_CHAIN_ARMOR, RANDOM_ITEM_SHIELD}},
      {ITEM_TREASURE_LEVEL_5, {RANDOM_ITEM_PLATE_ARMOR, RANDOM_ITEM_PLATE_ARMOR, RANDOM_ITEM_PLATE_ARMOR, RANDOM_ITEM_PLATE_ARMOR}}}}
}};

static constexpr int FIRST_MAGIC_SHOP = 29;
static constexpr std::array<std::array<ItemTreasureLevel, 13>, 2> magicShopLevels = {{ // By isSpecial and house, MM6.exe 0x4C4580 and 0x4C479C.
    {{ITEM_TREASURE_LEVEL_1, ITEM_TREASURE_LEVEL_1, ITEM_TREASURE_LEVEL_1, ITEM_TREASURE_LEVEL_1, ITEM_TREASURE_LEVEL_2, ITEM_TREASURE_LEVEL_2,
      ITEM_TREASURE_LEVEL_2, ITEM_TREASURE_LEVEL_3, ITEM_TREASURE_LEVEL_3, ITEM_TREASURE_LEVEL_3, ITEM_TREASURE_LEVEL_4, ITEM_TREASURE_LEVEL_4,
      ITEM_TREASURE_LEVEL_5}},
    {{ITEM_TREASURE_LEVEL_2, ITEM_TREASURE_LEVEL_2, ITEM_TREASURE_LEVEL_2, ITEM_TREASURE_LEVEL_2, ITEM_TREASURE_LEVEL_3, ITEM_TREASURE_LEVEL_3,
      ITEM_TREASURE_LEVEL_3, ITEM_TREASURE_LEVEL_4, ITEM_TREASURE_LEVEL_4, ITEM_TREASURE_LEVEL_4, ITEM_TREASURE_LEVEL_4, ITEM_TREASURE_LEVEL_5,
      ITEM_TREASURE_LEVEL_5}}
}};

static constexpr int FIRST_GENERAL_STORE = 42;
static constexpr std::array<std::array<ItemTreasureLevel, 6>, 2> generalStoreLevels = {{ // By isSpecial and house, MM6.exe 0x4C459C and 0x4C47B8.
    {{ITEM_TREASURE_LEVEL_1, ITEM_TREASURE_LEVEL_2, ITEM_TREASURE_LEVEL_2, ITEM_TREASURE_LEVEL_2, ITEM_TREASURE_LEVEL_3, ITEM_TREASURE_LEVEL_3}},
    {{ITEM_TREASURE_LEVEL_1, ITEM_TREASURE_LEVEL_1, ITEM_TREASURE_LEVEL_1, ITEM_TREASURE_LEVEL_1, ITEM_TREASURE_LEVEL_1, ITEM_TREASURE_LEVEL_1}}
}};
static constexpr std::array<int, 6> generalStoreItems = {0, 163, 163, 162, 161, 160}; // Bottles and herbs, 0 is a cloak or boots.

static constexpr LstrId LSTR_MM6_BUY = static_cast<LstrId>(33);

GUIWindow_Mm6Shop::GUIWindow_Mm6Shop(HouseId houseId) : GUIWindow_Shop(houseId) {
    if (buildingType() == HOUSE_TYPE_GENERAL_STORE)
        _shopBackground = assets->getIcon("genshelf");
}

void GUIWindow_Mm6Shop::houseScreenClick() {
    if (currentDialogue() != DIALOGUE_SHOP_BUY_STANDARD && currentDialogue() != DIALOGUE_SHOP_BUY_SPECIAL) {
        GUIWindow_Shop::houseScreenClick();
    } else if (!checkIfPlayerCanInteract()) {
        pAudioPlayer->playUISound(SOUND_error);
    } else if (Item *item = itemAt(mouse->position())) {
        buyItem(item);
    }
}

std::vector<DialogueId> GUIWindow_Mm6Shop::listDialogueOptions() {
    if (currentDialogue() != DIALOGUE_MAIN)
        return {};
    if (buildingType() == HOUSE_TYPE_GENERAL_STORE)
        return {DIALOGUE_SHOP_BUY_STANDARD, DIALOGUE_SHOP_SELL};
    return {DIALOGUE_SHOP_BUY_STANDARD, DIALOGUE_SHOP_SELL, DIALOGUE_SHOP_IDENTIFY, DIALOGUE_SHOP_REPAIR, DIALOGUE_SHOP_BUY_SPECIAL};
}

void GUIWindow_Mm6Shop::updateDialogueOnEscape() {
    GUIWindow_House::updateDialogueOnEscape();
}

void GUIWindow_Mm6Shop::playHouseGoodbyeSpeech() {
    if (buildingType() != HOUSE_TYPE_MAGIC_SHOP) {
        GUIWindow_Shop::playHouseGoodbyeSpeech();
    } else if (_transactionPerformed) {
        playHouseSound(houseId(), HOUSE_SOUND_ALCHEMY_SHOP_GOODBYE_REGULAR);
    }
}

Item *GUIWindow_Mm6Shop::itemAt(Pointi pos) {
    bool isSpecial = currentDialogue() == DIALOGUE_SHOP_BUY_SPECIAL;
    if (!isSpecial && currentDialogue() != DIALOGUE_SHOP_BUY_STANDARD)
        return nullptr;

    for (int i = itemAmount() - 1; i >= 0; i--)
        if (Item &item = stock(isSpecial)[i]; item.itemId != ITEM_NULL && itemRect(i).contains(pos))
            return &item;
    return nullptr;
}

int GUIWindow_Mm6Shop::itemAmount() const {
    return buildingType() == HOUSE_TYPE_GENERAL_STORE ? 6 : GUIWindow_Shop::itemAmount();
}

void GUIWindow_Mm6Shop::mainDialogue() {
    if (!checkIfPlayerCanInteract())
        return;

    std::vector<std::string> options = {localization->str(LSTR_MM6_BUY), localization->str(LSTR_SELL)};
    if (buildingType() != HOUSE_TYPE_GENERAL_STORE)
        for (LstrId id : {LSTR_IDENTIFY, LSTR_REPAIR, LSTR_SPECIAL})
            options.push_back(localization->str(id));
    drawOptions(options, colorTable.Sunflower);
}

void GUIWindow_Mm6Shop::shopWaresDialogue(bool isSpecial) {
    render->DrawQuad2D(_shopBackground, {8, 8});

    const std::array<Item, 12> &items = stock(isSpecial);
    bool isEmpty = true;
    for (int i = 0; i < itemAmount(); i++) {
        if (items[i].itemId == ITEM_NULL)
            continue;
        isEmpty = false;
        render->DrawQuad2D(shop_ui_items_in_store[i], itemRect(i).topLeft());
    }

    if (!checkIfPlayerCanInteract())
        return;

    engine->_statusBar->drawForced(localization->str(LSTR_SELECT_THE_ITEM_TO_BUY), colorTable.White);

    Recti window = this->frameRect;
    window.x = SIDE_TEXT_BOX_POS_X;
    window.w = SIDE_TEXT_BOX_WIDTH;
    if (isEmpty) {
        DrawShops_next_generation_time_string(pParty->PartyTimes.shopNextRefreshTime[houseId()] - pParty->GetPlayingTime(), window);
    } else if (Item *item = itemAt(mouse->position())) {
        MerchantPhrase phrase = pParty->activeCharacter().SelectPhrasesTransaction(item, buildingType(), houseId(), SHOP_SCREEN_BUY);
        std::string text = BuildDialogueString(pMerchantsBuyPhrases[phrase], pParty->activeCharacterIndex(), houseNpcs[currentHouseNpc].npc, item, houseId(), SHOP_SCREEN_BUY);
        drawMerchantPhrase(text);
    }
}

void GUIWindow_Mm6Shop::generateShopItems(bool isSpecial) {
    int house = std::to_underlying(houseId());
    for (int i = 0; i < itemAmount(); i++) {
        Item &item = stock(isSpecial)[i];
        item.Reset();

        switch (buildingType()) {
        case HOUSE_TYPE_WEAPON_SHOP: {
            const Mm6ShopStock &stock = weaponShopStock[house - FIRST_WEAPON_SHOP][isSpecial];
            pItemTable->generateItem(stock.level, grng->randomSample(stock.kinds), &item);
            break;
        }
        case HOUSE_TYPE_ARMOR_SHOP: {
            const Mm6ShopStock &stock = armorShopStock[house - FIRST_ARMOR_SHOP][isSpecial];
            pItemTable->generateItem(stock.level, grng->randomSample(i < 4 ? armorShopTopRow : stock.kinds), &item);
            break;
        }
        case HOUSE_TYPE_MAGIC_SHOP:
            pItemTable->generateItem(magicShopLevels[isSpecial][house - FIRST_MAGIC_SHOP], RANDOM_ITEM_MICS, &item);
            break;
        default:
            if (int id = grng->randomSample(generalStoreItems)) {
                item.itemId = static_cast<ItemId>(id);
            } else {
                RandomItemType kind = grng->random(2) ? RANDOM_ITEM_CLOAK : RANDOM_ITEM_BOOTS;
                pItemTable->generateItem(generalStoreLevels[isSpecial][house - FIRST_GENERAL_STORE], kind, &item);
            }
            break;
        }
        item.SetIdentified();
    }
}

std::vector<DialogueId> GUIWindow_Mm6Shop::listShopLearnableSkills() {
    return {};
}

std::array<Item, 12> &GUIWindow_Mm6Shop::stock(bool isSpecial) {
    return isSpecial ? pParty->specialItemsInShops[houseId()] : pParty->standartItemsInShops[houseId()];
}

Recti GUIWindow_Mm6Shop::itemRect(int index) const {
    Sizei size = shop_ui_items_in_store[index]->size();
    Pointi pos;
    if (buildingType() == HOUSE_TYPE_WEAPON_SHOP) {
        pos = {60 + 70 * index - size.w / 2, 30 + weaponYPos[index]};
    } else if (buildingType() == HOUSE_TYPE_ARMOR_SHOP) {
        pos = index < 4 ? Pointi(86 + 105 * index - size.w / 2, 98 - size.h) : Pointi(90 + 105 * (index - 4) - size.w / 2, 126);
    } else {
        int column = index % 6;
        int shelf = buildingType() == HOUSE_TYPE_GENERAL_STORE ? 308 : index < 6 ? 152 : 306;
        pos = {40 + 75 * column - size.w / 2, std::max(shelf - size.h, 0)};
        if (column == 0)
            pos.x = std::max(pos.x, 18);
        if (column == 5)
            pos.x = std::min(pos.x, 457 - size.w);
    }
    return Recti(pos, size);
}
