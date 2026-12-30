#include "Temple.h"

#include <algorithm>
#include <string>
#include <vector>

#include "GUI/UI/UIStatusBar.h"
#include "GUI/GUIFont.h"
#include "GUI/GUIMessageQueue.h"

#include "Engine/Localization.h"
#include "Engine/PriceCalculator.h"
#include "Engine/LocationInfo.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/SpellFxRenderer.h"
#include "Engine/Spells/CastSpellInfo.h"
#include "Engine/Party.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Engine.h"
#include "Engine/Resources/ResourceManager.h"

#include "Media/Audio/AudioPlayer.h"

void GUIWindow_Temple::mainDialogue() {
    int price = PriceCalculator::templeHealingCostForPlayer(&pParty->activeCharacter(), houseTable[houseId()].fPriceMultiplier);
    std::string healString = fmt::format("{} {} {}", localization->str(LSTR_HEAL), price, localization->str(LSTR_GOLD));
    std::vector<std::string> optionsText = {isPlayerHealableByTemple(pParty->activeCharacter()) ? healString : "", localization->str(LSTR_DONATE)};
    if (!engine->resources()->isMm6())
        optionsText.push_back(localization->str(LSTR_LEARN_SKILLS));

    drawOptions(optionsText, colorTable.PaleCanary);
}

void GUIWindow_Temple::healDialogue() {
    Character &character = pParty->activeCharacter();
    if (!isPlayerHealableByTemple(character))
        return;

    int price = PriceCalculator::templeHealingCostForPlayer(&character, houseTable[houseId()].fPriceMultiplier);
    if (pParty->GetGold() < price) {
        engine->_statusBar->setEvent(LSTR_YOU_DONT_HAVE_ENOUGH_GOLD);
        playHouseSound(houseId(), HOUSE_SOUND_GENERAL_NOT_ENOUGH_GOLD);
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 1, 0);
        return;
    }

    bool keepZombie = isEvilTemple() && character.IsZombie();
    bool makeZombie = isEvilTemple() && !keepZombie && character.classType != CLASS_LICH &&
                      character.conditions.hasAny({CONDITION_ERADICATED, CONDITION_PETRIFIED, CONDITION_DEAD});

    bool keepDead = isBaaTemple() && character.conditions.hasAny({CONDITION_ERADICATED, CONDITION_PETRIFIED, CONDITION_DEAD});

    for (Condition condition : allConditions()) {
        bool isDeath = condition == CONDITION_ERADICATED || condition == CONDITION_PETRIFIED || condition == CONDITION_DEAD;
        if ((condition != CONDITION_ZOMBIE || !keepZombie) && (!isDeath || !keepDead))
            character.resetCondition(condition);
    }
    if (makeZombie)
        character.SetCondition(CONDITION_ZOMBIE, 0);
    pParty->TakeGold(price);
    if (!keepDead) {
        character.health = character.GetMaxHealth();
        character.mana = character.GetMaxMana();
    }
    pAudioPlayer->playExclusiveSound(SOUND_heal);
    character.playReaction(SPEECH_TEMPLE_HEAL);
    if (engine->resources()->isMm6())
        engine->spell_fx_renedrer->SetPlayerBuffAnim(SPELL_QUEST_COMPLETED, pParty->activeCharacterIndex());
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 1, 0);
}

void GUIWindow_Temple::donateDialogue() {
    int price = houseTable[houseId()].fPriceMultiplier;
    if (pParty->GetGold() >= price) {
        pParty->TakeGold(price);
        LocationInfo *ddm = &currentLocationInfo();

        if (engine->resources()->isMm6()) {
            if (ddm->reputation < 200)
                ddm->reputation = std::min(ddm->reputation + 200, 200);
        } else if (ddm->reputation > -5) {
            ddm->reputation -= 1;
        }
        int day = pParty->uCurrentDayOfMonth % 7;
        int counter = _templeSpellCounter[pParty->activeCharacterIndex()] % 7;
        if (counter == day && engine->resources()->isMm6()) {
            static constexpr std::array<std::pair<int, SpellId>, 5> BLESSINGS = {{
                {200, SPELL_MM6_GUARDIAN_ANGEL}, {400, SPELL_MM6_WIZARD_EYE}, {600, SPELL_MM6_DAY_OF_THE_GODS},
                {800, SPELL_MM6_HOUR_OF_POWER}, {1000, SPELL_MM6_DAY_OF_PROTECTION}
            }};
            for (auto [reputation, spell] : BLESSINGS)
                if (pParty->GetPartyReputation() > reputation)
                    pushTempleSpell(spell);
        } else if (counter == day) {
            if (ddm->reputation <= -5)
                pushTempleSpell(SPELL_AIR_WIZARD_EYE);
            if (ddm->reputation <= -10)
                pushTempleSpell(SPELL_SPIRIT_PRESERVATION);
            if (ddm->reputation <= -15)
                pushTempleSpell(SPELL_BODY_PROTECTION_FROM_MAGIC);
            if (ddm->reputation <= -20)
                pushTempleSpell(SPELL_LIGHT_HOUR_OF_POWER);
            if (ddm->reputation <= -25)
                pushTempleSpell(SPELL_LIGHT_DAY_OF_PROTECTION);
        }
        _templeSpellCounter[pParty->activeCharacterIndex()]++;
        if (engine->resources()->isMm6() && isBaaTemple() && ddm->reputation > -800)
            ddm->reputation -= 200;
        pParty->activeCharacter().playReaction(SPEECH_TEMPLE_DONATE);
        engine->_statusBar->setEvent(LSTR_THANK_YOU);
    } else {
        engine->_statusBar->setEvent(LSTR_YOU_DONT_HAVE_ENOUGH_GOLD);
        if (engine->resources()->isMm6())
            playHouseSound(houseId(), HOUSE_SOUND_GENERAL_NOT_ENOUGH_GOLD);
    }
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 1, 0);
}

GUIWindow_Temple::GUIWindow_Temple(HouseId houseId) : GUIWindow_House(houseId) {
    _templeSpellCounter.resize(pParty->pCharacters.size());
    std::fill(_templeSpellCounter.begin(), _templeSpellCounter.end(), 0);
}

void GUIWindow_Temple::houseDialogueOptionSelected(DialogueId option) {
    _currentDialogue = option;
    if (IsSkillLearningDialogue(option))
        learnSelectedSkill(GetLearningDialogueSkill(option));
}

void GUIWindow_Temple::houseSpecificDialogue() {
    // TODO(pskelton): check this behaviour
    if (!pParty->hasActiveCharacter()) // avoid nzi
        pParty->setActiveToFirstCanAct();

    switch (_currentDialogue) {
      case DIALOGUE_MAIN:
        mainDialogue();
        break;
      case DIALOGUE_TEMPLE_HEAL:
        healDialogue();
        break;
      case DIALOGUE_TEMPLE_DONATE:
        donateDialogue();
        break;
      case DIALOGUE_LEARN_SKILLS:
        learnSkillsDialogue(colorTable.PaleCanary);
        break;
      default:
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 1, 0);
        break;
    }
}

std::vector<DialogueId> GUIWindow_Temple::listDialogueOptions() {
    switch (_currentDialogue) {
      case DIALOGUE_MAIN:
        if (engine->resources()->isMm6())
            return {DIALOGUE_TEMPLE_HEAL, DIALOGUE_TEMPLE_DONATE};
        return {DIALOGUE_TEMPLE_HEAL, DIALOGUE_TEMPLE_DONATE, DIALOGUE_LEARN_SKILLS};
      case DIALOGUE_LEARN_SKILLS:
        return {DIALOGUE_LEARN_UNARMED, DIALOGUE_LEARN_DODGE, DIALOGUE_LEARN_MERCHANT};
      default:
        return {};
    }
}

void GUIWindow_Temple::updateDialogueOnEscape() {
    if (IsSkillLearningDialogue(_currentDialogue)) {
        _currentDialogue = DIALOGUE_LEARN_SKILLS;
        return;
    }
    if (_currentDialogue == DIALOGUE_MAIN) {
        _currentDialogue = DIALOGUE_NULL;
        return;
    }
    _currentDialogue = DIALOGUE_MAIN;
}

void GUIWindow_Temple::playHouseGoodbyeSpeech() {
    playHouseSound(houseId(), HOUSE_SOUND_TEMPLE_GOODBYE);
}

bool GUIWindow_Temple::isPlayerHealableByTemple(const Character &player) const {
    if (engine->resources()->isMm6()) {
        Condition worst = player.GetMajorConditionIdx();
        if (isBaaTemple() && worst >= CONDITION_DEAD && worst <= CONDITION_ERADICATED) {
            for (Condition condition : allConditions())
                if (condition < CONDITION_UNCONSCIOUS && player.conditions.has(condition))
                    return true; // The other conditions are healed, the character stays dead.
            return false;
        }
        if (worst == CONDITION_ERADICATED)
            return houseId() == HOUSE_TEMPLE_FREE_HAVEN_MM6;
        return worst != CONDITION_GOOD || player.health < player.GetMaxHealth() || player.mana < player.GetMaxMana();
    }

    if (player.health >= player.GetMaxHealth() && player.mana >= player.GetMaxMana() && player.GetMajorConditionIdx() == CONDITION_GOOD) {
        // fully healthy
        return false;
    } else if (player.GetMajorConditionIdx() == CONDITION_ZOMBIE) {
        // zombie cant be healed at these tmeples
        return !isEvilTemple();
    }

    return true;
}

bool GUIWindow_Temple::isEvilTemple() const {
    return !engine->resources()->isMm6() && (houseId() == HOUSE_TEMPLE_DEYJA || houseId() == HOUSE_TEMPLE_PIT || houseId() == HOUSE_TEMPLE_MOUNT_NIGHON);
}

bool GUIWindow_Temple::isBaaTemple() const {
    return engine->resources()->isMm6() && houseId() == HOUSE_TEMPLE_BAA_MM6;
}
