#pragma once

#include <string>
#include <array>
#include <vector>

#include "Engine/Data/HouseEnums.h"
#include "Engine/Objects/NPCEnums.h"
#include "Engine/Objects/CharacterEnums.h"
#include "Engine/Objects/MonsterEnums.h"
#include "Engine/MapEnums.h"

#include "Core/Time/Duration.h"

#include "Utility/IndexedArray.h"
#include "Utility/Flags.h"

class Blob;
class ResourceManager;

// TODO(Nik-RE-dev): It seems that two greet flags are used purely because it's modification is performed
//                   before greeting string is constructed. It is also ensures that NPC in multi-NPC houses
//                   always greet you with first line until you leave the house.
//                   Ideally there should be only one flag.
enum class NpcFlag : uint32_t {
    NPC_GREETED_FIRST = 0x01, // NPC has been greeted first time
    NPC_GREETED_SECOND = 0x02, // NPC has been greeted second time
    NPC_HIRED = 0x80 // NPC is hired
};
using enum NpcFlag;
MM_DECLARE_FLAGS(NpcFlags, NpcFlag)
MM_DECLARE_OPERATORS_FOR_FLAGS(NpcFlags)

struct NPCTopic {
    std::string pTopic;
    std::string pText;
};

struct NPCData {
    inline bool Hired() { return flags & NPC_HIRED; }

    std::string name; // Actual NPC name as displayed in-game.
    unsigned int portraitId = 0; // Portrait texture is "npcXXX" in icons.lod.
    NpcFlags flags = 0;
    int fame = 0; // Fame requirement for NPC to talk to the party, unused.
    int rep = 0; // NPC's reputation, is it even used in the game?
    HouseId house = HOUSE_INVALID; // House where this NPC is in.
    NpcProfession profession = NPC_PROFESSION_NONE;
    int greetingIndex = 0; // Index into "npcgreet.txt" for this NPC's greeting.
    bool canJoin = false;
    int field_24 = 0; // In MM6, whether the person tells news.
    unsigned int dialogue_1_evt_id = 0; // dialogue options that are defined by script
    unsigned int dialogue_2_evt_id = 0; // = 0  == unused
    unsigned int dialogue_3_evt_id = 0; // can also be idx in pNPCTopics
    unsigned int dialogue_4_evt_id = 0; // and absolutely crazy stuff when it's in party hierlings (npc2)
    unsigned int dialogue_5_evt_id = 0;
    unsigned int dialogue_6_evt_id = 0;
    Sex sex = SEX_MALE;
    int hasUsedAbility = 0;
    int newsTopic = 0;
};

/**
 * How a person of MM6 behaves when the party talks to them. Columns of "npcbtb.txt".
 */
enum class Mm6Personality {
    MM6_PERSONALITY_PEASANT = 0,
    MM6_PERSONALITY_MONSTER = 1,
    MM6_PERSONALITY_THIEF = 2,
    MM6_PERSONALITY_MERCHANT = 3,
    MM6_PERSONALITY_SORCERER = 4,
    MM6_PERSONALITY_SCHOLAR = 5,
    MM6_PERSONALITY_ADVENTURER = 6,
    MM6_PERSONALITY_PRIEST = 7,
    MM6_PERSONALITY_OFFICIAL = 8,
    MM6_PERSONALITY_GUARD = 9,
    MM6_PERSONALITY_FANATIC = 10,
    MM6_PERSONALITY_PALADIN = 11,
    MM6_PERSONALITY_NOBLE = 12,

    MM6_PERSONALITY_FIRST = MM6_PERSONALITY_PEASANT,
    MM6_PERSONALITY_LAST = MM6_PERSONALITY_NOBLE
};
using enum Mm6Personality;

/**
 * Rows of MM6's "npcbtb.txt". The first three say whether a personality lets the party get away with it, the others are
 * what it says.
 */
enum class Mm6Phrase {
    MM6_PHRASE_CAN_BEG = 0,
    MM6_PHRASE_CAN_BRIBE = 1,
    MM6_PHRASE_CAN_THREATEN = 2,
    MM6_PHRASE_FIRST_GREETING = 3,
    MM6_PHRASE_SECOND_GREETING = 4,
    MM6_PHRASE_AFTER_BEGGING = 5,
    MM6_PHRASE_AFTER_BRIBE = 6,
    MM6_PHRASE_AFTER_THREAT = 7,
    MM6_PHRASE_FAME_TOO_LOW = 8,
    MM6_PHRASE_NOTORIOUS_TO_GOOD = 9,
    MM6_PHRASE_NOTORIOUS_TO_EVIL = 10,
    MM6_PHRASE_SAINTLY_TO_GOOD = 11,
    MM6_PHRASE_SAINTLY_TO_EVIL = 12,
    MM6_PHRASE_BAD_TO_GOOD = 13,
    MM6_PHRASE_GOOD_TO_EVIL = 14,
    MM6_PHRASE_NOT_GOOD_ENOUGH = 15,
    MM6_PHRASE_NOT_BAD_ENOUGH = 16,
    MM6_PHRASE_BAD_TO_GOOD_AGAIN = 17, // This and the next three are for the second meeting.
    MM6_PHRASE_GOOD_TO_EVIL_AGAIN = 18,
    MM6_PHRASE_NOT_GOOD_ENOUGH_AGAIN = 19,
    MM6_PHRASE_NOT_BAD_ENOUGH_AGAIN = 20,
    MM6_PHRASE_BEGGING_ACCEPTED = 21,
    MM6_PHRASE_BEGGING_REFUSED = 22,
    MM6_PHRASE_BRIBE_ACCEPTED = 23,
    MM6_PHRASE_BRIBE_REFUSED = 24,
    MM6_PHRASE_THREAT_ACCEPTED = 25,
    MM6_PHRASE_THREAT_REFUSED = 26,

    MM6_PHRASE_FIRST = MM6_PHRASE_CAN_BEG,
    MM6_PHRASE_LAST = MM6_PHRASE_THREAT_REFUSED
};
using enum Mm6Phrase;

struct NPCSacrificeStatus {
    bool inProgress = false; // Dark sacrifice is in progress for this hired NPC?
    Duration elapsedTime; // Time elapsed since the spell was cast.
    Duration endTime; // Total time of the animation - NPC will be removed once this time is reached.
};

struct NPCProfession {
    unsigned int uHirePrice{};
    std::string pBenefits{};
    std::string pActionText{};
    std::string pJoinText{};
    std::string pDismissText{};
    int chanceMm6 = 0; // Weight of the profession among the people in the streets of MM6.
    Mm6Personality personalityMm6 = MM6_PERSONALITY_PEASANT;
    std::array<NPCTopic, 7> dailyTopicsMm6; // What people of the profession talk about in MM6, from Sunday.
};

struct NPCProfessionChance {
    IndexedArray<int, NPC_PROFESSION_FIRST, NPC_PROFESSION_LAST> chanceByProfession = {{}};
    int total = 0;
};

struct NPCGreeting {
    std::string pGreeting1; // at first meet
    std::string pGreeting2; // at latest meets
};

/**
 * A row of MM6's "npcnews.txt".
 */
struct NPCNews {
    int area = 0; // Outdoor map that the news is told on, `MapId` + 25. 1 for news that are told elsewhere.
    std::string topic;
    std::string text;
};

struct NPCStats {
    void Initialize(ResourceManager *resourceManager);
    void InitializeNPCNames(const Blob &npcNames);
    void InitializeNPCProfs(const Blob &npcProfs);
    void InitializeNPCText(const Blob &npcText, int headerLines = 1);
    void InitializeNPCTopics(const Blob &npcTopics, int headerLines = 1);
    void InitializeNPCDist(const Blob &npcDist);
    void InitializeNPCData(const Blob &npcData);
    void InitializeNPCDataMm6(const Blob &npcData);
    void InitializeNPCGreets(const Blob &npcGreets);
    void InitializeNPCGroups(const Blob &npcGroups);
    void InitializeNPCNews(const Blob &npcNews);
    void InitializeNPCNewsMm6(const Blob &npcNews);
    void InitializeNPCProfsMm6(const Blob &npcProfs, const Blob &dailyTopics);
    void InitializeNPCPhrasesMm6(const Blob &npcPhrases);

    /**
     * @param map                       Row in MM6's map table.
     * @return                          Index of random news of the map in `newsMm6`.
     */
    int randomNewsMm6(MapId map) const;

    /**
     * Makes up a person that walks around on a map of MM6.
     *
     * @param sex                       Sex of the person.
     * @return                          The person.
     */
    NPCData randomPersonMm6(Sex sex) const;

    void InitializeAdditionalNPCs(NPCData *pNPCDataBuff, MonsterId npc_uid,
                                  HouseId uLocation2D, MapId uMapId);
    /**
     * Returns a random NPC name of the given gender starting with the same letter as `firstLetter`. Backs the
     * `%13` placeholder in `BuildDialogueString` - NPC dialogue templates that address the player by a similar-
     * sounding (mispronounced) name, e.g. "O Ho! %13! Er, %13. I think. Whatever...".
     *
     * The picked name is cached until the next NPC dialogue opens or `firstLetter` changes, so every `%13` in a
     * template gives the same name.
     *
     * Note: `%13` is only used by MM6's `npcbtb.txt`. MM7 has no templates that invoke this function.
     *
     * @param firstLetter               First letter of the player's name (case-insensitive).
     * @param gender                    Player's gender. Determines which name pool to draw from.
     * @return                          A name from `pNPCNames[gender]` that starts with `firstLetter`, or any
     *                                  random name from that pool if no name with that letter exists.
     * @offset 0x00495366
     */
    const std::string &sub_495366_MispronounceName(char firstLetter, Sex gender);

    std::array<NPCData, 501> pOriginalNPCData; // NPC data as read from npcdata.txt.
    std::array<NPCData, 501> pNPCData; // NPC data used during the game.
    IndexedArray<std::vector<std::string>, SEX_FIRST, SEX_LAST> pNPCNames = {};
    IndexedArray<NPCProfession, NPC_PROFESSION_FIRST, NPC_PROFESSION_LAST_MM6> pProfessions = {};
    std::array<NPCData, 500> pAdditionalNPC = {{}};
    std::array<std::string, 52> pCatchPhrases{};
    std::vector<NPCNews> newsMm6; // 1-based.
    IndexedArray<IndexedArray<std::string, MM6_PERSONALITY_FIRST, MM6_PERSONALITY_LAST>, MM6_PHRASE_FIRST, MM6_PHRASE_LAST> phrasesMm6;
    std::array<std::string, 501> pNPCUnicNames{}; // NPC names from npcdata.txt, 1-based like the data above.
    IndexedArray<NPCProfessionChance, MAP_FIRST, MAP_LAST> pProfessionChance;
    int field_17884 = 0;
    int field_17888 = 0;
    std::array<NPCGreeting, 206> pNPCGreetings;
    std::array<uint16_t, 51> pOriginalGroups = {{}}; // NPC groups as read from npcgroup.txt.
    std::array<uint16_t, 51> pGroups = {{}}; // NPC groups used during the game.
    int uNewlNPCBufPos = 0;
    int uNumNewNPCs = 0;
    int field_17FC8 = 0;
    int uNumNPCProfessions = 0;

    static int dword_AE336C_LastMispronouncedNameFirstLetter;
    static int dword_AE3370_LastMispronouncedNameResult;
};

extern std::array<NPCTopic, 789> pNPCTopics;
extern NPCStats *pNPCStats;
