#include "UIDialogueMm6.h"

#include <algorithm>
#include <array>
#include <memory>
#include <string>
#include <vector>

#include "Engine/ArenaEnumFunctions.h"
#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Localization.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Objects/NPC.h"
#include "Engine/Party.h"
#include "Engine/Random/Random.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/Timer.h"

#include "GUI/GUIButton.h"
#include "GUI/UI/NPCTopics.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UIStatusBar.h"

#include "Utility/Segment.h"
#include "Utility/String/Format.h"

/**
 * What a person remembers about the party. Kept in the low bits of `NPCData::flags`, next to `NPC_HIRED`.
 */
enum class Mm6NpcState {
    MM6_NPC_NEVER_MET = 0,
    MM6_NPC_MET = 1,
    MM6_NPC_BEGGED = 2,
    MM6_NPC_BRIBED = 3,
    MM6_NPC_THREATENED = 4
};
using enum Mm6NpcState;

static constexpr int EVENT_PILGRIMAGE = 41;
static constexpr int EVENT_LOST_ITEMS = 45;
static constexpr int EVENT_FIRST_TEACHER = 200;
static constexpr int EVENT_LAST_TEACHER = 259;
static constexpr int EVENT_FIRST_GUILD = 381;
static constexpr int EVENT_LAST_GUILD = 397;
static constexpr int EVENT_BOUNTY = 399;
static constexpr int EVENT_ARENA = 400;

static constexpr int MONTHS_SINCE_START = 12 * 1165; // Months until the year MM6 starts in.

/**
 * An offer that costs gold.
 */
struct Mm6Offer {
    std::string text; // What the option says, the reason if the offer can't be taken.
    bool isAvailable = false;
    int price = 0;
};

static int openOfferEvent = 0; // Teacher or guild whose offer is shown.
static bool isHireOfferOpen = false;
static bool isBenefitShown = false;
static bool isArenaChoiceOpen = false;
static bool isPersuaded = false; // Begging, a bribe or a threat has just worked.

/**
 * @param profession                    Profession of a hired person.
 * @return                              What the person can do once a day, empty if there is nothing to ask for.
 */
static std::string abilityString(NpcProfession profession) {
    switch (profession) {
    case NPC_PROFESSION_HEALER:
    case NPC_PROFESSION_EXPERT_HEALER:
    case NPC_PROFESSION_MASTER_HEALER:
        return pNPCTopics[401].pTopic;
    case NPC_PROFESSION_COOK:
    case NPC_PROFESSION_CHEF:
        return pNPCTopics[402].pTopic;
    case NPC_PROFESSION_WIND_MASTER:
        return pNPCTopics[403].pTopic;
    case NPC_PROFESSION_WATER_MASTER:
        return pNPCTopics[404].pTopic;
    case NPC_PROFESSION_GATE_MASTER:
        return pNPCTopics[405].pTopic;
    case NPC_PROFESSION_CHAPLAIN:
        return pNPCTopics[406].pTopic;
    case NPC_PROFESSION_PIPER:
        return pNPCTopics[407].pTopic;
    default:
        return {};
    }
}

static const std::string &npcTopic(int id) {
    return pNPCTopics[id].pTopic;
}

static const std::string &npcText(int id) {
    return pNPCTopics[id - 1].pText;
}

static Mm6NpcState npcState(const NPCData *npc) {
    return static_cast<Mm6NpcState>(std::to_underlying(npc->flags & ~NPC_HIRED));
}

static void setNpcState(NPCData *npc, Mm6NpcState state) {
    npc->flags = (npc->flags & NPC_HIRED) | NpcFlags(std::to_underlying(state));
}

static Character *speaker() {
    return pParty->hasActiveCharacter() ? &pParty->activeCharacter() : nullptr;
}

static void react(SpeechId speech) {
    if (Character *character = speaker())
        character->playReaction(speech);
}

static std::string npcSays(const std::string &text, NPCData *npc) {
    return BuildDialogueString(text, pParty->hasActiveCharacter() ? pParty->activeCharacterIndex() : 0, npc);
}

static const std::string &npcPhrase(const NPCData *npc, Mm6Phrase phrase) {
    Mm6Personality personality = npc->profession == NPC_PROFESSION_NONE ? MM6_PERSONALITY_PEASANT : pNPCStats->pProfessions[npc->profession].personalityMm6;
    return pNPCStats->phrasesMm6[phrase][personality];
}

static int diplomacy() {
    Character *character = speaker();
    if (!character)
        return 0;

    CombinedSkillValue skill = character->getActualSkillValue(SKILL_DIPLOMACY);
    return skill.level() * (skill.mastery() >= MASTERY_MASTER ? 4 : skill.mastery() == MASTERY_EXPERT ? 3 : 2);
}

int mm6BribePrice() {
    return std::max(10, (100 - diplomacy()) * (pParty->numBribesMm6 + 1) / 2);
}

static bool isFameTooLow(const NPCData *npc) {
    return static_cast<int>(pParty->fame()) <= npc->fame;
}

/**
 * @param npc                           Person that the party talks to.
 * @return                              Whether the party is as good or as bad as the person wants it to be.
 */
static bool isReputationFine(const NPCData *npc) {
    int reputation = pParty->GetPartyReputation();
    return npc->rep == 0 || (npc->rep > 0 && reputation > npc->rep) || (npc->rep < 0 && reputation < npc->rep);
}

static std::string npcGreeting(NPCData *npc) {
    if (isFameTooLow(npc))
        return npcSays(npcPhrase(npc, MM6_PHRASE_FAME_TOO_LOW), npc);

    Mm6Phrase phrase = MM6_PHRASE_FIRST_GREETING;
    int reputation = pParty->GetPartyReputation();
    bool isFirstMeeting = npcState(npc) == MM6_NPC_NEVER_MET;
    if (npcState(npc) == MM6_NPC_BEGGED) {
        phrase = MM6_PHRASE_AFTER_BEGGING;
    } else if (npcState(npc) == MM6_NPC_BRIBED) {
        phrase = MM6_PHRASE_AFTER_BRIBE;
    } else if (npcState(npc) == MM6_NPC_THREATENED) {
        phrase = MM6_PHRASE_AFTER_THREAT;
    } else if (isReputationFine(npc)) {
        phrase = reputation <= -1000 && npc->rep < 0 ? MM6_PHRASE_NOTORIOUS_TO_EVIL :
            reputation >= 1000 && npc->rep > 0 ? MM6_PHRASE_SAINTLY_TO_GOOD :
            isFirstMeeting ? MM6_PHRASE_FIRST_GREETING : MM6_PHRASE_SECOND_GREETING;
    } else if (npc->rep > 0) {
        phrase = reputation <= -1000 ? MM6_PHRASE_NOTORIOUS_TO_GOOD :
            reputation <= 0 ? (isFirstMeeting ? MM6_PHRASE_BAD_TO_GOOD : MM6_PHRASE_BAD_TO_GOOD_AGAIN) :
            isFirstMeeting ? MM6_PHRASE_NOT_GOOD_ENOUGH : MM6_PHRASE_NOT_GOOD_ENOUGH_AGAIN;
    } else {
        phrase = reputation >= 1000 ? MM6_PHRASE_SAINTLY_TO_EVIL :
            reputation >= 0 ? (isFirstMeeting ? MM6_PHRASE_GOOD_TO_EVIL : MM6_PHRASE_GOOD_TO_EVIL_AGAIN) :
            isFirstMeeting ? MM6_PHRASE_NOT_BAD_ENOUGH : MM6_PHRASE_NOT_BAD_ENOUGH_AGAIN;
    }
    return npcSays(npcPhrase(npc, phrase), npc);
}

/**
 * Tries to talk a person round who doesn't like the party.
 *
 * @param option                        `DIALOGUE_MM6_BEG`, `DIALOGUE_MM6_THREATEN` or `DIALOGUE_MM6_BRIBE`.
 * @param npc                           Person that the party talks to.
 */
static void persuade(DialogueId option, NPCData *npc) {
    struct Attempt {
        Mm6Phrase permission;
        Mm6Phrase accepted;
        Mm6Phrase refused;
        SpeechId success;
        SpeechId failure;
        Mm6NpcState state;
        int reputationLoss;
    };
    static constexpr Attempt BEG = {MM6_PHRASE_CAN_BEG, MM6_PHRASE_BEGGING_ACCEPTED, MM6_PHRASE_BEGGING_REFUSED, SPEECH_BEG, SPEECH_BEG_FAIL, MM6_NPC_BEGGED, 10};
    static constexpr Attempt BRIBE = {MM6_PHRASE_CAN_BRIBE, MM6_PHRASE_BRIBE_ACCEPTED, MM6_PHRASE_BRIBE_REFUSED, SPEECH_BRIBE, SPEECH_BRIBE_FAIL, MM6_NPC_BRIBED, 20};
    static constexpr Attempt THREATEN = {MM6_PHRASE_CAN_THREATEN, MM6_PHRASE_THREAT_ACCEPTED, MM6_PHRASE_THREAT_REFUSED, SPEECH_THREAT, SPEECH_THREAT_FAIL, MM6_NPC_THREATENED, 50};
    const Attempt &attempt = option == DIALOGUE_MM6_BEG ? BEG : option == DIALOGUE_MM6_BRIBE ? BRIBE : THREATEN;

    if (npcPhrase(npc, attempt.permission) != "1") {
        current_npc_text = npcSays(npcPhrase(npc, attempt.refused), npc);
        react(attempt.failure);
        return;
    }

    if (option == DIALOGUE_MM6_BRIBE) {
        int price = mm6BribePrice();
        if (pParty->GetGold() < price) {
            engine->_statusBar->setEvent(LSTR_YOU_DONT_HAVE_ENOUGH_GOLD);
            react(SPEECH_NOT_ENOUGH_GOLD);
            return;
        }
        pParty->TakeGold(price);
        pParty->numBribesMm6++;
    }
    currentLocationInfo().reputation -= std::max(0, attempt.reputationLoss - diplomacy());
    setNpcState(npc, attempt.state);
    isPersuaded = true;
    current_npc_text = npcSays(npcPhrase(npc, attempt.accepted), npc);
    react(attempt.success);
}

static Skill teacherSkill(int eventId) {
    int skill = (eventId - EVENT_FIRST_TEACHER) / 2;
    if (skill >= std::to_underlying(SKILL_THIEVERY))
        skill++; // Nobody teaches it.
    return skill > std::to_underlying(SKILL_TRAP_DISARM) ? SKILL_LEARNING : static_cast<Skill>(skill);
}

static Mastery teacherMastery(int eventId) {
    return eventId % 2 ? MASTERY_MASTER : MASTERY_EXPERT;
}

/**
 * @param character                     Character that wants to learn.
 * @param promoted                      The first promotion of a class.
 * @param firstAward                    Award for the first promotion. Characters of other classes get it too.
 * @param secondAward                   Same for the second promotion.
 * @return                              Whether the character has any of the promotions.
 */
static bool isPromoted(const Character &character, Class promoted, int firstAward, int secondAward) {
    return character.classType == promoted || std::to_underlying(character.classType) == std::to_underlying(promoted) + 1 ||
        character._achievedAwardsBits[static_cast<AwardId>(firstAward)] || character._achievedAwardsBits[static_cast<AwardId>(secondAward)];
}

static bool isPromotedTwice(const Character &character, Class promoted, int award) {
    return character.classType == promoted || character._achievedAwardsBits[static_cast<AwardId>(award)];
}

/**
 * @param character                     Character that wants to become a master.
 * @param skill                         Skill to learn.
 * @param[out] price                    What the teacher asks for.
 * @return                              Whether the teacher accepts the character. The rules are from MM6.exe 0x496C90.
 */
static bool canBecomeMaster(Character &character, Skill skill, int *price) {
    int level = character.getSkillValue(skill).level();
    switch (skill) {
    case SKILL_STAFF:
        *price = 5000;
        return level >= 8;
    case SKILL_SWORD:
        *price = 0;
        return level >= 8 && isPromoted(character, CLASS_CAVALIER, 17, 19);
    case SKILL_DAGGER:
        *price = 5000;
        return level >= 8 && character.GetActualSpeed() >= 40;
    case SKILL_AXE:
        *price = 0;
        return true;
    case SKILL_SPEAR:
        *price = 5000;
        return level >= 8 && isPromoted(character, CLASS_CAVALIER, 17, 19);
    case SKILL_BOW:
        *price = 0;
        return level >= 8 && isPromoted(character, CLASS_WARRIOR_MAGE, 29, 31);
    case SKILL_MACE:
        *price = 5000;
        return level >= 8 && character.GetActualMight() >= 40;
    case SKILL_BLASTER:
        *price = 5000;
        return std::ranges::any_of(character.inventory.entries(), [](const InventoryEntry &entry) {
            return pItemTable->items[entry->itemId].skill == SKILL_BLASTER;
        });
    case SKILL_SHIELD:
        *price = 5000;
        return level >= 10;
    case SKILL_LEATHER:
        *price = 3000;
        return level >= 10;
    case SKILL_CHAIN:
        *price = 0;
        return level >= 10 && isPromoted(character, CLASS_CRUSADER, 9, 11);
    case SKILL_PLATE:
        *price = 0;
        return isPromotedTwice(character, CLASS_HERO, 11);
    case SKILL_FIRE:
    case SKILL_WATER:
    case SKILL_EARTH:
    case SKILL_MIND:
    case SKILL_BODY:
        *price = 4000;
        return level >= 12;
    case SKILL_AIR:
        *price = 4000;
        return isPromotedTwice(character, CLASS_ARCHAMGE, 15);
    case SKILL_SPIRIT:
        *price = 0;
        return isPromotedTwice(character, CLASS_PRIEST_OF_SUN, 23);
    case SKILL_LIGHT:
        *price = 0;
        return pParty->GetPartyReputation() >= 1000;
    case SKILL_DARK:
        *price = 0;
        return pParty->GetPartyReputation() <= -1000;
    case SKILL_ITEM_ID:
        *price = 2500;
        return level >= 7 && character.GetActualIntelligence() >= 30;
    case SKILL_MERCHANT:
        *price = 4000;
        return level >= 7 && character.GetActualPersonality() >= 30;
    case SKILL_REPAIR:
    case SKILL_TRAP_DISARM:
        *price = 2500;
        return level >= 7 && character.GetActualAccuracy() >= 30;
    case SKILL_BODYBUILDING:
        *price = 2500;
        return level >= 7 && character.GetActualEndurance() >= 30;
    case SKILL_MEDITATION:
        *price = 2500;
        return level >= 7 && character.GetActualPersonality() >= 30;
    case SKILL_PERCEPTION:
        *price = 2500;
        return level >= 7 && character.GetActualLuck() >= 30;
    case SKILL_DIPLOMACY:
        *price = 2500;
        return pParty->fame() >= 200;
    case SKILL_LEARNING:
        *price = 5000;
        return level >= 7 && character.GetActualIntelligence() >= 30;
    default:
        assert(false);
        return false;
    }
}

static int expertPrice(Skill skill) {
    if (skill >= SKILL_LEATHER && skill <= SKILL_BODY)
        return 1000;
    if (skill == SKILL_ITEM_ID || (skill >= SKILL_REPAIR && skill <= SKILL_DIPLOMACY) || skill == SKILL_TRAP_DISARM)
        return 500;
    return 2000;
}

static Mm6Offer teacherOffer(int eventId) {
    Character *character = speaker();
    if (!character || !character->CanAct())
        return {npcText(264)};

    Skill skill = teacherSkill(eventId);
    Mastery mastery = teacherMastery(eventId);
    CombinedSkillValue current = character->getSkillValue(skill);
    if (!current)
        return {npcText(262)};
    if (current.mastery() >= mastery)
        return {npcText(mastery == MASTERY_MASTER ? 266 : 265)};
    if (mastery == MASTERY_MASTER && current.mastery() < MASTERY_EXPERT)
        return {npcText(263)};

    int price = expertPrice(skill);
    if (mastery == MASTERY_MASTER ? !canBecomeMaster(*character, skill, &price) : current.level() < 4)
        return {npcText(261)};
    if (pParty->GetGold() < price)
        return {npcText(260)};
    return {localization->format(LSTR_BECOME_S_IN_S_FOR_LU_GOLD, localization->str(mastery == MASTERY_MASTER ? LSTR_MASTER : LSTR_EXPERT),
                                 localization->skillName(skill), price), true, price};
}

static AwardId guildAward(int eventId) {
    return static_cast<AwardId>(eventId - EVENT_FIRST_GUILD + 64);
}

static Mm6Offer guildOffer(int eventId) {
    static constexpr std::array<int, 17> PRICES = {100, 100, 25, 50, 50, 25, 50, 50, 50, 50, 50, 50, 50, 50, 50, 1000, 1000};
    int guild = eventId - EVENT_FIRST_GUILD;

    Character *character = speaker();
    if (!character || !character->CanAct())
        return {npcText(264)};
    if (character->_achievedAwardsBits[guildAward(eventId)])
        return {npcText(137)};
    if (pParty->GetGold() < PRICES[guild])
        return {npcText(260)};
    return {npcText(155 + guild), true, PRICES[guild]};
}

static bool isTeacher(int eventId) {
    return eventId >= EVENT_FIRST_TEACHER && eventId <= EVENT_LAST_TEACHER;
}

static bool isGuild(int eventId) {
    return eventId >= EVENT_FIRST_GUILD && eventId <= EVENT_LAST_GUILD;
}

/**
 * Sends the party to the shrine of the month, once a month.
 */
static void askForPilgrimage() {
    static constexpr std::array<LstrId, 12> SHRINES = { // By month, resistances from August on.
        LSTR_MIGHT, LSTR_INTELLECT, LSTR_PERSONALITY, LSTR_ENDURANCE, LSTR_ACCURACY, LSTR_SPEED, LSTR_LUCK,
        LSTR_FIRE, LSTR_ELECTRICITY, LSTR_COLD, LSTR_POISON, LSTR_MAGIC};
    static constexpr QuestBit QBIT_PILGRIMAGE = static_cast<QuestBit>(205);
    static constexpr QuestBit QBIT_PILGRIMAGE_DONE = static_cast<QuestBit>(206);

    int month = 12 * pParty->uCurrentYear + pParty->uCurrentMonth - MONTHS_SINCE_START;
    if (pParty->nextPilgrimageMonthMm6 <= month) {
        pParty->nextPilgrimageMonthMm6 = month + 1;
        pParty->_questBits.reset(QBIT_PILGRIMAGE);
        pParty->_questBits.reset(QBIT_PILGRIMAGE_DONE);
    }

    if (pParty->_questBits[QBIT_PILGRIMAGE_DONE]) {
        current_npc_text = npcText(55);
    } else {
        const std::string &shrine = localization->str(SHRINES[pParty->uCurrentMonth]);
        current_npc_text = fmt::sprintf(npcText(54), localization->monthName(pParty->uCurrentMonth), shrine, shrine); // NOLINT: not std::sprintf.
    }
}

/**
 * Gives back a quest item that the party has lost.
 */
static void askForLostItem() {
    struct QuestItem {
        int questBit; // Set while the party should have the item.
        int itemId;
    };
    static constexpr std::array<QuestItem, 25> QUEST_ITEMS = {{ // From MM6.exe 0x4C3DAC.
        {181, 505}, {182, 499}, {183, 433}, {184, 506}, {185, 455}, {186, 457}, {187, 508}, {188, 434}, {189, 486},
        {190, 502}, {191, 550}, {192, 551}, {193, 552}, {194, 553}, {195, 456}, {196, 446}, {197, 461}, {198, 544},
        {199, 487}, {229, 538}, {230, 542}, {231, 537}, {232, 539}, {233, 541}, {234, 540}
    }};
    static constexpr QuestItem CUBE = {177, 544}; // Not needed any more once quest bit 237 is set.

    auto isLost = [](const QuestItem &item) {
        ItemId itemId = static_cast<ItemId>(item.itemId);
        return pParty->_questBits[static_cast<QuestBit>(item.questBit)] && pParty->pPickedItem.itemId != itemId &&
            std::ranges::none_of(pParty->pCharacters, [&](Character &character) { return character.inventory.find(itemId) || character.wearsItem(itemId); });
    };

    const QuestItem *lost = nullptr;
    if (isLost(CUBE) && !pParty->_questBits[static_cast<QuestBit>(237)]) {
        lost = &CUBE;
    } else if (auto pos = std::ranges::find_if(QUEST_ITEMS, isLost); pos != QUEST_ITEMS.end()) {
        lost = &*pos;
    }

    if (!lost) {
        current_npc_text = npcText(175);
        return;
    }
    Item item;
    item.itemId = static_cast<ItemId>(lost->itemId);
    item.flags = ITEM_IDENTIFIED;
    current_npc_text = fmt::sprintf(npcText(176), pItemTable->items[item.itemId].name); // NOLINT: not std::sprintf.
    pParty->setHoldingItem(item);
}

static HouseId townHallSlot(HouseId townHall) {
    return static_cast<HouseId>(std::to_underlying(HOUSE_FIRST_TOWN_HALL) + std::to_underlying(townHall) - 89);
}

static MonsterId randomBounty() {
    static constexpr std::array<Segment<int>, 5> EXCLUDED = {{{88, 90}, {103, 105}, {121, 126}, {133, 135}, {148, 150}}};

    int id;
    do {
        id = grng->randomInSegment(1, 171);
    } while (std::ranges::any_of(EXCLUDED, [&](Segment<int> range) { return range.contains(id); }));
    return static_cast<MonsterId>(id);
}

/**
 * Names the monster of the month, or pays for it once it's dead.
 */
static void askForBounty() {
    HouseId slot = townHallSlot(window_SpeakInHouse->houseId());
    MonsterId &monster = pParty->monster_id_for_hunting[slot];
    bool &isKilled = pParty->monster_for_hunting_killed[slot];
    if (pParty->PartyTimes.bountyHuntNextGenTime[slot] < pParty->GetPlayingTime()) {
        pParty->PartyTimes.bountyHuntNextGenTime[slot] = Time::fromMonths(pParty->GetPlayingTime().toMonths() + 1);
        monster = randomBounty();
        isKilled = false;
    }

    if (monster == MONSTER_INVALID) {
        current_npc_text = npcText(370);
        return;
    }

    const MonsterInfo &info = pMonsterStats->infos[monster];
    std::string name = fmt::format("{::}{}{::}", colorTable.PaleCanary.tag(), info.name, colorTable.White.tag());
    current_npc_text = fmt::sprintf(npcText(isKilled ? 369 : 368), name, 100 * info.level); // NOLINT: not std::sprintf.
    if (!isKilled)
        return;

    pParty->partyFindsGold(100 * info.level, GOLD_RECEIVE_SHARE);
    for (Character &character : pParty->pCharacters)
        character._achievedAwardsBits.set(static_cast<AwardId>(81));
    currentLocationInfo().reputation += info.level;
    pParty->uNumBountiesCollected++;
    monster = MONSTER_INVALID;
    isKilled = false;
}

static void talkToArenaMaster() {
    switch (arenaMainDialogue()) {
    case DIALOGUE_ARENA_WELCOME:
        isArenaChoiceOpen = true;
        current_npc_text = localization->str(LSTR_WELCOME_TO_THE_ARENA_OF_LIFE_AND_DEATH);
        break;
    case DIALOGUE_ARENA_REWARD:
        current_npc_text = localization->format(LSTR_CONGRATULATIONS_ON_YOUR_WIN_HERES_YOUR, gold_transaction_amount);
        break;
    case DIALOGUE_ARENA_ALREADY_WON:
        current_npc_text = localization->str(LSTR_YOU_ALREADY_WON_THIS_TRIP_TO_THE_ARENA);
        break;
    default:
        current_npc_text = localization->str(LSTR_GET_BACK_IN_THERE_YOU_WIMPS);
        break;
    }
}

static void selectEvent(int eventId) {
    if (isTeacher(eventId)) {
        openOfferEvent = eventId;
        current_npc_text = npcText(eventId);
    } else if (isGuild(eventId)) {
        openOfferEvent = eventId;
        current_npc_text = npcText(138 + eventId - EVENT_FIRST_GUILD);
    } else if (eventId == EVENT_PILGRIMAGE) {
        askForPilgrimage();
    } else if (eventId == EVENT_LOST_ITEMS) {
        askForLostItem();
    } else if (eventId == EVENT_BOUNTY) {
        askForBounty();
    } else if (eventId == EVENT_ARENA) {
        talkToArenaMaster();
    } else {
        current_npc_text.clear();
        runEvent(EvtContext(EVT_SOURCE_GLOBAL, eventId));
    }
}

static void closeOffer() {
    openOfferEvent = 0;
    isHireOfferOpen = false;
    isBenefitShown = false;
    isArenaChoiceOpen = false;
}

static void takeOffer(NPCData *npc) {
    int eventId = openOfferEvent;
    Mm6Offer offer = isTeacher(eventId) ? teacherOffer(eventId) : guildOffer(eventId);
    if (!offer.isAvailable)
        return;

    pParty->TakeGold(offer.price);
    if (isTeacher(eventId)) {
        Character &character = pParty->activeCharacter();
        Skill skill = teacherSkill(eventId);
        character.setSkillValue(skill, CombinedSkillValue(character.getSkillValue(skill).level(), teacherMastery(eventId)));
        character.playReaction(SPEECH_SKILL_MASTERY_INC);
    } else {
        for (Character &character : pParty->pCharacters)
            character._achievedAwardsBits.set(guildAward(eventId));
        npc->dialogue_3_evt_id = 0;
        react(SPEECH_JOINED_GUILD);
    }
    closeOffer();
    current_npc_text.clear();
}

void resetMm6Conversation() {
    closeOffer();
    isPersuaded = false;
}

bool isMm6OfferOpen() {
    return openOfferEvent || isHireOfferOpen || isArenaChoiceOpen;
}

std::vector<DialogueId> mm6DialogueOptions(NPCData *npc, bool isStranger) {
    if (openOfferEvent)
        return {isTeacher(openOfferEvent) ? DIALOGUE_MASTERY_TEACHER_LEARN : DIALOGUE_MAGIC_GUILD_JOIN};
    if (isHireOfferOpen) {
        if (pNPCStats->pProfessions[npc->profession].pBenefits.empty())
            return {DIALOGUE_HIRE_FIRE};
        return {DIALOGUE_PROFESSION_DETAILS, DIALOGUE_HIRE_FIRE};
    }
    if (isArenaChoiceOpen)
        return {DIALOGUE_ARENA_SELECT_PAGE, DIALOGUE_ARENA_SELECT_SQUIRE, DIALOGUE_ARENA_SELECT_KNIGHT, DIALOGUE_ARENA_SELECT_LORD};

    if (isStranger && !npc->Hired()) {
        if (isFameTooLow(npc))
            return {};
        Mm6NpcState state = npcState(npc);
        bool isUnwilling = state == MM6_NPC_BEGGED || state == MM6_NPC_BRIBED || (state != MM6_NPC_THREATENED && !isReputationFine(npc));
        if (isUnwilling && !isPersuaded)
            return {DIALOGUE_MM6_BEG, DIALOGUE_MM6_THREATEN, DIALOGUE_MM6_BRIBE};
    }

    std::vector<DialogueId> result;
    if (npc->profession != NPC_PROFESSION_NONE)
        result.push_back(DIALOGUE_12);
    if (npc->canJoin)
        result.push_back(DIALOGUE_13_hiring_related);
    if (npc->field_24)
        result.push_back(DIALOGUE_14);
    if (npc->dialogue_1_evt_id)
        result.push_back(DIALOGUE_SCRIPTED_LINE_1);
    if (npc->dialogue_2_evt_id)
        result.push_back(DIALOGUE_SCRIPTED_LINE_2);
    if (npc->dialogue_3_evt_id)
        result.push_back(DIALOGUE_SCRIPTED_LINE_3);
    if (npc->Hired() && !npc->hasUsedAbility && !abilityString(npc->profession).empty())
        result.push_back(DIALOGUE_USE_HIRED_NPC_ABILITY);
    return result;
}

std::string mm6DialogueOptionString(DialogueId option, NPCData *npc) {
    switch (option) {
    case DIALOGUE_12:
        return pNPCStats->pProfessions[npc->profession].dailyTopicsMm6[pParty->uCurrentDayOfMonth % 7].pTopic;
    case DIALOGUE_14:
        return pNPCStats->newsMm6[npc->newsTopic].topic;
    case DIALOGUE_SCRIPTED_LINE_1:
        return npcTopic(npc->dialogue_1_evt_id);
    case DIALOGUE_SCRIPTED_LINE_2:
        return npcTopic(npc->dialogue_2_evt_id);
    case DIALOGUE_SCRIPTED_LINE_3:
        return npcTopic(npc->dialogue_3_evt_id);
    case DIALOGUE_MM6_BEG:
        return localization->str(LSTR_BEG_MM6);
    case DIALOGUE_MM6_THREATEN:
        return localization->str(LSTR_THREAT_MM6);
    case DIALOGUE_MM6_BRIBE:
        return fmt::format("{} {} {}", localization->str(LSTR_BRIBE_MM6), mm6BribePrice(), localization->str(LSTR_GOLD));
    case DIALOGUE_USE_HIRED_NPC_ABILITY:
        return abilityString(npc->profession);
    case DIALOGUE_MASTERY_TEACHER_LEARN:
        return teacherOffer(openOfferEvent).text;
    case DIALOGUE_MAGIC_GUILD_JOIN:
        return guildOffer(openOfferEvent).text;
    default:
        return npcDialogueOptionString(option, npc);
    }
}

void selectMm6DialogueOption(DialogueId option, NPCData *npc) {
    if (npcState(npc) == MM6_NPC_NEVER_MET)
        setNpcState(npc, MM6_NPC_MET);

    const NPCProfession &profession = pNPCStats->pProfessions[std::max(npc->profession, NPC_PROFESSION_FIRST)];
    switch (option) {
    case DIALOGUE_12:
        current_npc_text = profession.dailyTopicsMm6[pParty->uCurrentDayOfMonth % 7].pText;
        break;
    case DIALOGUE_13_hiring_related:
        if (npc->Hired()) {
            selectSpecialNPCTopicSelection(DIALOGUE_HIRE_FIRE, npc);
        } else {
            isHireOfferOpen = true;
            current_npc_text = npcSays(profession.pJoinText, npc);
        }
        break;
    case DIALOGUE_14:
        current_npc_text = pNPCStats->newsMm6[npc->newsTopic].text;
        break;
    case DIALOGUE_SCRIPTED_LINE_1:
        selectEvent(npc->dialogue_1_evt_id);
        break;
    case DIALOGUE_SCRIPTED_LINE_2:
        selectEvent(npc->dialogue_2_evt_id);
        break;
    case DIALOGUE_SCRIPTED_LINE_3:
        selectEvent(npc->dialogue_3_evt_id);
        break;
    case DIALOGUE_MM6_BEG:
    case DIALOGUE_MM6_THREATEN:
    case DIALOGUE_MM6_BRIBE:
        persuade(option, npc);
        break;
    case DIALOGUE_PROFESSION_DETAILS:
        isBenefitShown = !isBenefitShown;
        current_npc_text = npcSays(isBenefitShown ? profession.pBenefits : profession.pJoinText, npc);
        break;
    case DIALOGUE_HIRE_FIRE:
    case DIALOGUE_USE_HIRED_NPC_ABILITY:
        selectSpecialNPCTopicSelection(option, npc);
        break;
    case DIALOGUE_MASTERY_TEACHER_LEARN:
    case DIALOGUE_MAGIC_GUILD_JOIN:
        takeOffer(npc);
        break;
    case DIALOGUE_ARENA_SELECT_PAGE:
    case DIALOGUE_ARENA_SELECT_SQUIRE:
    case DIALOGUE_ARENA_SELECT_KNIGHT:
    case DIALOGUE_ARENA_SELECT_LORD:
        prepareArenaFight(arenaLevelForDialogue(option));
        break;
    default:
        assert(false);
        break;
    }
}

void drawMm6DialogueOptions(NPCData *npc) {
    std::vector<std::string> texts;
    for (int i = 0; i < pDialogueWindow->pNumPresenceButton; i++)
        texts.push_back(mm6DialogueOptionString(static_cast<DialogueId>(pDialogueWindow->GetControl(pDialogueWindow->pStartingPosActiveItem + i)->msg_param), npc));
    GUIWindow_House::drawOptions(texts, colorTable.PaleCanary);
}

GUIWindow_Mm6Dialogue::GUIWindow_Mm6Dialogue(int npcId, Actor *actor)
    : GUIWindow(WINDOW_DIALOGUE, {0, 0}, render->GetRenderDimensions()), _npc(getNPCData(npcId)), _actor(actor) {
    gameTimer->setPaused(true);
    current_screen_type = SCREEN_NPC_DIALOGUE;
    _isStranger = npcId >= 5000;
    _background = assets->getIcon("evpan019");
    _portrait = assets->getIcon(fmt::format("npc{:03}", _npc->portraitId));

    pNPCStats->dword_AE336C_LastMispronouncedNameFirstLetter = -1;
    if (_npc->field_24 && !_npc->newsTopic)
        _npc->newsTopic = pNPCStats->randomNewsMm6(engine->_mm6MapId);
    resetMm6Conversation();
    if (_npc->Hired()) {
        current_npc_text.clear();
    } else {
        current_npc_text = npcGreeting(_npc);
        react(pParty->GetPartyReputation() < 0 ? SPEECH_GOOD_EVENING : SPEECH_GOOD_DAY); // MM6 picks the greeting by reputation.
    }
    createOptions();
}

GUIWindow_Mm6Dialogue::~GUIWindow_Mm6Dialogue() {
    current_npc_text.clear();
    if (current_screen_type == SCREEN_NPC_DIALOGUE) {
        current_screen_type = SCREEN_GAME;
        gameTimer->setPaused(false);
    }
}

void GUIWindow_Mm6Dialogue::createOptions() {
    DeleteButtons();
    pBtn_ExitCancel = CreateButton("NpcDialogue_Exit", {526, 313}, {75, 33}, BUTTON_TYPE_NORMAL, 0, UIMSG_Escape, 0, INPUT_ACTION_INVALID,
                                   localization->str(LSTR_END_CONVERSATION), {ui_exit_cancel_button_background});
    std::vector<DialogueId> options = mm6DialogueOptions(_npc, _isStranger);
    for (int i = 0; i < options.size(); i++)
        CreateButton(fmt::format("NpcDialogue_Option{}", i), {480, 160 + 30 * i}, {140, 30}, BUTTON_TYPE_NORMAL, 0, UIMSG_SelectNPCDialogueOption, std::to_underlying(options[i]));
    setKeyboardControlGroup(options.size(), false, 0, 1);
    CreateCharacterButtons();
}

void GUIWindow_Mm6Dialogue::selectOption(DialogueId option) {
    selectMm6DialogueOption(option, _npc);
    if (option == DIALOGUE_HIRE_FIRE && _npc->Hired() && _actor)
        _actor->aiState = Removed;
    createOptions();
}

void GUIWindow_Mm6Dialogue::Update() {
    render->DrawQuad2D(_background, {481, 0});
    render->DrawQuad2D(ui_exit_cancel_button_background, {526, 313});
    render->DrawQuad2D(_portrait, {525, 34});

    Recti window = frameRect;
    window.w -= 10;
    DrawTitleText(assets->pFontCreate.get(), 483, 110, colorTable.EasternBlue, NameAndTitle(_npc), 3, window);
    if (isFameTooLow(_npc) && !_npc->Hired()) {
        DrawTitleText(assets->pFontCreate.get(), 483, 150, colorTable.White, current_npc_text, 3, window);
        return;
    }
    drawMm6DialogueOptions(_npc);
    DrawDialoguePanel(current_npc_text);
}
