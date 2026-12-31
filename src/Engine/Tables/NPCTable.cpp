#include "NPCTable.h"

#include <algorithm>
#include <array>
#include <string>
#include <unordered_map>
#include <vector>

#include "Engine/MapEnumFunctions.h"
#include "Engine/Objects/NPC.h"
#include "Engine/Objects/MonsterEnumFunctions.h"
#include "Engine/Objects/NPCEnumFunctions.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Random/Random.h"

#include "Library/Logger/Logger.h"
#include "Library/Serialization/Serialization.h"

#include "Utility/Memory/Blob.h"
#include "Utility/String/Encoding.h"
#include "Utility/String/Split.h"
#include "Utility/String/Transformations.h"

std::array<NPCTopic, 789> pNPCTopics;
NPCStats *pNPCStats = nullptr;

int NPCStats::dword_AE336C_LastMispronouncedNameFirstLetter = -1;
int NPCStats::dword_AE3370_LastMispronouncedNameResult = -1;

//----- (00476977) --------------------------------------------------------
void NPCStats::InitializeNPCText(const Blob &npcText, int headerLines) {
    // npctext.txt table structure: index | text (localized) | dev notes | npc name (localized, not used).
    for (std::string_view line : split(npcText.str()).by("\r\n").drop(headerLines).skip("")) {
        std::array<std::string_view, 2> tokens = split(line).by('\t');
        int i = fromString<int>(tokens[0]) - 1; // File indices are 1-based, array is 0-based.
        pNPCTopics[i].pText = unquote(tokens[1]);
    }
}

void NPCStats::InitializeNPCTopics(const Blob &npcTopics, int headerLines) {
    // npctopic.txt table structure: index | topic (localized) | ??? (not used) | dev notes | text index (not used) |
    //                               npc name (not localized, not used) | npc index (not used).
    for (std::string_view line : split(npcTopics.str()).by("\r\n").drop(headerLines).skip("")) {
        std::array<std::string_view, 2> tokens = split(line).by('\t');
        int i = fromString<int>(tokens[0]);
        pNPCTopics[i].pTopic = unquote(tokens[1]);
    }
}

void NPCStats::InitializeNPCDist(const Blob &npcDist) {
    // npcdist.txt table structure: profession (localized, not used) | area profession chance values...
    for (auto [line, prof] : split(npcDist.str()).by("\r\n").drop(2).skip("").zip(allNpcProfessions()))
        for (auto [token, map] : split(line).by('\t').drop(1).zip(allMaps()))
            pProfessionChance[map].chanceByProfession[prof] = fromString<int>(token);

    for (MapId map : allMaps())
        for (NpcProfession prof : allNpcProfessions())
            pProfessionChance[map].total += pProfessionChance[map].chanceByProfession[prof];
}

//----- (00476CB5) --------------------------------------------------------
void NPCStats::InitializeNPCData(const Blob &npcData) {
    // npcdata.txt table structure: index | name (localized) | portrait id | groups (not used) | house | profession |
    //                              greeting index | can join (y/n) | event ids 1-6 | dev notes |
    //                              map id (optional, not used).
    for (std::string_view line : split(npcData.str()).by("\r\n").drop(2).skip("").take(500)) {
        std::array<std::string_view, 16> tokens = split(line).by('\t');
        int i = fromString<int>(tokens[0]); // File indices are 1-based.
        pNPCUnicNames[i] = unquote(tokens[1]);
        pOriginalNPCData[i].name = pNPCUnicNames[i];
        pOriginalNPCData[i].portraitId = fromString<int>(tokens[2]);
        pOriginalNPCData[i].house = static_cast<HouseId>(fromString<int>(tokens[6]));
        pOriginalNPCData[i].profession = static_cast<NpcProfession>(fromString<int>(tokens[7]));
        pOriginalNPCData[i].greetingIndex = fromString<int>(tokens[8]);
        pOriginalNPCData[i].canJoin = tokens[9][0] == 'y' ? 1 : 0;
        pOriginalNPCData[i].dialogue_1_evt_id = fromString<int>(tokens[10]);
        pOriginalNPCData[i].dialogue_2_evt_id = fromString<int>(tokens[11]);
        pOriginalNPCData[i].dialogue_3_evt_id = fromString<int>(tokens[12]);
        pOriginalNPCData[i].dialogue_4_evt_id = fromString<int>(tokens[13]);
        pOriginalNPCData[i].dialogue_5_evt_id = fromString<int>(tokens[14]);
        pOriginalNPCData[i].dialogue_6_evt_id = fromString<int>(tokens[15]);
    }
    uNumNewNPCs = 501;
}

void NPCStats::InitializeNPCDataMm6(const Blob &npcData) {
    // npcdata.txt table structure in MM6: index | name (localized) | portrait id | state | fame | reputation | house |
    //                                     profession | can join (0/1) | has news (0/1) | event ids 1-3 | dev notes.
    pOriginalNPCData.fill(NPCData());
    uNumNewNPCs = 1;
    for (std::string_view line : split(npcData.str()).by("\r\n").drop(2).skip("")) {
        std::array<std::string_view, 13> tokens = split(line).by('\t');
        auto number = [&](int column) { return tokens[column].empty() ? 0 : fromString<int>(tokens[column]); };

        int i = number(0); // File indices are 1-based.
        pNPCUnicNames[i] = unquote(tokens[1]);
        NPCData &npc = pOriginalNPCData[i];
        npc.name = pNPCUnicNames[i];
        npc.portraitId = number(2);
        npc.flags = NpcFlags(number(3));
        npc.fame = number(4);
        npc.rep = number(5);
        npc.house = static_cast<HouseId>(number(6));
        npc.profession = static_cast<NpcProfession>(number(7));
        npc.canJoin = number(8);
        npc.field_24 = number(9);
        npc.dialogue_1_evt_id = number(10);
        npc.dialogue_2_evt_id = number(11);
        npc.dialogue_3_evt_id = number(12);
        uNumNewNPCs = std::max(uNumNewNPCs, i + 1);
    }
}

void NPCStats::InitializeNPCGreets(const Blob &npcGreets) {
    // npcgreet.txt table structure: index | greeting 1 (localized) | greeting 2 (localized) |
    //                               notes (not localized, not used) | owner (not localized, not used).
    for (std::string_view line : split(npcGreets.str()).by("\r\n").drop(1).skip("")) {
        std::array<std::string_view, 3> tokens = split(line).by('\t');
        if (tokens[0].empty())
            continue; // Trailing orphan row with no index column.

        int i = fromString<int>(tokens[0]); // File indices are 1-based.
        pNPCGreetings[i].pGreeting1 = unquote(tokens[1]);
        pNPCGreetings[i].pGreeting2 = unquote(tokens[2]);
    }
}

void NPCStats::InitializeNPCGroups(const Blob &npcGroups) {
    // npcgroup.txt table structure: group index | news index | dev notes.
    for (std::string_view line : split(npcGroups.str()).by("\r\n").drop(1).skip("")) {
        std::array<std::string_view, 2> tokens = split(line).by('\t');
        int i = fromString<int>(tokens[0]); // File indices are 0-based.
        pOriginalGroups[i] = fromString<int>(tokens[1]);
    }
}

void NPCStats::InitializeNPCNews(const Blob &npcNews) {
    // npcnews.txt table structure: index | text (localized) | dev notes.
    for (std::string_view line : split(npcNews.str()).by("\r\n").drop(1).skip("")) {
        std::array<std::string_view, 2> tokens = split(line).by('\t');
        int i = fromString<int>(tokens[0]); // File indices are 0-based.
        pCatchPhrases[i] = unquote(tokens[1]);
    }
}

void NPCStats::InitializeNPCNewsMm6(const Blob &npcNews) {
    // npcnews.txt table structure in MM6: index | area | topic (localized) | text (localized).
    newsMm6.assign(1, NPCNews());
    for (std::string_view line : split(npcNews.str()).by("\r\n").drop(2).skip("")) {
        std::array<std::string_view, 4> tokens = split(line).by('\t');
        if (tokens[3].empty())
            continue;
        newsMm6.push_back({fromString<int>(trim(tokens[1])), unquote(tokens[2]), unquote(tokens[3])});
    }
}

int NPCStats::randomNewsMm6(MapId map) const {
    std::vector<int> indices;
    for (int area : {static_cast<int>(map) + 25, 1}) {
        for (int i = 1; i < newsMm6.size(); i++)
            if (newsMm6[i].area == area)
                indices.push_back(i);
        if (!indices.empty())
            return grng->randomSample(indices);
    }
    return 0;
}

//----- (0047702F) --------------------------------------------------------
void NPCStats::InitializeNPCProfsMm6(const Blob &npcProfs, const Blob &dailyTopics) {
    static const std::unordered_map<std::string, Mm6Personality> personalities = {
        {"Peasant", MM6_PERSONALITY_PEASANT}, {"Monster", MM6_PERSONALITY_MONSTER}, {"Thief", MM6_PERSONALITY_THIEF},
        {"Merchant", MM6_PERSONALITY_MERCHANT}, {"Sorcerer", MM6_PERSONALITY_SORCERER}, {"Scholar", MM6_PERSONALITY_SCHOLAR},
        {"Adventurer", MM6_PERSONALITY_ADVENTURER}, {"Priest", MM6_PERSONALITY_PRIEST}, {"Official", MM6_PERSONALITY_OFFICIAL},
        {"Guard", MM6_PERSONALITY_GUARD}, {"Fanatic", MM6_PERSONALITY_FANATIC}, {"Paladin", MM6_PERSONALITY_PALADIN},
        {"Noble", MM6_PERSONALITY_NOBLE},
        // The Russian release translates them. No row of it is a monster.
        {"Крестьянин", MM6_PERSONALITY_PEASANT}, {"Вор", MM6_PERSONALITY_THIEF}, {"Купец", MM6_PERSONALITY_MERCHANT},
        {"Волхв", MM6_PERSONALITY_SORCERER}, {"Учёный", MM6_PERSONALITY_SCHOLAR}, {"Искатель приключений", MM6_PERSONALITY_ADVENTURER},
        {"Священник", MM6_PERSONALITY_PRIEST}, {"Чиновник", MM6_PERSONALITY_OFFICIAL}, {"Стражник", MM6_PERSONALITY_GUARD},
        {"Фанатик", MM6_PERSONALITY_FANATIC}, {"Паладин", MM6_PERSONALITY_PALADIN}, {"Знать", MM6_PERSONALITY_NOBLE}};

    // npcprof.txt table structure in MM6: profession id | profession name (localized, not used) | chance | hire price |
    //                                     personality | action text (not used) | benefit description (localized) |
    //                                     join text (localized).
    for (std::string_view line : split(npcProfs.str()).by("\r\n").drop(4)) {
        std::array<std::string_view, 8> tokens = split(line).by('\t');
        int id = 0;
        if (!tryDeserialize(tokens[0], &id))
            continue; // Totals and notes past the last profession.

        NPCProfession &profession = pProfessions[static_cast<NpcProfession>(id)];
        if (!tryDeserialize(tokens[2], &profession.chanceMm6))
            profession.chanceMm6 = 0; // Children have "??" here, nobody in the streets is one.
        profession.uHirePrice = fromString<int>(tokens[3]);
        auto personality = personalities.find(txt::encodedToUtf8(trim(tokens[4]), ENCODING_WINDOWS_1251));
        if (personality == personalities.end()) {
            MM_WARNING("Profession {} has an unknown personality '{}'", id, txt::encodedToUtf8(tokens[4], ENCODING_WINDOWS_1251));
        } else {
            profession.personalityMm6 = personality->second;
        }
        profession.pBenefits = unquote(tokens[6]);
        profession.pJoinText = unquote(tokens[7]);
    }

    // proftext.txt table structure: profession id | profession name (not used) | topic and text (localized) for each day
    //                               of the week.
    for (std::string_view line : split(dailyTopics.str()).by("\r\n").drop(2)) {
        std::array<std::string_view, 16> tokens = split(line).by('\t');
        int id = 0;
        if (!tryDeserialize(tokens[0], &id))
            continue;
        for (int day = 0; day < 7; day++)
            pProfessions[static_cast<NpcProfession>(id)].dailyTopicsMm6[(day + 6) % 7] = {unquote(tokens[2 + 2 * day]), unquote(tokens[3 + 2 * day])}; // The file starts with Sunday.
    }
}

void NPCStats::InitializeNPCPhrasesMm6(const Blob &npcPhrases) {
    // npcbtb.txt table structure: name | notes | phrase (localized) of each personality.
    for (auto [line, phrase] : split(npcPhrases.str()).by("\r\n").drop(1).zip(phrasesMm6.indices())) {
        std::array<std::string_view, 15> tokens = split(line).by('\t');
        for (Mm6Personality personality : phrasesMm6[phrase].indices())
            phrasesMm6[phrase][personality] = unquote(tokens[2 + std::to_underlying(personality)]);
    }
}

NPCData NPCStats::randomPersonMm6(Sex sex) const {
    // From MM6.exe 0x4C13F0 and 0x4C15D0.
    static const std::vector<int> malePortraits = {
        1, 2, 3, 4, 5, 6, 7, 8, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21,
        22, 23, 24, 25, 26, 27, 28, 29, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43,
        44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 60, 62, 64, 65, 66,
        68, 70, 71, 74, 75, 76, 77, 78, 81, 89, 96, 101, 102, 103, 106, 119, 123, 128, 129, 130,
        145, 152, 157, 158, 159, 161, 162, 163, 166, 168, 169, 170, 173, 177, 181, 182, 183, 184, 187, 188,
        189, 191, 192, 195, 196, 197, 199, 213, 214, 223, 289, 357, 367, 369, 370, 372, 373, 374, 377, 389};
    static const std::vector<int> femalePortraits = {
        30, 63, 82, 83, 84, 86, 87, 88, 99, 100, 104, 105, 107, 108, 109, 110, 113, 114, 115, 118,
        124, 125, 126, 132, 136, 139, 144, 146, 148, 149, 150, 155, 160, 164, 165, 167, 171, 185, 186, 190,
        194, 240, 250, 251, 252, 253, 254, 255, 256, 257, 258, 259, 260, 296, 297, 299, 300, 301, 302, 303,
        304, 305, 306, 316, 326, 348};

    NPCData result;
    result.sex = sex;
    result.name = grng->randomSample(pNPCNames[sex]);
    result.portraitId = grng->randomSample(sex == SEX_MALE ? malePortraits : femalePortraits);
    result.canJoin = true;
    result.field_24 = 1;

    int reputationRoll = grng->random(100) + 1;
    result.rep = reputationRoll < 60 ? 0 : reputationRoll < 90 ? 200 : reputationRoll < 95 ? -300 : reputationRoll < 98 ? 400 : -600;

    int total = 0;
    for (const NPCProfession &profession : pProfessions)
        total += profession.chanceMm6;
    int professionRoll = grng->random(total);
    for (NpcProfession profession : pProfessions.indices()) {
        professionRoll -= pProfessions[profession].chanceMm6;
        if (professionRoll < 0) {
            result.profession = profession;
            break;
        }
    }
    return result;
}

void NPCStats::Initialize(ResourceManager *resourceManager) {
    pOriginalNPCData.fill(NPCData());
    InitializeNPCData(resourceManager->eventsText("npcdata.txt"));
    InitializeNPCGreets(resourceManager->eventsText("npcgreet.txt"));
    InitializeNPCGroups(resourceManager->eventsText("npcgroup.txt"));
    InitializeNPCNews(resourceManager->eventsText("npcnews.txt"));
    InitializeNPCText(resourceManager->eventsText("npctext.txt"));
    InitializeNPCTopics(resourceManager->eventsText("npctopic.txt"));
    InitializeNPCDist(resourceManager->eventsText("npcdist.txt"));
    InitializeNPCNames(resourceManager->eventsText("npcnames.txt"));
    InitializeNPCProfs(resourceManager->eventsText("npcprof.txt"));
}

void NPCStats::InitializeNPCNames(const Blob &npcNames) {
    // npcnames.txt table structure: male name (localized) | female name (localized).
    // Female column runs out before the male column.
    uNewlNPCBufPos = 0;
    pNPCNames.fill({});
    for (std::string_view line : split(npcNames.str()).by("\r\n").drop(1).skip("")) {
        std::array<std::string_view, 2> tokens = split(line).by('\t');
        if (!tokens[0].empty())
            pNPCNames[SEX_MALE].emplace_back(unquote(tokens[0]));
        if (!tokens[1].empty())
            pNPCNames[SEX_FEMALE].emplace_back(unquote(tokens[1]));
    }
}

void NPCStats::InitializeNPCProfs(const Blob &npcProfs) {
    // npcprof.txt table structure: profession id | profession name (localized, not used) | hire price |
    //                              action text (localized) | benefit description (localized) |
    //                              join text (localized) | dismiss text (localized).
    for (std::string_view line : split(npcProfs.str()).by("\r\n").drop(4)) {
        std::array<std::string_view, 7> tokens = split(line).by('\t');
        if (tokens[0].empty())
            continue; // Trailing pure-tab orphan rows past the last entry.

        NpcProfession prof = static_cast<NpcProfession>(fromString<int>(tokens[0]));
        pProfessions[prof].uHirePrice = fromString<int>(tokens[2]);
        pProfessions[prof].pActionText = unquote(tokens[3]);
        // TODO(captainurist): MM7 says Hunter increases the identify monster skill "by four", but vanilla MM7 and OE
        //                     give +6. Fix the text as a data patch.
        pProfessions[prof].pBenefits = unquote(tokens[4]);
        pProfessions[prof].pJoinText = unquote(tokens[5]);
        pProfessions[prof].pDismissText = unquote(tokens[6]);
    }
    uNumNPCProfessions = 59;
}

//----- (0047732C) --------------------------------------------------------
void NPCStats::InitializeAdditionalNPCs(NPCData *pNPCDataBuff, MonsterId npc_uid,
                                        HouseId uLocation2D, MapId uMapId) {
    int rep_gen;
    int uGeneratedPortret;
    int test_prof_summ;
    int max_prof_cap;
    Race uRace;
    bool break_gen;
    signed int gen_attempts;
    int uPortretMin;
    int uPortretMax;

    MonsterType monsterType = monsterTypeForMonsterId(npc_uid);
    Sex uNPCSex = sexForMonsterType(monsterType);
    uRace = raceForMonsterType(monsterType);
    pNPCDataBuff->sex = uNPCSex;
    pNPCDataBuff->name = grng->randomSample(pNPCNames[uNPCSex]);

    gen_attempts = 0;
    break_gen = false;

    do {
        switch (uRace) {
            case RACE_HUMAN:
                if (uNPCSex == SEX_MALE) {
                    uPortretMin = 2;
                    uPortretMax = 100;
                } else {
                    uPortretMin = 201;
                    uPortretMax = 250;
                }
                break;
            case RACE_ELF:
                if (uNPCSex == SEX_MALE) {
                    uPortretMin = 400;
                    uPortretMax = 430;
                } else {
                    uPortretMin = 460;
                    uPortretMax = 490;
                }
                break;
            case RACE_GOBLIN:
                if (uNPCSex == SEX_MALE) {
                    uPortretMin = 500;
                    uPortretMax = 520;
                } else {
                    uPortretMin = 530;
                    uPortretMax = 550;
                }
                break;
            case RACE_DWARF:
                if (uNPCSex == SEX_MALE) {
                    uPortretMin = 300;
                    uPortretMax = 330;
                } else {
                    uPortretMin = 360;
                    uPortretMax = 387;
                }

                break;
        }

        uGeneratedPortret =
            uPortretMin + grng->random(uPortretMax - uPortretMin + 1);
        if (CheckPortretAgainstSex(uGeneratedPortret, uNPCSex))
            break_gen = true;
        ++gen_attempts;
        if (gen_attempts >= 4) {
            uGeneratedPortret = uPortretMin;
            break_gen = true;
        }
    } while (!break_gen);

    pNPCDataBuff->portraitId = uGeneratedPortret;
    pNPCDataBuff->flags = 0;
    pNPCDataBuff->fame = 0;
    // generate reputation
    rep_gen = grng->random(100) + 1;

    if (rep_gen >= 60) {
        if (rep_gen >= 90) {
            if (rep_gen >= 95) {
                if (rep_gen >= 98) {
                    pNPCDataBuff->rep = -600;
                } else {
                    pNPCDataBuff->rep = 400;
                }
            } else {
                pNPCDataBuff->rep = -300;
            }
        } else {
            pNPCDataBuff->rep = 200;
        }
    } else {
        pNPCDataBuff->rep = 0;
    }

    max_prof_cap = grng->random(pProfessionChance[uMapId].total);
    test_prof_summ = 0;
    pNPCDataBuff->profession = NPC_PROFESSION_LAST;
    for (NpcProfession i : allNpcProfessions()) {
        test_prof_summ += pProfessionChance[uMapId].chanceByProfession[i];
        if (test_prof_summ > max_prof_cap) {
            pNPCDataBuff->profession = i;
            break;
        }
    }
    pNPCDataBuff->house = uLocation2D;
    pNPCDataBuff->field_24 = 1;
    pNPCDataBuff->canJoin = 1;
    pNPCDataBuff->dialogue_1_evt_id = 0;
    pNPCDataBuff->dialogue_2_evt_id = 0;
    pNPCDataBuff->dialogue_3_evt_id = 0;
    pNPCDataBuff->dialogue_4_evt_id = 0;
    pNPCDataBuff->dialogue_5_evt_id = 0;
    pNPCDataBuff->dialogue_6_evt_id = 0;
}

//----- (00495366) --------------------------------------------------------
const std::string &NPCStats::sub_495366_MispronounceName(char firstLetter, Sex gender) {
    int pickedName;

    // TODO(captainurist): #mm6 Caching is wrong here. In "O Ho! %13! Er, %13. I think. Whatever..." the NPC tries to
    //                     remember a name, so these should be two different ones. They still have to stay the same
    //                     while the dialogue is open, its text is rebuilt every frame. The cache also ignores the
    //                     gender, and its index can be past the end of the other gender's list.

    if (firstLetter == dword_AE336C_LastMispronouncedNameFirstLetter) {
        pickedName = dword_AE3370_LastMispronouncedNameResult;
    } else {
        dword_AE336C_LastMispronouncedNameFirstLetter = firstLetter;
        const std::vector<std::string> &names = this->pNPCNames[gender];

        std::vector<int> matches;
        for (int i = 0; i < static_cast<int>(names.size()); ++i)
            if (tolower(names[i][0]) == tolower(firstLetter))
                matches.push_back(i);

        if (!matches.empty()) {
            pickedName = vrng->randomSample(matches);
        } else {
            pickedName = vrng->random(names.size()); // No name with this letter - pick any.
        }
    }
    dword_AE3370_LastMispronouncedNameResult = pickedName;
    return this->pNPCNames[gender][pickedName];
}
