#include "ItemUseMm6.h"

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <utility>

#include "Engine/Data/SoundEnums.h"
#include "Engine/Engine.h"
#include "Engine/EngineIocContainer.h"
#include "Engine/Localization.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/SpellFxRenderer.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/ItemTable.h"

#include "GUI/GUIMessageQueue.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIStatusBar.h"

#include "Media/Audio/AudioPlayer.h"

static SpellFxRenderer *spell_fx_renderer = EngineIocContainer::ResolveSpellFxRenderer();

static void rejectItem() {
    engine->_statusBar->setEvent(LSTR_S_CAN_NOT_BE_USED_THAT_WAY, pParty->pPickedItem.GetDisplayName());
    pAudioPlayer->playUISound(SOUND_error);
}

static void lowerStat(Character *character, Attribute stat, int amount) {
    character->_stats[stat] = std::max(1, character->_stats[stat] - amount);
}

static bool drinkEssence(Character *character, Attribute raised, Attribute lowered) {
    if (std::exchange(character->_pureStatPotionUsed[raised], true))
        return false;
    character->_stats[raised] += 15;
    lowerStat(character, lowered, 5);
    return true;
}

static void lowerOtherStats(Character *character, std::optional<Attribute> except) {
    for (Attribute stat : character->_stats.indices())
        if (stat != except)
            lowerStat(character, stat, 1);
}

static void applyPotionBuff(Character *character, CharacterBuff buff) {
    character->pCharacterBuffs[buff].Apply(pParty->GetPlayingTime() + Duration::fromHours(6), MASTERY_MASTER, 5, 0, -1);
}

static bool eatHerb(Character *character) {
    switch (std::to_underlying(pParty->pPickedItem.itemId)) {
        case 160:
            if (!character->conditions.has(CONDITION_POISON_WEAK))
                character->conditions.set(CONDITION_POISON_WEAK, pParty->GetPlayingTime());
            return true;
        case 161:
            character->mana = std::min(character->mana + 2, character->GetMaxMana());
            break;
        case 162:
            character->Heal(2);
            break;
        default:
            return false;
    }
    character->playReaction(SPEECH_DRINK_POTION);
    return true;
}

static bool drinkPotion(Character *character) {
    auto setTemporaryStats = [&] (int value) { character->_statBonuses.fill(value); };
    auto setTemporaryResistances = [&] (int value) {
        character->sResFireBonus = character->sResAirBonus = character->sResWaterBonus = value;
        character->sResBodyBonus = character->sResMindBonus = value;
    };

    switch (std::to_underlying(pParty->pPickedItem.itemId)) {
        case 164: // Cure wounds.
            character->Heal(10);
            break;
        case 165: // Magic potion.
            character->mana = std::min(character->mana + 10, character->GetMaxMana());
            break;
        case 166: // Energy.
            setTemporaryStats(10);
            break;
        case 167: // Protection.
            character->sACModifier = 10;
            break;
        case 168: // Resistance.
            setTemporaryResistances(10);
            break;
        case 169: // Cure poison.
            character->conditions.reset(CONDITION_POISON_WEAK);
            character->conditions.reset(CONDITION_POISON_MEDIUM);
            character->conditions.reset(CONDITION_POISON_SEVERE);
            break;
        case 170: // Supreme protection.
            character->sACModifier = 20;
            break;
        case 171: // Restoration.
            for (Condition condition : Segment(CONDITION_CURSED, CONDITION_UNCONSCIOUS))
                character->conditions.reset(condition);
            break;
        case 172: // Extreme energy.
            setTemporaryStats(20);
            break;
        case 173: // Super resistance.
            setTemporaryResistances(20);
            break;
        case 174:
            applyPotionBuff(character, CHARACTER_BUFF_HEROISM);
            break;
        case 175:
            applyPotionBuff(character, CHARACTER_BUFF_HASTE);
            break;
        case 176:
            applyPotionBuff(character, CHARACTER_BUFF_STONESKIN);
            break;
        case 177:
            applyPotionBuff(character, CHARACTER_BUFF_BLESS);
            break;
        case 178: // Divine power.
            character->sLevelModifier = 20;
            character->sAgeModifier++;
            break;
        case 179: // Divine cure.
            if (character->health > character->GetMaxHealth())
                return false;
            character->health += 100;
            if (character->health > 0)
                character->conditions.reset(CONDITION_UNCONSCIOUS);
            character->sAgeModifier++;
            break;
        case 180: // Divine magic.
            if (character->mana > character->GetMaxMana())
                return false;
            character->mana += 100;
            character->sAgeModifier++;
            break;
        case 181:
            if (!drinkEssence(character, ATTRIBUTE_MIGHT, ATTRIBUTE_INTELLIGENCE))
                return false;
            break;
        case 182:
            if (!drinkEssence(character, ATTRIBUTE_INTELLIGENCE, ATTRIBUTE_MIGHT))
                return false;
            break;
        case 183:
            if (!drinkEssence(character, ATTRIBUTE_PERSONALITY, ATTRIBUTE_SPEED))
                return false;
            break;
        case 184:
            if (std::exchange(character->_pureStatPotionUsed[ATTRIBUTE_ENDURANCE], true))
                return false;
            character->_stats[ATTRIBUTE_ENDURANCE] += 15;
            lowerOtherStats(character, ATTRIBUTE_ENDURANCE);
            break;
        case 185:
            if (!drinkEssence(character, ATTRIBUTE_ACCURACY, ATTRIBUTE_LUCK))
                return false;
            break;
        case 186:
            if (!drinkEssence(character, ATTRIBUTE_SPEED, ATTRIBUTE_PERSONALITY))
                return false;
            break;
        case 187:
            if (!drinkEssence(character, ATTRIBUTE_LUCK, ATTRIBUTE_ACCURACY))
                return false;
            break;
        case 188: // Rejuvenation.
            lowerOtherStats(character, std::nullopt);
            character->sAgeModifier = 0;
            break;
        default:
            return false;
    }
    character->playReaction(SPEECH_DRINK_POTION);
    return true;
}

static bool checkCanAct(const Character &character) {
    if (character.CanAct())
        return true;
    engine->_statusBar->setEvent(LSTR_THAT_PLAYER_IS_S, localization->characterConditionName(character.GetMajorConditionIdx()));
    pAudioPlayer->playUISound(SOUND_error);
    return false;
}

static void learnSpell(Character *character) {
    SpellId spell = static_cast<SpellId>(std::to_underlying(pParty->pPickedItem.itemId) - 299);
    if (character->bHaveSpell[spell]) {
        engine->_statusBar->setEvent(LSTR_YOU_ALREADY_KNOW_THE_S_SPELL, pParty->pPickedItem.GetDisplayName());
        pAudioPlayer->playUISound(SOUND_error);
    } else if (checkCanAct(*character)) {
        if (!character->HasSkill(skillForSpell(spell))) {
            engine->_statusBar->setEvent(LSTR_YOU_DONT_HAVE_THE_SKILL_TO_LEARN_S, pParty->pPickedItem.GetDisplayName());
            character->playReaction(SPEECH_CANT_LEARN_SPELL);
            return;
        }
        character->bHaveSpell[spell] = true;
        character->playReaction(SPEECH_LEARN_SPELL);
        pParty->takeHoldingItem();
    }
}

static void playInstrument(Character *character, SoundId sound) {
    pAudioPlayer->playUISound(sound);
    character->playReaction(SPEECH_QUEST_GOT);
}

static void useDeckOfFate(Character *character, int targetCharacter) {
    struct ResistanceCard {
        int16_t Character::*value;
        LstrId name;
    };
    static constexpr std::array<Attribute, 7> statCards = { // From January to July.
        ATTRIBUTE_MIGHT, ATTRIBUTE_INTELLIGENCE, ATTRIBUTE_PERSONALITY, ATTRIBUTE_ENDURANCE, ATTRIBUTE_ACCURACY, ATTRIBUTE_SPEED, ATTRIBUTE_LUCK
    };
    static constexpr std::array<ResistanceCard, 5> resistanceCards = {{ // From August to December.
        {&Character::sResFireBase, LSTR_FIRE},
        {&Character::sResWaterBase, LSTR_COLD},
        {&Character::sResAirBase, LSTR_ELECTRICITY},
        {&Character::sResBodyBase, LSTR_POISON},
        {&Character::sResMindBase, LSTR_MAGIC}
    }};

    int value = pParty->uCurrentMonthWeek + 1;
    int month = pParty->uCurrentMonth;
    std::string name;
    if (month < statCards.size()) {
        character->_stats[statCards[month]] += value;
        name = localization->attributeName(statCards[month]);
    } else {
        const ResistanceCard &card = resistanceCards[month - statCards.size()];
        character->*card.value += value;
        name = localization->str(card.name);
    }
    engine->_statusBar->setEvent(fmt::format("+{} {} {}", value, name, localization->str(LSTR_PERMANENT)));
    pParty->takeHoldingItem();
    spell_fx_renderer->SetPlayerBuffAnim(SPELL_QUEST_COMPLETED, targetCharacter);
    playInstrument(character, SOUND_chimes);

    Condition condition = CONDITION_GOOD;
    switch (pParty->uCurrentDayOfMonth) {
        case 6:
        case 20:
            condition = CONDITION_ERADICATED;
            break;
        case 12:
        case 26:
            condition = CONDITION_DEAD;
            break;
        case 4:
        case 25:
            condition = CONDITION_PETRIFIED;
            break;
        default:
            return;
    }
    character->conditions.set(condition, pParty->GetPlayingTime());
    pAudioPlayer->playUISound(SOUND_gong);
}

static void useMiscItem(Character *character, int targetCharacter) {
    switch (std::to_underlying(pParty->pPickedItem.itemId)) {
        case 447:
            useDeckOfFate(character, targetCharacter);
            return;
        case 461: // Bell.
            playInstrument(character, SOUND_church);
            return;
        case 462: // Gong.
            playInstrument(character, SOUND_gong);
            return;
        case 463: // Horseshoe.
            character->uSkillPoints += 2;
            engine->_statusBar->setEvent(LSTR_2_SKILL_POINTS);
            spell_fx_renderer->SetPlayerBuffAnim(SPELL_QUEST_COMPLETED, targetCharacter);
            playInstrument(character, SOUND_hurp);
            pParty->takeHoldingItem();
            return;
        case 475: // Chime.
            playInstrument(character, SOUND_chimes);
            return;
        case 478: // Flute.
            playInstrument(character, SOUND_flute);
            return;
        case 479: // Harp.
            playInstrument(character, SOUND_hurp);
            return;
        default:
            rejectItem();
            return;
    }
}

/**
 * Uses up the scroll in the hand, and casts its spell once the inventory is closed.
 *
 * @param character                     Character who reads the scroll.
 */
static void castScroll(Character *character) {
    if (!checkCanAct(*character))
        return;

    int spell = std::to_underlying(pParty->takeHoldingItem().itemId) - 199;
    onEscape();
    engine->_messageQueue->addMessageNextFrame(UIMSG_SpellScrollUse, spell, character->characterIndex());
}

void useItemMm6(Character *activeCharacter, int targetCharacter) {
    Character *character = &pParty->pCharacters[targetCharacter];
    switch (pParty->pPickedItem.type()) {
        case ITEM_TYPE_REAGENT:
            if (!eatHerb(character))
                return rejectItem();
            finishUsingItem(activeCharacter, targetCharacter, SOUND_eat);
            return;
        case ITEM_TYPE_POTION:
            if (!drinkPotion(character))
                return rejectItem();
            finishUsingItem(activeCharacter, targetCharacter, SOUND_drink);
            return;
        case ITEM_TYPE_SPELL_SCROLL:
            castScroll(character);
            return;
        case ITEM_TYPE_BOOK:
            learnSpell(character);
            return;
        case ITEM_TYPE_MESSAGE_SCROLL:
            if (checkCanAct(*character)) {
                CreateMsgScrollWindow(pParty->pPickedItem.itemId);
                character->playReaction(SPEECH_READ_SCROLL);
            }
            return;
        default:
            useMiscItem(character, targetCharacter);
            return;
    }
}
