#include "MagicGuild.h"

#include <array>
#include <string>
#include <utility>
#include <vector>

#include "Engine/Engine.h"
#include "Engine/EngineIocContainer.h"
#include "Engine/Tables/HouseTable.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Localization.h"
#include "Engine/Objects/Item.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MerchantTable.h"
#include "Engine/Party.h"
#include "Engine/PriceCalculator.h"
#include "Engine/AssetsManager.h"
#include "Engine/Data/HouseEnumFunctions.h"

#include "GUI/GUIWindow.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/UI/UIStatusBar.h"
#include "GUI/UI/Houses/Shops.h"

#include "Media/Audio/AudioPlayer.h"

#include "Io/Mouse.h"

#include "Engine/Random/Random.h"
#include "Engine/Resources/ResourceManager.h"

static constexpr IndexedArray<MagicSchool, HOUSE_TYPE_FIRE_GUILD, HOUSE_TYPE_DARK_GUILD> guildSpellsSchool = {
    {HOUSE_TYPE_FIRE_GUILD,   MAGIC_SCHOOL_FIRE},
    {HOUSE_TYPE_AIR_GUILD,    MAGIC_SCHOOL_AIR},
    {HOUSE_TYPE_WATER_GUILD,  MAGIC_SCHOOL_WATER},
    {HOUSE_TYPE_EARTH_GUILD,  MAGIC_SCHOOL_EARTH},
    {HOUSE_TYPE_SPIRIT_GUILD, MAGIC_SCHOOL_SPIRIT},
    {HOUSE_TYPE_MIND_GUILD,   MAGIC_SCHOOL_MIND},
    {HOUSE_TYPE_BODY_GUILD,   MAGIC_SCHOOL_BODY},
    {HOUSE_TYPE_LIGHT_GUILD,  MAGIC_SCHOOL_LIGHT},
    {HOUSE_TYPE_DARK_GUILD,   MAGIC_SCHOOL_DARK}
};

static constexpr IndexedArray<DialogueId, HOUSE_TYPE_FIRE_GUILD, HOUSE_TYPE_DARK_GUILD> learnableMagicSkillDialogue = {
    {HOUSE_TYPE_FIRE_GUILD,   DIALOGUE_LEARN_FIRE},
    {HOUSE_TYPE_AIR_GUILD,    DIALOGUE_LEARN_AIR},
    {HOUSE_TYPE_WATER_GUILD,  DIALOGUE_LEARN_WATER},
    {HOUSE_TYPE_EARTH_GUILD,  DIALOGUE_LEARN_EARTH},
    {HOUSE_TYPE_SPIRIT_GUILD, DIALOGUE_LEARN_SPIRIT},
    {HOUSE_TYPE_MIND_GUILD,   DIALOGUE_LEARN_MIND},
    {HOUSE_TYPE_BODY_GUILD,   DIALOGUE_LEARN_BODY},
    {HOUSE_TYPE_LIGHT_GUILD,  DIALOGUE_LEARN_LIGHT},
    {HOUSE_TYPE_DARK_GUILD,   DIALOGUE_LEARN_DARK}
};

static constexpr IndexedArray<DialogueId, HOUSE_TYPE_FIRE_GUILD, HOUSE_TYPE_DARK_GUILD> learnableAdditionalSkillDialogue = {
    {HOUSE_TYPE_FIRE_GUILD,   DIALOGUE_LEARN_LEARNING},
    {HOUSE_TYPE_AIR_GUILD,    DIALOGUE_LEARN_LEARNING},
    {HOUSE_TYPE_WATER_GUILD,  DIALOGUE_LEARN_LEARNING},
    {HOUSE_TYPE_EARTH_GUILD,  DIALOGUE_LEARN_LEARNING},
    {HOUSE_TYPE_SPIRIT_GUILD, DIALOGUE_LEARN_MEDITATION},
    {HOUSE_TYPE_MIND_GUILD,   DIALOGUE_LEARN_MEDITATION},
    {HOUSE_TYPE_BODY_GUILD,   DIALOGUE_LEARN_MEDITATION},
    {HOUSE_TYPE_LIGHT_GUILD,  DIALOGUE_NULL},
    {HOUSE_TYPE_DARK_GUILD,   DIALOGUE_NULL}
};

static constexpr IndexedArray<Mastery, HOUSE_FIRST_MAGIC_GUILD, HOUSE_LAST_MAGIC_GUILD> guildSpellsMastery = {
    {HOUSE_FIRE_GUILD_EMERALD_ISLAND,   MASTERY_NOVICE},
    {HOUSE_FIRE_GUILD_HARMONDALE,       MASTERY_EXPERT},
    {HOUSE_FIRE_GUILD_TULAREAN_FOREST,  MASTERY_MASTER},
    {HOUSE_FIRE_GUILD_MOUNT_NIGHON,     MASTERY_GRANDMASTER},
    {HOUSE_AIR_GUILD_EMERALD_ISLAND,    MASTERY_NOVICE},
    {HOUSE_AIR_GUILD_HARMONDALE,        MASTERY_EXPERT},
    {HOUSE_AIR_GUILD_TULAREAN_FOREST,   MASTERY_MASTER},
    {HOUSE_AIR_GUILD_CELESTE,           MASTERY_GRANDMASTER},
    {HOUSE_WATER_GUILD_HARMONDALE,      MASTERY_NOVICE},
    {HOUSE_WATER_GUILD_TULAREAN_FOREST, MASTERY_EXPERT},
    {HOUSE_WATER_GUILD_BRACADA_DESERT,  MASTERY_MASTER},
    {HOUSE_WATER_GUILD_EVENMORN_ISLAND, MASTERY_GRANDMASTER},
    {HOUSE_EARTH_GUILD_HARMONDALE,      MASTERY_NOVICE},
    {HOUSE_EARTH_GUILD_TULAREAN_FOREST, MASTERY_EXPERT},
    {HOUSE_EARTH_GUILD_STONE_CITY,      MASTERY_MASTER},
    {HOUSE_EARTH_GUILD_PIT,             MASTERY_GRANDMASTER},
    {HOUSE_SPIRIT_GUILD_EMERALD_ISLAND, MASTERY_NOVICE},
    {HOUSE_SPIRIT_GUILD_HARMONDALE,     MASTERY_EXPERT},
    {HOUSE_SPIRIT_GUILD_DEYJA,          MASTERY_MASTER},
    {HOUSE_SPIRIT_GUILD_ERATHIA,        MASTERY_GRANDMASTER},
    {HOUSE_MIND_GUILD_HARMONDALE,       MASTERY_NOVICE},
    {HOUSE_MIND_GUILD_ERATHIA,          MASTERY_EXPERT},
    {HOUSE_MIND_GUILD_TATALIA,          MASTERY_MASTER},
    {HOUSE_MIND_GUILD_AVLEE,            MASTERY_GRANDMASTER},
    {HOUSE_BODY_GUILD_EMERALD_ISLAND,   MASTERY_NOVICE},
    {HOUSE_BODY_GUILD_HARMONDALE,       MASTERY_EXPERT},
    {HOUSE_BODY_GUILD_ERATHIA,          MASTERY_MASTER},
    {HOUSE_BODY_GUILD_AVLEE,            MASTERY_GRANDMASTER},
    {HOUSE_LIGHT_GUILD_BRACADA_DESERT,  MASTERY_EXPERT},
    {HOUSE_LIGHT_GUILD_CELESTE,         MASTERY_GRANDMASTER},
    {HOUSE_DARK_GUILD_DEYJA,            MASTERY_EXPERT},
    {HOUSE_DARK_GUILD_PIT,              MASTERY_GRANDMASTER}
};

static constexpr int FIRST_SPELLBOOK_MM6 = 300;
static constexpr int FIRST_MAGIC_GUILD_MM6 = 119;
static constexpr std::array<int, 34> guildAwardsMm6 = { // MM6.exe 0x4C3CB8, by house.
    74, 74, 72, 72, 75, 75, 73, 73, 78, 78, 77, 77, 76, 76, 79, 79, 80, 80, 64, 64, 65, 65,
    69, 70, 71, 70, 69, 71, 66, 66, 67, 67, 68, 68
};
static constexpr std::array<int, 22> guildSpellsMm6 = {7, 11, 7, 11, 7, 11, 7, 11, 7, 11, 7, 11, 7, 11, 6, 10, 6, 10, 4, 8, 4, 8}; // MM6.exe 0x4C48B0.

/**
 * @param houseId                       Guild in MM6 that teaches skills of several schools, or weapon, armor and other skills.
 * @return                              What the guild offers.
 */
static std::vector<DialogueId> combinedGuildOptions(HouseId houseId) {
    switch (std::to_underlying(houseId)) {
    case 137:
    case 138:
        return {DIALOGUE_GUILD_BUY_BOOKS, DIALOGUE_LEARN_FIRE, DIALOGUE_LEARN_AIR, DIALOGUE_LEARN_WATER, DIALOGUE_LEARN_EARTH};
    case 139:
    case 140:
        return {DIALOGUE_GUILD_BUY_BOOKS, DIALOGUE_LEARN_SPIRIT, DIALOGUE_LEARN_MIND, DIALOGUE_LEARN_BODY};
    case 141:
        return {DIALOGUE_LEARN_SWORD, DIALOGUE_LEARN_AXE, DIALOGUE_LEARN_SPEAR, DIALOGUE_LEARN_STAFF, DIALOGUE_LEARN_LEATHER};
    case 142:
    case 144:
        return {DIALOGUE_LEARN_MACE, DIALOGUE_LEARN_BOW, DIALOGUE_LEARN_CHAIN, DIALOGUE_LEARN_SHIELD, DIALOGUE_LEARN_BODYBUILDING};
    case 143:
    case 146:
        return {DIALOGUE_LEARN_CHAIN, DIALOGUE_LEARN_BOW, DIALOGUE_LEARN_SHIELD, DIALOGUE_LEARN_PLATE, DIALOGUE_LEARN_REPAIR};
    case 145:
        return {DIALOGUE_LEARN_SWORD, DIALOGUE_LEARN_AXE, DIALOGUE_LEARN_SPEAR, DIALOGUE_LEARN_STAFF, DIALOGUE_LEARN_REPAIR};
    case 147:
    case 149:
    case 151:
        return {DIALOGUE_LEARN_DAGGER, DIALOGUE_LEARN_MERCHANT, DIALOGUE_LEARN_ITEM_ID, DIALOGUE_LEARN_PERCEPTION, DIALOGUE_LEARN_TRAP_DISARM};
    case 148:
    case 150:
    case 152:
        return {DIALOGUE_LEARN_LEATHER, DIALOGUE_LEARN_DIPLOMACY, DIALOGUE_LEARN_ITEM_ID, DIALOGUE_LEARN_PERCEPTION, DIALOGUE_LEARN_TRAP_DISARM};
    default:
        return {};
    }
}

bool isGuildMm6(HouseId houseId) {
    int guild = std::to_underlying(houseId) - FIRST_MAGIC_GUILD_MM6;
    return guild >= 0 && guild < guildAwardsMm6.size();
}

HouseId guildStockId(HouseId houseId) {
    if (!engine->resources()->isMm6())
        return houseId;
    return static_cast<HouseId>(std::to_underlying(houseId) - FIRST_MAGIC_GUILD_MM6 + std::to_underlying(HOUSE_FIRST_MAGIC_GUILD));
}

bool isGuildMember(const Character &character, HouseId houseId) {
    if (!engine->resources()->isMm6())
        return character._achievedAwardsBits[membershipAwardForGuild(houseId)];

    assert(isGuildMm6(houseId));
    return character._achievedAwardsBits[static_cast<AwardId>(guildAwardsMm6[std::to_underlying(houseId) - FIRST_MAGIC_GUILD_MM6])];
}

void GUIWindow_MagicGuild::mainDialogue() {
    Recti working_window = this->frameRect;
    working_window.x = SIDE_TEXT_BOX_POS_X;
    working_window.w = SIDE_TEXT_BOX_WIDTH;

    if (!isGuildMember(pParty->activeCharacter(), houseId())) {
        const std::string &membersOnlyText = pNPCTopics[engine->resources()->isMm6() ? 171 : 121].pText;
        int textHeight = assets->pFontArrus->CalcTextHeight(membersOnlyText, working_window.w, 0);
        DrawTitleText(assets->pFontArrus.get(), 0, (212 - textHeight) / 2 + 101, colorTable.PaleCanary, membersOnlyText, 3, working_window);
        pDialogueWindow->pNumPresenceButton = 0;
        return;
    }

    if (buildingType() == HOUSE_TYPE_SHADOW_GUILD || buildingType() == HOUSE_TYPE_MERCENARY_GUILD) {
        learnSkillsDialogue(colorTable.PaleCanary);
        return;
    }

    if (!checkIfPlayerCanInteract())
        return;

    std::vector<std::string> optionsText;

    bool haveLearnableSkills = false;
    int buttonsLimit = pDialogueWindow->pStartingPosActiveItem + pDialogueWindow->pNumPresenceButton;
    for (int i = pDialogueWindow->pStartingPosActiveItem; i < buttonsLimit; ++i) {
        if (pDialogueWindow->GetControl(i)->msg_param == std::to_underlying(DIALOGUE_GUILD_BUY_BOOKS)) {
            optionsText.push_back(localization->str(LSTR_BUY_SPELLS));
        } else {
            Skill skill = GetLearningDialogueSkill((DialogueId)pDialogueWindow->GetControl(i)->msg_param);
            if (skillMaxMasteryPerClass[pParty->activeCharacter().classType][skill] != MASTERY_NONE &&
                !pParty->activeCharacter().pActiveSkills[skill]) {
                optionsText.push_back(localization->skillName(skill));
                haveLearnableSkills = true;
            } else {
                optionsText.push_back("");
            }
        }
    }

    int pPrice = PriceCalculator::skillLearningCostForPlayer(&pParty->activeCharacter(), houseTable[houseId()]);

    if (haveLearnableSkills) {
        std::string skill_price_label = localization->format(LSTR_SKILL_COST_LU, pPrice);
        DrawTitleText(assets->pFontArrus.get(), 0, 146, colorTable.White, skill_price_label, 3, working_window);
    }

    drawOptions(optionsText, colorTable.PaleCanary, 24);
}

void GUIWindow_MagicGuild::buyBooksDialogue() {
    // TODO(pskelton): Extract common item picking code
    Recti working_window = this->frameRect;
    working_window.x = SIDE_TEXT_BOX_POS_X;
    working_window.w = SIDE_TEXT_BOX_WIDTH;

    render->DrawQuad2D(_shopBackground, {8, 8});
    int itemxind = 0;

    for (int pX = 32; pX < 452; pX += 70) { // top row
        if (stock()[itemxind].itemId != ITEM_NULL)
            render->DrawQuad2D(shop_ui_items_in_store[itemxind], {pX, 90});
        if (stock()[itemxind + 6].itemId != ITEM_NULL)
            render->DrawQuad2D(shop_ui_items_in_store[itemxind + 6], {pX, 250});

        ++itemxind;
    }

    if (checkIfPlayerCanInteract()) {
        int itemcount = 0;
        for (int i = 0; i < stock().size(); ++i)
            if (stock()[i].itemId != ITEM_NULL)
                ++itemcount;

        engine->_statusBar->drawForced(localization->str(LSTR_SELECT_THE_ITEM_TO_BUY), colorTable.White);

        if (!itemcount) { // shop empty
            Time nextGenTime = pParty->PartyTimes.guildNextRefreshTime[guildStockId(houseId())];
            DrawShops_next_generation_time_string(nextGenTime - pParty->GetPlayingTime(), working_window);
            return;
        }

        Pointi pt = EngineIocContainer::ResolveMouse()->position();
        int testx = (pt.x - 32) / 70;
        if (testx >= 0 && testx < 6) {
            if (pt.y >= 250)
                testx += 6;

            Item *item = &stock()[testx];

            if (item->itemId != ITEM_NULL) {
                int testpos;
                if (pt.y >= 250) {
                    testpos = 32 + 70 * testx - 420;
                } else {
                    testpos = 32 + 70 * testx;
                }

                if (pt.x >= testpos && pt.x <= testpos + (shop_ui_items_in_store[testx]->width())) {
                    if ((pt.y >= 90 && pt.y <= (90 + (shop_ui_items_in_store[testx]->height()))) || (pt.y >= 250 && pt.y <= (250 + (shop_ui_items_in_store[testx]->height())))) {
                        MerchantPhrase phrase = pParty->activeCharacter().SelectPhrasesTransaction(item, HOUSE_TYPE_MAGIC_SHOP, houseId(), SHOP_SCREEN_BUY);
                        std::string str = BuildDialogueString(pMerchantsBuyPhrases[phrase], pParty->activeCharacterIndex(), houseNpcs[currentHouseNpc].npc, item, houseId(), SHOP_SCREEN_BUY);
                        int textHeight = assets->pFontArrus->CalcTextHeight(str, working_window.w, 0);
                        DrawTitleText(assets->pFontArrus.get(), 0, (SIDE_TEXT_BOX_BODY_TEXT_HEIGHT - textHeight) / 2 + SIDE_TEXT_BOX_BODY_TEXT_OFFSET, colorTable.White, str, 3, working_window);
                        return;
                    }
                }
            }
        }
    }
}

void GUIWindow_MagicGuild::houseDialogueOptionSelected(DialogueId option) {
    _currentDialogue = option;
    if (option == DIALOGUE_GUILD_BUY_BOOKS) {
        if (pParty->PartyTimes.guildNextRefreshTime[guildStockId(houseId())] >= pParty->GetPlayingTime()) {
            for (int i = 0; i < stock().size(); ++i)
                if (stock()[i].itemId != ITEM_NULL)
                    shop_ui_items_in_store[i] = assets->getIcon(stock()[i].GetIconName());
        } else {
            Time nextGenTime = pParty->GetPlayingTime() + Duration::fromDays(houseTable[houseId()].generation_interval_days);
            generateSpellBooksForGuild();
            pParty->PartyTimes.guildNextRefreshTime[guildStockId(houseId())] = nextGenTime;
        }
    } else if (IsSkillLearningDialogue(option)) {
        learnSelectedSkill(GetLearningDialogueSkill(option));
    }
}

void GUIWindow_MagicGuild::houseSpecificDialogue() {
    switch (_currentDialogue) {
      case DIALOGUE_MAIN:
        mainDialogue();
        break;
      case DIALOGUE_GUILD_BUY_BOOKS:
        buyBooksDialogue();
        break;
      default:
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 1, 0);
        break;
    }
}

std::vector<DialogueId> GUIWindow_MagicGuild::listDialogueOptions() {
    HouseType guildType = buildingType();

    if (guildType > HOUSE_TYPE_DARK_GUILD)
        return _currentDialogue == DIALOGUE_MAIN ? combinedGuildOptions(houseId()) : std::vector<DialogueId>();

    switch (_currentDialogue) {
      case DIALOGUE_MAIN:
        if (learnableAdditionalSkillDialogue[guildType] != DIALOGUE_NULL) {
            return {DIALOGUE_GUILD_BUY_BOOKS, learnableMagicSkillDialogue[guildType], learnableAdditionalSkillDialogue[guildType]};
        } else {
            return {DIALOGUE_GUILD_BUY_BOOKS, learnableMagicSkillDialogue[guildType]};
        }
      default:
        return {};
    }
}

void GUIWindow_MagicGuild::houseScreenClick() {
    if (!checkIfPlayerCanInteract()) {
        pAudioPlayer->playUISound(SOUND_error);
        return;
    }

    Pointi pt = EngineIocContainer::ResolveMouse()->position();

    int testx = (pt.x - 32) / 70;
    if (testx >= 0 && testx < 6) {
        if (pt.y >= 250)
            testx += 6;

        Item &boughtItem = stock()[testx];
        if (boughtItem.itemId != ITEM_NULL) {
            int testpos;
            if (pt.y >= 250) {
                testpos = 32 + 70 * testx - 420;
            } else {
                testpos = 32 + 70 * testx;
            }

            if (pt.x >= testpos && pt.x <= testpos + (shop_ui_items_in_store[testx]->width())) {
                if ((pt.y >= 90 && pt.y <= (90 + (shop_ui_items_in_store[testx]->height()))) ||
                    (pt.y >= 250 && pt.y <= (250 + (shop_ui_items_in_store[testx]->height())))) {
                    float fPriceMultiplier = houseTable[houseId()].fPriceMultiplier;
                    int uPriceItemService = PriceCalculator::itemBuyingPriceForPlayer(&pParty->activeCharacter(), boughtItem.GetValue(), fPriceMultiplier);

                    if (pParty->GetGold() < uPriceItemService) {
                        playHouseSound(houseId(), HOUSE_SOUND_GENERAL_NOT_ENOUGH_GOLD);
                        engine->_statusBar->setEvent(LSTR_YOU_DONT_HAVE_ENOUGH_GOLD);
                        return;
                    }

                    std::optional<Pointi> pos = pParty->activeCharacter().inventory.findSpace(boughtItem);
                    if (pos) {
                        boughtItem.SetIdentified();
                        pParty->activeCharacter().inventory.add(*pos, boughtItem);
                        _transactionPerformed = true;
                        pParty->TakeGold(uPriceItemService);
                        boughtItem.Reset();
                        pParty->activeCharacter().playReaction(SPEECH_ITEM_BUY);
                        return;
                    }

                    pParty->activeCharacter().playReaction(SPEECH_NO_ROOM);
                    engine->_statusBar->setEvent(LSTR_PACK_IS_FULL);
                }
            }
        }
    }
}

std::array<Item, 12> &GUIWindow_MagicGuild::stock() const {
    return pParty->spellBooksInGuilds[guildStockId(houseId())];
}

void GUIWindow_MagicGuild::generateSpellBooksForGuild() {
    if (engine->resources()->isMm6()) {
        generateSpellBooksMm6();
        return;
    }

    HouseType guildType = buildingType();

    // Combined guilds exist only in MM6/MM8 and need to be processed separately
    assert(guildType >= HOUSE_TYPE_FIRE_GUILD && guildType <= HOUSE_TYPE_DARK_GUILD);

    MagicSchool schoolType = guildSpellsSchool[guildType];
    Mastery maxMastery = guildSpellsMastery[houseId()];
    Segment<ItemId> spellbooksForGuild = spellbooksForSchool(schoolType, maxMastery);

    for (int i = 0; i < stock().size(); ++i) {
        ItemId pItemNum = grng->randomSample(spellbooksForGuild);

        if (pItemNum == ITEM_SPELLBOOK_DIVINE_INTERVENTION && !pParty->_questBits[QBIT_DIVINE_INTERVENTION_RETRIEVED])
            pItemNum = ITEM_SPELLBOOK_SUNRAY;

        Item *itemSpellbook = &stock()[i];
        itemSpellbook->Reset();
        itemSpellbook->itemId = pItemNum;
        itemSpellbook->SetIdentified();

        shop_ui_items_in_store[i] = assets->getIcon(pItemTable->items[pItemNum].iconName);
    }
}

void GUIWindow_MagicGuild::generateSpellBooksMm6() {
    int spells = guildSpellsMm6[std::to_underlying(houseId()) - FIRST_MAGIC_GUILD_MM6];
    for (int i = 0; i < stock().size(); i++) {
        int school = std::to_underlying(buildingType()) - std::to_underlying(HOUSE_TYPE_FIRE_GUILD);
        if (buildingType() == HOUSE_TYPE_ELEMENTAL_GUILD) {
            school = grng->random(4);
        } else if (buildingType() == HOUSE_TYPE_SELF_GUILD) {
            school = 4 + grng->random(3);
        }

        Item &book = stock()[i];
        book.Reset();
        book.itemId = static_cast<ItemId>(FIRST_SPELLBOOK_MM6 + 11 * school + grng->random(spells));
        book.SetIdentified();
        shop_ui_items_in_store[i] = assets->getIcon(book.GetIconName());
    }
}
