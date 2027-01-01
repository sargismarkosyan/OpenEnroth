#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <functional>
#include <initializer_list>
#include <map>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "Testing/Game/TestCallObserver.h"

#include "Application/Startup/CrashReport.h"

#include "Engine/AssetsManager.h"
#include "Engine/Components/Deterministic/EngineDeterministicComponent.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Camera.h"
#include "Engine/Graphics/Lighting.h"
#include "Engine/Graphics/LightsStack.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/Localization.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/EntitySnapshots.h"
#include "Engine/mm7_data.h"
#include "Engine/mm7text_ru.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/TurnEngine/TurnEngine.h"
#include "Engine/Party.h"
#include "Engine/PartyPlacement.h"
#include "Engine/PriceCalculator.h"
#include "Engine/SaveLoad.h"
#include "Engine/Data/TileData.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/ParticleEngine.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Objects/ItemUseMm6.h"
#include "Engine/Objects/MonsterEnumFunctions.h"
#include "Engine/Objects/NPC.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/SpellFxRenderer.h"
#include "Engine/Spells/CastSpellInfo.h"
#include "Engine/Spells/CastSpellMm6.h"
#include "Engine/Spells/SpellEnumFunctions.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/Tables/HouseTable.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/MonsterTable.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/Tables/PortraitFrameTable.h"
#include "Engine/Timer.h"

#include "GUI/UI/UIChest.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIFont.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/ItemGrid.h"
#include "GUI/UI/UIDialogue.h"
#include "GUI/UI/UIDialogueMm6.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UIPopup.h"
#include "GUI/UI/UISaveLoad.h"
#include "GUI/UI/UIStatusBar.h"
#include "GUI/Widgets/PaperdollWidget.h"

#include "Io/KeyboardInputHandler.h"
#include "Io/Mouse.h"

#include "Media/Audio/AudioPlayer.h"
#include "Media/Audio/SoundInfo.h"
#include "Media/Audio/SoundList.h"

#include "Library/Lod/LodReader.h"
#include "Library/Lod/LodWriter.h"
#include "Library/LodFormats/LodFormats.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Library/Platform/Interface/PlatformEvents.h"

#include "Utility/Streams/BlobInputStream.h"
#include "Utility/Streams/BlobOutputStream.h"
#include "Utility/String/Encoding.h"
#include "Utility/String/Split.h"
#include "Utility/String/Transformations.h"

// Rules of MM6 as players wrote them down on http://mm6world.ru, checked against our code and the data of the game.
// These tests need `--mm6` and the data of MM6, and are skipped with the data of MM7.
#define MM6_TEST(TestName)                                                                                              \
    static void runMm6_##TestName(EngineController &game);                                                              \
    GAME_TEST(Mm6, TestName) {                                                                                          \
        if (!engine->resources()->isMm6())                                                                              \
            GTEST_SKIP() << "Needs the data of MM6.";                                                                   \
        game.startNewGame();                                                                                            \
        runMm6_##TestName(game);                                                                                        \
    }                                                                                                                   \
    static void runMm6_##TestName(EngineController &game)

static Character &prepareDrinker() {
    for (Character &character : pParty->pCharacters) {
        character.conditions.resetAll();
        character.health = 1000; // Some start points have monsters next to them.
        character.mana = 0;
    }
    pParty->setActiveCharacterIndex(0);
    return pParty->pCharacters[0];
}

static void goToMap(EngineController &game, const std::string &name) {
    prepareDrinker();
    if (pMapTable->pInfos[engine->_mm6MapId].fileName != name) {
        engine->_pendingTransition = MapDestination(pMapTable->GetMapInfo(name), MAP_START_POINT_PARTY);
        uGameState = GAME_STATE_CHANGE_LOCATION;
    }
    game.tick(60); // Timers of the map fill the wells.
    ASSERT_EQ(pMapTable->pInfos[engine->_mm6MapId].fileName, name);
}

static void drink(EngineController &game, int eventId) {
    game.runGameRoutine([&] { runEvent(EvtContext(EVT_SOURCE_MAP, eventId)); });
}

MM6_TEST(HealthAndManaPerLevel) {
    // Every level adds health and mana by class and promotion.
    struct Row {
        Class classType;
        int health;
        int mana;
    };
    for (auto [classType, health, mana] : std::initializer_list<Row>{
        {CLASS_KNIGHT, 4, 0}, {CLASS_CAVALIER, 6, 0}, {CLASS_CHAMPION, 8, 0},
        {CLASS_PALADIN, 3, 1}, {CLASS_CRUSADER, 4, 2}, {CLASS_HERO, 5, 3},
        {CLASS_ARCHER, 3, 1}, {CLASS_WARRIOR_MAGE, 4, 2}, {CLASS_MASTER_ARCHER, 5, 3},
        {CLASS_DRUID, 2, 3}, {CLASS_GREAT_DRUID, 3, 4}, {CLASS_ARCH_DRUID, 4, 5},
        {CLASS_CLERIC, 2, 3}, {CLASS_PRIEST, 3, 4}, {CLASS_PRIEST_OF_SUN, 4, 5},
        {CLASS_SORCERER, 2, 3}, {CLASS_WIZARD, 3, 4}, {CLASS_ARCHAMGE, 4, 5}}) {
        Character &character = pParty->pCharacters[0];
        character.classType = classType;
        character.uLevel = 10;
        int oldHealth = character.GetMaxHealth();
        int oldMana = character.GetMaxMana();
        character.uLevel = 11;
        EXPECT_EQ(character.GetMaxHealth() - oldHealth, health) << static_cast<int>(classType);
        EXPECT_EQ(character.GetMaxMana() - oldMana, mana) << static_cast<int>(classType);
    }
}

MM6_TEST(ConditionsAndAge) {
    // Conditions and age change the stats by percents.
    Character &character = pParty->pCharacters[0];
    character.inventory.clear();
    character.sAgeModifier = 0;
    character._stats.fill(100);
    character._statBonuses.fill(0);

    auto stats = [&] {
        return std::vector<int>{character.GetActualMight(), character.GetActualIntelligence(), character.GetActualPersonality(), character.GetActualEndurance(),
                                character.GetActualSpeed(), character.GetActualAccuracy(), character.GetActualLuck()};
    };
    for (const auto &[condition, expected] : std::initializer_list<std::pair<Condition, std::vector<int>>>{
        {CONDITION_POISON_WEAK, {75, 100, 100, 75, 75, 75, 100}},
        {CONDITION_POISON_MEDIUM, {50, 75, 75, 50, 50, 50, 100}},
        {CONDITION_POISON_SEVERE, {25, 50, 50, 25, 25, 25, 100}},
        {CONDITION_DISEASE_WEAK, {60, 100, 100, 60, 60, 60, 100}},
        {CONDITION_DISEASE_MEDIUM, {30, 60, 60, 30, 30, 30, 100}},
        {CONDITION_DISEASE_SEVERE, {10, 30, 30, 10, 10, 10, 100}},
        {CONDITION_FEAR, {120, 50, 50, 100, 120, 50, 100}},
        {CONDITION_INSANE, {200, 10, 10, 150, 120, 100, 100}},
        {CONDITION_DRUNK, {50, 25, 25, 50, 20, 10, 200}}}) {
        character.conditions.resetAll();
        character.SetCondition(condition, 0);
        EXPECT_EQ(stats(), expected) << static_cast<int>(condition);
    }

    character.conditions.resetAll();
    for (const auto &[age, expected] : std::initializer_list<std::pair<int, std::vector<int>>>{
        {49, {100, 100, 100, 100, 100, 100, 100}},
        {50, {75, 150, 150, 75, 100, 100, 100}},
        {100, {40, 100, 100, 40, 40, 40, 100}},
        {150, {10, 10, 10, 10, 10, 10, 100}}}) {
        character.sAgeModifier = 0;
        character.sAgeModifier = age - character.GetActualAge();
        EXPECT_EQ(stats(), expected) << age;
    }
}

MM6_TEST(SkillsAreNotCapped) {
    // Items used to raise skills only up to level 60.
    Character &character = pParty->pCharacters[0];
    character.inventory.clear();
    character.setSkillValue(SKILL_FIRE, CombinedSkillValue(60, MASTERY_MASTER));
    Item ring;
    ring.itemId = static_cast<ItemId>(120);
    ASSERT_EQ(ring.type(), ITEM_TYPE_RING);
    ring.specialEnchantment = ITEM_ENCHANTMENT_OF_FIRE_MAGIC;
    character.inventory.equip(ITEM_SLOT_RING1, ring);
    EXPECT_EQ(character.getActualSkillValue(SKILL_FIRE), CombinedSkillValue(90, MASTERY_MASTER));
}

MM6_TEST(KnightsResistMagic) {
    // Knights started without their 10 points of magic resistance.
    game.goToMainMenu();
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    game.pressGuiButton("NewGameSegue_CreateParty");
    game.tick(2);
    game.pressGuiButton("PartyCreation_Class0");
    game.tick(2);
    // The game starts once all bonus points and skills are chosen.
    for (int i = 0; i < 70; i++) {
        game.pressGuiButton("PartyCreation_Plus");
        game.tick(1);
        if (i % 10 == 9) {
            game.pressAndReleaseKey(PlatformKey::KEY_DOWN);
            game.tick(1);
        }
    }
    for (int i = 0; i < 4; i++) {
        game.pressAndReleaseButton(BUTTON_LEFT, 60 + 158 * i, 220);
        game.tick(1);
        for (const char *button : {"PartyCreation_AvailableSkill0", "PartyCreation_AvailableSkill1"}) {
            game.pressGuiButton(button);
            game.tick(1);
        }
    }
    game.pressGuiButton("PartyCreation_OK");
    game.tick(10);

    Character &knight = pParty->pCharacters[0];
    ASSERT_EQ(knight.classType, CLASS_KNIGHT);
    knight.inventory.clear();
    EXPECT_EQ(knight.GetActualResistance(ATTRIBUTE_RESIST_MIND), 10);
    EXPECT_EQ(knight.GetActualResistance(ATTRIBUTE_RESIST_FIRE), 0);
}

MM6_TEST(ReputationFades) {
    // Reputation used to stay the same forever.
    for (auto [before, after] : std::initializer_list<std::pair<int, int>>{{1000, 990}, {-1000, -990}, {0, 0}}) {
        prepareDrinker();
        game.runGameRoutine([&] {
            currentLocationInfo().reputation = before;
            _494035_timed_effects__water_walking_damage__etc(Duration::fromDays(1));
        });
        EXPECT_EQ(currentLocationInfo().reputation, after);
    }
}

MM6_TEST(Wells) {
    // Wells and fountains of the outdoor maps, some of them used to raise a resistance that nothing reads.
    using Reader = std::function<int(const Character &)>;
    auto stat = [] (Attribute attribute) -> Reader { return [=] (const Character &character) { return character._stats[attribute]; }; };
    auto bonus = [] (Attribute attribute) -> Reader { return [=] (const Character &character) { return character._statBonuses[attribute]; }; };
    auto resistance = [] (Attribute attribute) -> Reader { return [=] (const Character &character) { return character.GetActualResistance(attribute); }; };
    Reader health = [] (const Character &character) { return character.health; };
    Reader armorClass = [] (const Character &character) { return character.sACModifier; };
    Reader level = [] (const Character &character) { return character.GetActualLevel(); };

    struct Row {
        const char *map;
        int eventId;
        Reader reader;
        int gain;
        std::optional<Condition> condition;
    };
    for (const Row &row : std::vector<Row>{
        {"oute3.odm", 131, health, 5, {}},
        {"oute3.odm", 150, bonus(ATTRIBUTE_MIGHT), 10, {}},
        {"outd3.odm", 100, bonus(ATTRIBUTE_SPEED), 10, {}},
        {"outd3.odm", 101, bonus(ATTRIBUTE_ACCURACY), 10, {}},
        {"outd3.odm", 102, health, 10, {}},
        {"oute2.odm", 110, bonus(ATTRIBUTE_INTELLIGENCE), 10, {}},
        {"oute2.odm", 111, resistance(ATTRIBUTE_RESIST_FIRE), 5, {}},
        {"oute2.odm", 112, bonus(ATTRIBUTE_LUCK), 20, {}},
        {"oute2.odm", 113, health, -20, CONDITION_POISON_WEAK},
        {"outd2.odm", 100, bonus(ATTRIBUTE_MIGHT), 20, {}},
        {"outd2.odm", 101, health, -40, CONDITION_POISON_WEAK},
        {"outc2.odm", 163, health, 25, {}},
        {"outc2.odm", 164, health, 0, CONDITION_DRUNK},
        {"outb2.odm", 100, bonus(ATTRIBUTE_LUCK), 50, {}},
        {"outb2.odm", 101, resistance(ATTRIBUTE_RESIST_MIND), 5, CONDITION_DISEASE_SEVERE},
        {"outb2.odm", 102, stat(ATTRIBUTE_INTELLIGENCE), 5, CONDITION_DISEASE_SEVERE},
        {"outb2.odm", 103, resistance(ATTRIBUTE_RESIST_MIND), 30, CONDITION_PETRIFIED},
        {"outa1.odm", 100, health, -200, CONDITION_POISON_SEVERE},
        {"outa1.odm", 102, bonus(ATTRIBUTE_ENDURANCE), 50, {}},
        {"outb1.odm", 103, resistance(ATTRIBUTE_RESIST_MIND), 10, CONDITION_ERADICATED},
        {"outb1.odm", 104, armorClass, 40, {}},
        {"outb1.odm", 105, resistance(ATTRIBUTE_RESIST_WATER), 5, CONDITION_DEAD},
        {"outb3.odm", 100, resistance(ATTRIBUTE_RESIST_BODY), 10, CONDITION_ERADICATED},
        {"outb3.odm", 101, stat(ATTRIBUTE_LUCK), 10, CONDITION_ERADICATED},
        {"outb3.odm", 102, health, 50, {}},
        {"outc1.odm", 102, bonus(ATTRIBUTE_SPEED), 20, {}},
        {"outc1.odm", 104, level, 10, {}},
        {"outc1.odm", 105, bonus(ATTRIBUTE_MIGHT), 30, {}},
        {"outc1.odm", 106, stat(ATTRIBUTE_MIGHT), 5, CONDITION_DEAD},
        {"outc1.odm", 107, stat(ATTRIBUTE_ENDURANCE), 5, CONDITION_DEAD},
        {"outd1.odm", 161, bonus(ATTRIBUTE_PERSONALITY), 20, {}},
        {"outd1.odm", 163, health, 0, CONDITION_INSANE},
        {"oute1.odm", 100, resistance(ATTRIBUTE_RESIST_AIR), 20, {}},
        {"oute1.odm", 101, resistance(ATTRIBUTE_RESIST_MIND), 20, {}}}) {
        goToMap(game, row.map);
        Character &character = prepareDrinker();
        character.resetTempBonuses();
        character.uLevel = 200; // Healing stops at the maximum.
        character.health = 300;
        int before = row.reader(character);
        drink(game, row.eventId);
        EXPECT_EQ(row.reader(character) - before, row.gain) << row.map << " " << row.eventId;
        EXPECT_EQ(character.GetMajorConditionIdx(), row.condition.value_or(CONDITION_GOOD)) << row.map << " " << row.eventId;
    }
}

MM6_TEST(WellWithoutActiveCharacter) {
    // While nobody could act, a well that works once per character could be used again and again.
    goToMap(game, "outb2.odm");
    auto intelligence = [] {
        int result = 0;
        for (const Character &character : pParty->pCharacters)
            result += character._stats[ATTRIBUTE_INTELLIGENCE];
        return result;
    };
    int before = intelligence();
    game.runGameRoutine([&] {
        pParty->setActiveCharacterIndex(-1);
        for (int i = 0; i < 40; i++)
            runEvent(EvtContext(EVT_SOURCE_MAP, 102));
    });
    EXPECT_EQ(intelligence() - before, 4 * 5);
}

MM6_TEST(LuckWell) {
    // The well near New Sorpigal adds 2 luck eight times a month, but not above 16.
    goToMap(game, "oute3.odm");
    Character &character = prepareDrinker();
    character._stats[ATTRIBUTE_LUCK] = 13;
    drink(game, 110);
    EXPECT_EQ(character._stats[ATTRIBUTE_LUCK], 15);
    drink(game, 110);
    EXPECT_EQ(character._stats[ATTRIBUTE_LUCK], 15);
    character._stats[ATTRIBUTE_LUCK] = 0;
    for (int i = 0; i < 10; i++)
        drink(game, 110);
    EXPECT_EQ(character._stats[ATTRIBUTE_LUCK], 14);
}

MM6_TEST(MoneyWell) {
    // The well near the tavern gives 100 gold once a week to a party that has none.
    goToMap(game, "oute3.odm");
    prepareDrinker();
    pParty->SetGold(1);
    drink(game, 109);
    EXPECT_EQ(pParty->GetGold(), 1);
    pParty->SetGold(0);
    drink(game, 109);
    EXPECT_EQ(pParty->GetGold(), 100);
    pParty->SetGold(0);
    drink(game, 109);
    EXPECT_EQ(pParty->GetGold(), 0);
}

MM6_TEST(Shrines) {
    // The shrine of the month adds 10 to everybody. In January it's the one of might in Bootleg Bay.
    goToMap(game, "outd2.odm");
    std::vector<int> expected;
    for (Character &character : pParty->pCharacters)
        expected.push_back(character._stats[ATTRIBUTE_MIGHT] + 10);
    for (int i = 0; i < 2; i++) { // The second prayer in the same month changes nothing.
        drink(game, 261);
        std::vector<int> actual;
        for (Character &character : pParty->pCharacters)
            actual.push_back(character._stats[ATTRIBUTE_MIGHT]);
        EXPECT_EQ(actual, expected);
    }
}

MM6_TEST(PotionRecipes) {
    // All working mixtures of potions.
    enum {
        RED = 164, BLUE, YELLOW, ORANGE, GREEN, PURPLE, SUPREME_PROTECTION, RESTORATION, EXTREME_ENERGY, SUPER_RESISTANCE,
        HEROISM, HASTE, STONE_SKIN, BLESS, DIVINE_POWER, DIVINE_CURE, DIVINE_MAGIC, MIGHT, INTELLECT, PERSONALITY,
        ENDURANCE, ACCURACY, SPEED, LUCK, REJUVENATION
    };
    for (auto [first, second, result] : std::vector<std::array<int, 3>>{
        {RED, BLUE, PURPLE}, {RED, YELLOW, ORANGE}, {YELLOW, BLUE, GREEN},
        {ORANGE, YELLOW, EXTREME_ENERGY}, {GREEN, BLUE, SUPER_RESISTANCE}, {GREEN, PURPLE, RESTORATION}, {PURPLE, BLUE, BLESS},
        {ORANGE, RED, HEROISM}, {ORANGE, BLUE, STONE_SKIN}, {ORANGE, GREEN, SUPREME_PROTECTION}, {GREEN, YELLOW, HASTE},
        {HEROISM, RED, MIGHT}, {STONE_SKIN, BLUE, INTELLECT}, {RESTORATION, BLUE, PERSONALITY}, {HASTE, RED, SPEED},
        {BLESS, YELLOW, ACCURACY}, {SUPER_RESISTANCE, PURPLE, LUCK}, {SUPREME_PROTECTION, YELLOW, ENDURANCE},
        {EXTREME_ENERGY, GREEN, REJUVENATION}, {EXTREME_ENERGY, PURPLE, DIVINE_POWER}, {RESTORATION, ORANGE, DIVINE_CURE},
        {SUPER_RESISTANCE, GREEN, DIVINE_MAGIC}}) {
        const auto &table = pItemTable->potionCombinationMm6;
        EXPECT_EQ(std::to_underlying(table[static_cast<ItemId>(first)][static_cast<ItemId>(second)]), result) << first << " " << second;
        EXPECT_EQ(std::to_underlying(table[static_cast<ItemId>(second)][static_cast<ItemId>(first)]), result) << second << " " << first;
    }
}

MM6_TEST(SpellDamage) {
    // Damage of the spells at skill level 1.
    for (auto [spell, minimum, maximum] : std::vector<std::tuple<SpellId, int, int>>{
        {SPELL_MM6_FLAME_ARROW, 1, 8}, {SPELL_MM6_FIRE_BOLT, 1, 4}, {SPELL_MM6_FIREBALL, 1, 6}, {SPELL_MM6_RING_OF_FIRE, 7, 7},
        {SPELL_MM6_FIRE_BLAST, 5, 7}, {SPELL_MM6_METEOR_SHOWER, 9, 9}, {SPELL_MM6_INFERNO, 13, 13}, {SPELL_MM6_INCINERATE, 16, 30},
        {SPELL_MM6_STATIC_CHARGE, 2, 6}, {SPELL_MM6_SPARKS, 3, 3}, {SPELL_MM6_LIGHTNING_BOLT, 1, 8}, {SPELL_MM6_IMPLOSION, 11, 20},
        {SPELL_MM6_STARBURST, 21, 21}, {SPELL_MM6_COLD_BEAM, 2, 6}, {SPELL_MM6_POISON_SPRAY, 3, 4}, {SPELL_MM6_ICE_BOLT, 1, 7},
        {SPELL_MM6_ICE_BLAST, 13, 14}, {SPELL_MM6_DEADLY_SWARM, 6, 8}, {SPELL_MM6_BLADES, 1, 5}, {SPELL_MM6_ROCK_BLAST, 1, 8},
        {SPELL_MM6_DEATH_BLOSSOM, 21, 21}, {SPELL_MM6_SPIRIT_ARROW, 1, 6}, {SPELL_MM6_MIND_BLAST, 6, 7}, {SPELL_MM6_PSYCHIC_SHOCK, 13, 24},
        {SPELL_MM6_HARM, 9, 10}, {SPELL_MM6_FLYING_FIST, 31, 35}, {SPELL_MM6_DESTROY_UNDEAD, 17, 32}, {SPELL_MM6_PRISMATIC_LIGHT, 26, 26},
        {SPELL_MM6_SUN_RAY, 21, 40}, {SPELL_MM6_TOXIC_CLOUD, 26, 35}, {SPELL_MM6_SHRAPMETAL, 7, 12}, {SPELL_MM6_MOON_RAY, 1, 4},
        {SPELL_MM6_DRAGON_BREATH, 1, 25}, {SPELL_MM6_ACID_BURST, 9, 17}, {SPELL_MM6_MAGIC_ARROW, 3, 8}}) {
        int actualMinimum = INT_MAX;
        int actualMaximum = 0;
        for (int i = 0; i < 2000; i++) {
            int damage = CalcSpellDamage(spell, 1, MASTERY_NOVICE, 1000);
            actualMinimum = std::min(actualMinimum, damage);
            actualMaximum = std::max(actualMaximum, damage);
        }
        EXPECT_EQ(std::pair(actualMinimum, actualMaximum), std::pair(minimum, maximum)) << std::to_underlying(spell);
    }

    // Acid Burst used to roll once and multiply the result by the level, so its damage was always 9 plus a multiple of the level.
    bool isRolledPerLevel = false;
    for (int i = 0; i < 100; i++)
        isRolledPerLevel |= (CalcSpellDamage(SPELL_MM6_ACID_BURST, 10, MASTERY_NOVICE, 1000) - 9) % 10 != 0;
    EXPECT_TRUE(isRolledPerLevel);

    EXPECT_EQ(CalcSpellDamage(SPELL_MM6_MASS_DISTORTION, 10, MASTERY_NOVICE, 1000), 450);
}

MM6_TEST(TempleDonations) {
    // Smallest donation of every temple.
    for (auto [house, donation] : std::initializer_list<std::pair<int, int>>{
        {69, 10}, {70, 40}, {71, 100}, {72, 50}, {73, 30}, {74, 20}, {75, 30}, {76, 30}, {77, 40}, {78, 2}})
        EXPECT_EQ(houseTable[static_cast<HouseId>(house)].fPriceMultiplier, donation) << house;
}

MM6_TEST(BaaTempleBlesses) {
    // The temple of Baa lowered the reputation before it looked at it, so a good party got no blessing for its gold.
    prepareDrinker();
    pParty->SetGold(1000);
    pParty->GetPlayingTime() = Time::fromDays(28) + Duration::fromHours(12); // The first donation counts on such a day.
    game.tick(1);
    currentLocationInfo().reputation = 300;
    game.runGameRoutine([] {
        ASSERT_TRUE(enterHouse(static_cast<HouseId>(78)));
        createHouseUI(static_cast<HouseId>(78));
    });
    game.tick(2);
    game.runGameRoutine([] { window_SpeakInHouse->houseDialogueOptionSelected(DIALOGUE_TEMPLE_DONATE); });
    game.tick(2);
    EXPECT_EQ(currentLocationInfo().reputation, 100);
    EXPECT_TRUE(pParty->pPartyBuffs[PARTY_BUFF_MM6_GUARDIAN_ANGEL].Active());
}

MM6_TEST(PortraitEffects) {
    // Every piece of good news had the same sparkles on the portrait, and healing in a temple, losses and the special attacks
    // of monsters had none.
    auto effects = [] {
        std::vector<std::pair<int, int>> result;
        for (const Mm6PortraitOverlay &overlay : engine->spell_fx_renedrer->mm6PortraitOverlays)
            result.push_back({overlay.characterIndex, overlay.spriteId});
        engine->spell_fx_renedrer->mm6PortraitOverlays.clear();
        return result;
    };
    using Effects = std::vector<std::pair<int, int>>;

    goToMap(game, "oute3.odm");
    prepareDrinker().health = 1;
    pParty->SetGold(1000);
    effects();
    game.runGameRoutine([] {
        ASSERT_TRUE(enterHouse(static_cast<HouseId>(69)));
        createHouseUI(static_cast<HouseId>(69));
    });
    game.tick(1);
    game.runGameRoutine([] { window_SpeakInHouse->houseDialogueOptionSelected(DIALOGUE_TEMPLE_HEAL); });
    game.tick(1);
    EXPECT_EQ(effects(), Effects({{0, 512}}));
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(1);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(1);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);

    drink(game, 150); // A well, might for a day and a note.
    EXPECT_EQ(effects(), Effects({{0, 518}}));

    game.runGameRoutine([] {
        pParty->pCharacters[1].conditions.resetAll();
        while (!pParty->pCharacters[1].ReceiveSpecialAttackEffect(SPECIAL_ATTACK_POISON_WEAK, nullptr)) {}
        pParty->pCharacters[2].health = 50;
        pParty->pCharacters[2].PlayAwardSound_AnimSubtract();
    });
    EXPECT_EQ(effects(), Effects({{1, 637}, {2, 512}}));

    goToMap(game, "outd2.odm");
    prepareDrinker();
    effects();
    drink(game, 261); // The shrine of might, two quest marks before the gift.
    EXPECT_EQ(effects(), Effects({{0, 512}, {0, 512}, {0, 524}, {1, 524}, {2, 524}, {3, 524}}));

    drink(game, 100);
    game.tick(30);
    EXPECT_EQ(effects(), Effects()); // They end by themselves.
}

MM6_TEST(TavernFood) {
    // Food cost one gold too much in some taverns.
    const Character &character = prepareDrinker();
    for (auto [house, price] : std::initializer_list<std::pair<int, int>>{{92, 2}, {97, 9}, {93, 17}, {94, 27}, {96, 79}, {104, 269}, {112, 639}, {109, 2159}})
        EXPECT_EQ(PriceCalculator::tavernFoodCostForPlayer(&character, houseTable[static_cast<HouseId>(house)]), price) << house;
}

MM6_TEST(EscapeWithAnotherKey) {
    // Pressing another key together with Escape used to crash the game.
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.pressAndReleaseKey(PlatformKey::KEY_Z);
    game.tick(1);
    EXPECT_EQ(current_screen_type, SCREEN_MENU);
}

MM6_TEST(HdTextures) {
    // HD images have more pixels, but the size they are drawn with stays the same.
    ResourceManager *resources = engine->resources();
    if (resources->bitmapScale() == 1)
        GTEST_SKIP() << "Needs the HD textures of GrayFace's patch.";
    EXPECT_EQ(resources->bitmapSize("wtrtyl"), Sizei(128, 128));
    EXPECT_EQ(resources->bitmap("wtrtyl").size(), Sizei(256, 256));
    EXPECT_EQ(resources->spriteSize("skeata0"), Sizei(284, 298));
    EXPECT_EQ(resources->sprite("skeata0").size(), Sizei(568, 596));
}

MM6_TEST(VolcanicGround) {
    // Volcanic ground used to sound like dirt, and resting on it costs 4 food.
    goToMap(game, "outb1.odm");
    game.runGameRoutine([&] {
        for (int y = 1; y < 126; y++) {
            for (int x = 1; x < 126; x++) {
                if (pOutdoor->pTerrain.tileDataByGrid({x, y}).textureName != "voltyl")
                    continue;
                pParty->pos = Vec3f((x - 64) * 512 + 256, (64 - y) * 512 - 256, 0);
                pParty->pos.z = pOutdoor->pTerrain.heightByPos(pParty->pos);
                return;
            }
        }
    });
    EXPECT_EQ(pOutdoor->getNumFoodRequiredToRestInCurrentPos(pParty->pos), 4);
    game.pressKey(PlatformKey::KEY_UP);
    game.tick(3);
    game.releaseKey(PlatformKey::KEY_UP);
    EXPECT_TRUE(pParty->currentWalkingSound == SOUND_RunCooledLava || pParty->currentWalkingSound == SOUND_WalkCooledLava)
        << std::to_underlying(pParty->currentWalkingSound);
}

MM6_TEST(StatCondition) {
    // A weak and poisoned character used to keep full stats, because only the weakness counted.
    Character &character = pParty->pCharacters[0];
    character.conditions.resetAll();
    character.conditions.set(CONDITION_WEAK, pParty->GetPlayingTime());
    character.conditions.set(CONDITION_POISON_WEAK, pParty->GetPlayingTime());
    character._stats[ATTRIBUTE_MIGHT] = 100;
    character.sAgeModifier = 0;
    character.inventory.clear();
    EXPECT_EQ(character.GetMajorConditionIdx(), CONDITION_WEAK);
    EXPECT_EQ(character.GetActualMight(), 75);
}

MM6_TEST(StrongerBuff) {
    // A stronger spell used to do nothing while a weaker and longer one was active.
    SpellBuff &bless = pParty->pCharacters[0].pCharacterBuffs[CHARACTER_BUFF_BLESS];
    Time now = pParty->GetPlayingTime();
    EXPECT_TRUE(bless.Apply(now + Duration::fromHours(5), MASTERY_NOVICE, 5, 0, -1));
    EXPECT_TRUE(bless.Apply(now + Duration::fromHours(1), MASTERY_NOVICE, 10, 0, -1));
    EXPECT_EQ(bless.power, 10);
    EXPECT_FALSE(bless.Apply(now + Duration::fromMinutes(30), MASTERY_NOVICE, 10, 0, -1));
}

MM6_TEST(MonsterParalyze) {
    // The Paralyze spell of monsters used to do nothing.
    for (Character &character : pParty->pCharacters) {
        character.conditions.resetAll();
        character.inventory.clear();
        character._stats[ATTRIBUTE_LUCK] = 1;
        character.sResMindBase = 0;
    }
    ASSERT_FALSE(pActors.empty());
    game.runGameRoutine([&] {
        pActors[0].pos = pParty->pos + Vec3f(500, 0, 0);
        AIDirection direction;
        Actor::GetDirectionInfo(Pid(OBJECT_Actor, 0), Pid(OBJECT_Character, 0), &direction, 0);
        Actor::AI_SpellAttack(0, &direction, SPELL_MM6_PARALYZE, ABILITY_SPELL1, CombinedSkillValue(8, MASTERY_MASTER));
    });
    game.tick(10); // The spell flies to the party.
    EXPECT_EQ(std::ranges::count_if(pParty->pCharacters, [](const Character &character) { return character.conditions.has(CONDITION_PARALYZED); }), 1);
}

MM6_TEST(TimersOfVisitedMaps) {
    // Every visit used to start the countdown of the monthly timers again.
    goToMap(game, "oute3.odm");
    unsigned char &well = engine->_persistentVariables.mapVars[70]; // Gold left in a well of New Sorpigal.
    EXPECT_EQ(well, 8);
    well = 0;
    pParty->GetPlayingTime() = Time::fromDays(20);
    goToMap(game, "outd2.odm");
    goToMap(game, "oute3.odm");
    EXPECT_EQ(well, 0);
    goToMap(game, "outd2.odm");
    pParty->GetPlayingTime() = Time::fromDays(29);
    goToMap(game, "oute3.odm");
    EXPECT_EQ(well, 8);
}

MM6_TEST(ArtifactsInUnopenedChests) {
    // Artifacts in chests that nobody opened used to be lost when the map filled up again.
    goToMap(game, "outd2.odm");
    ASSERT_GE(vChests.size(), 2);
    for (int i : {0, 1}) {
        vChests[i].inventory.clear();
        Item artifact;
        artifact.itemId = i == 0 ? ITEM_MM6_ARTIFACT_THOR : ITEM_MM6_ARTIFACT_CONAN;
        vChests[i].inventory.stash(artifact);
        vChests[i].SetInitialized(i == 1);
        pParty->isArtifactGenerated[artifact.itemId] = true;
    }
    goToMap(game, "oute3.odm");
    EXPECT_TRUE(pParty->isArtifactGenerated[ITEM_MM6_ARTIFACT_THOR]);
    pParty->GetPlayingTime() += Duration::fromYears(3);
    goToMap(game, "outd2.odm");
    EXPECT_FALSE(pParty->isArtifactGenerated[ITEM_MM6_ARTIFACT_THOR]);
    EXPECT_TRUE(pParty->isArtifactGenerated[ITEM_MM6_ARTIFACT_CONAN]);
}

MM6_TEST(JumpIntoShopSign) {
    // Jumping at the end of the armor shop's sign in New Sorpigal used to put the party inside the sign, where it got stuck.
    goToMap(game, "oute3.odm");
    game.runGameRoutine([] { pActors.clear(); });
    for (int start = -8800; start < -8700; start += 10) {
        pParty->pos = Vec3f(start, -6580, 161);
        pParty->velocity = Vec3f();
        pParty->_viewYaw = 0;
        game.pressKey(PlatformKey::KEY_UP);
        game.pressKey(PlatformKey::KEY_X);
        game.tick(15);
        game.releaseKey(PlatformKey::KEY_X);
        game.releaseKey(PlatformKey::KEY_UP);
        game.tick(1);
        EXPECT_TRUE(pParty->pos.x < -8624 || std::abs(pParty->pos.y + 6580) > 20) << start << " " << pParty->pos.x << " " << pParty->pos.y;
    }
}

MM6_TEST(HouseMenuHoverHitbox) {
    // House menu options in MM6 used to have hitboxes 6 pixels shorter than the rendered text,
    // so hovering the bottom of a menu label missed it and kept the previous item highlighted.
    game.runGameRoutine([] {
        if (enterHouse(HOUSE_FIRST_WEAPON_SHOP))
            createHouseUI(HOUSE_FIRST_WEAPON_SHOP);
    });
    game.tick(2);
    ASSERT_NE(pDialogueWindow, nullptr);
    ASSERT_GE(pDialogueWindow->pNumPresenceButton, 3);

    int prevBottom = 0;
    for (int i = 0; i < pDialogueWindow->pNumPresenceButton; ++i) {
        int buttonIndex = pDialogueWindow->pStartingPosActiveItem + i;
        GUIButton *button = pDialogueWindow->GetControl(buttonIndex);
        ASSERT_NE(button, nullptr);
        ASSERT_FALSE(button->label.empty());

        int expectedHeight = assets->pFontArrus->CalcTextHeight(button->label, SIDE_TEXT_BOX_WIDTH, 0) + 6;
        EXPECT_EQ(button->rect.h, expectedHeight) << i;
        EXPECT_LE(prevBottom, button->rect.y) << i;
        prevBottom = button->rect.y + button->rect.h;

        // Hover near the bottom-right of the rendered text (both used to be outside the hitbox).
        game.moveMouse(SIDE_TEXT_BOX_POS_X + SIDE_TEXT_BOX_WIDTH - 2, button->rect.y + expectedHeight - 2);
        game.tick(1);
        EXPECT_EQ(pDialogueWindow->pCurrentPosActiveItem, buttonIndex) << i;
    }
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
}

MM6_TEST(CureReach) {
    // Cures used to reach three times further back than their descriptions say.
    Character &character = prepareDrinker();
    pParty->GetPlayingTime() += Duration::fromDays(10);
    for (auto [mastery, age, isCured] : std::initializer_list<std::tuple<Mastery, Duration, bool>>{
        {MASTERY_EXPERT, Duration::fromMinutes(110), true}, {MASTERY_EXPERT, Duration::fromMinutes(130), false},
        {MASTERY_MASTER, Duration::fromHours(47), true}, {MASTERY_MASTER, Duration::fromHours(49), false}}) {
        character.conditions.resetAll();
        character.conditions.set(CONDITION_POISON_WEAK, pParty->GetPlayingTime() - age);
        character.mana = 100;
        character.setSkillValue(SKILL_BODY, CombinedSkillValue(2, mastery));
        game.runGameRoutine([] { pushSpellOrRangedAttack(SPELL_MM6_CURE_POISON, 0, CombinedSkillValue::none(), 0); });
        game.tick(1);
        game.pressAndReleaseButton(BUTTON_LEFT, 50, 420); // The first portrait.
        game.tick(1);
        EXPECT_LT(character.mana, 100);
        EXPECT_EQ(character.conditions.has(CONDITION_POISON_WEAK), !isCured) << age.ticks();
    }
}

MM6_TEST(ResistedWeaponEnchantments) {
    // Magic damage of weapons used to hurt monsters that are immune to it.
    Character &character = prepareDrinker();
    character.inventory.clear();
    character.inventory.equip(ITEM_SLOT_MAIN_HAND, Item(ITEM_MM6_ARTIFACT_ARES));
    character._stats[ATTRIBUTE_ACCURACY] = 500;
    ASSERT_FALSE(pActors.empty());
    for (int resistance : {0, 200}) {
        Actor &monster = pActors[0];
        monster.monsterInfo.resPhysical = 200;
        monster.monsterInfo.resFire = resistance;
        monster.hp = 10000;
        game.runGameRoutine([] {
            for (int i = 0; i < 50; i++)
                Actor::DamageMonsterFromParty(Pid(OBJECT_Character, 0), 0, Vec3f());
        });
        EXPECT_EQ(monster.hp == 10000, resistance == 200) << resistance;
    }
}

MM6_TEST(PotionsWithoutEffect) {
    // Black potions that do nothing used to be lost.
    Character &character = prepareDrinker();
    character.inventory.clear();
    for (int id : {179, 180, 181, 182, 183, 184, 185, 186, 187}) { // Divine cure, divine magic and the essences.
        character.health = character.GetMaxHealth();
        character.mana = character.GetMaxMana();
        for (bool isWasted : {false, true}) {
            pParty->takeHoldingItem();
            pParty->setHoldingItem(Item(static_cast<ItemId>(id)));
            game.runGameRoutine([&] { useItemMm6(&character, 0); });
            EXPECT_EQ(std::to_underlying(pParty->pPickedItem.itemId) == id, isWasted) << id;
        }
    }
}

MM6_TEST(ShopsRefuseBlasters) {
    // Weapon shops used to buy blasters.
    Character &character = prepareDrinker();
    for (auto [itemId, isBought] : {std::pair(ITEM_BLASTER, false), std::pair(static_cast<ItemId>(1), true)}) {
        character.inventory.clear();
        character.inventory.add(Pointi(0, 0), Item(itemId));
        game.runGameRoutine([] {
            if (enterHouse(HOUSE_FIRST_WEAPON_SHOP))
                createHouseUI(HOUSE_FIRST_WEAPON_SHOP);
        });
        game.tick(2);
        ASSERT_NE(pDialogueWindow, nullptr);
        GUIButton *sell = pDialogueWindow->GetControl(pDialogueWindow->pStartingPosActiveItem + 1);
        game.pressAndReleaseButton(BUTTON_LEFT, sell->rect.center());
        game.tick(2);
        int gold = pParty->GetGold();
        game.pressAndReleaseButton(BUTTON_LEFT, packGridTopLeft() + Pointi(16, 16));
        game.tick(2);
        EXPECT_EQ(pParty->GetGold() > gold, isBought);
        EXPECT_EQ(!character.inventory.entry(Pointi(0, 0)), isBought);
        for (int i = 0; i < 2; i++) {
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
            game.tick(2);
        }
    }
}

MM6_TEST(SpriteEdges) {
    // Sprites used to lose the last pixel of every line, the turn-based hand had no outline on its right side.
    RgbaImage hand = engine->resources()->sprite("newhand5");
    ASSERT_EQ(hand.size(), Sizei(24, 43));
    int edgePixels = 0;
    for (int y = 0; y < hand.height(); y++)
        edgePixels += hand[y][hand.width() - 1].a != 0;
    EXPECT_EQ(edgePixels, 15);
}

MM6_TEST(AttackSpell) {
    // Characters can cast a spell instead of attacking, and attack as usual without the mana for it.
    Character &character = prepareDrinker();
    pActors.clear();
    character.inventory.clear();
    character.setSkillValue(SKILL_FIRE, CombinedSkillValue(1, MASTERY_NOVICE));
    character.bHaveSpell[SPELL_MM6_FLAME_ARROW] = true;
    character.lastOpenedSpellbookPage = MAGIC_SCHOOL_FIRE;
    character.mana = 10;

    game.pressAndReleaseKey(PlatformKey::KEY_C);
    game.tick(1);
    ASSERT_EQ(current_screen_type, SCREEN_SPELL_BOOK);
    game.pressGuiButton("SpellBook_Spell1");
    game.tick(1);
    game.pressGuiButton("SpellBook_SetAttackSpell");
    game.tick(1);
    EXPECT_EQ(character.attackSpell, SPELL_MM6_FLAME_ARROW);
    EXPECT_EQ(character.uQuickSpell, SPELL_NONE);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(1);
    EXPECT_EQ(current_screen_type, SCREEN_GAME);

    for (int spellPoints : {10, 0}) {
        character.mana = spellPoints;
        character.timeToRecovery = 0_ticks;
        pParty->setActiveCharacterIndex(0);
        pSpriteObjects.clear();
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick(2);
        EXPECT_EQ(character.mana < spellPoints, spellPoints > 0);
        EXPECT_EQ(pSpriteObjects.empty(), spellPoints == 0) << spellPoints;
        EXPECT_GT(character.timeToRecovery, 0_ticks) << spellPoints;
    }

    game.runGameRoutine([] { quickSaveGame(); });
    character.attackSpell = SPELL_NONE;
    game.runGameRoutine([] { quickLoadGame(); });
    game.tick(10);
    EXPECT_EQ(pParty->pCharacters[0].attackSpell, SPELL_MM6_FLAME_ARROW);
}

static float distanceWalked(EngineController &game, int ticks) {
    Vec3f start = pParty->pos;
    game.tick(ticks);
    return (pParty->pos - start).length();
}

MM6_TEST(AutoRun) {
    // One key starts moving forward, and moving by hand stops it.
    prepareDrinker();
    pActors.clear();
    EXPECT_EQ(distanceWalked(game, 5), 0);
    game.pressAndReleaseKey(PlatformKey::KEY_F3);
    EXPECT_GT(distanceWalked(game, 5), 0);
    game.pressAndReleaseKey(PlatformKey::KEY_DOWN);
    game.tick(10); // The party slows down.
    EXPECT_EQ(distanceWalked(game, 5), 0);
}

MM6_TEST(DoubleSpeed) {
    // The game can run twice as fast.
    prepareDrinker();
    pActors.clear();
    Duration start = gameTimer->time();
    game.tick(10);
    Duration normal = gameTimer->time() - start;

    game.pressAndReleaseKey(PlatformKey::KEY_F4);
    game.tick(1);
    EXPECT_EQ(engine->_statusBar->get(), localization->str(LSTR_DOUBLE_SPEED));
    start = gameTimer->time();
    game.tick(10);
    EXPECT_EQ(gameTimer->time() - start, normal * 2);

    game.pressAndReleaseKey(PlatformKey::KEY_F4);
    game.tick(1);
    start = gameTimer->time();
    game.tick(10);
    EXPECT_EQ(gameTimer->time() - start, normal);
}

static void turnWheel(EngineController &game, int angle) {
    std::unique_ptr<PlatformWheelEvent> event = std::make_unique<PlatformWheelEvent>();
    event->type = EVENT_MOUSE_WHEEL;
    event->window = ::application->window();
    event->angleDelta = Pointi(0, angle);
    game.postEvent(std::move(event));
}

MM6_TEST(MouseWheelFlight) {
    // The mouse wheel flies up and down, but only with the spell.
    prepareDrinker().mana = 100;
    pActors.clear();
    auto climb = [&](int angle) {
        float start = pParty->pos.z;
        turnWheel(game, angle);
        game.tick(5);
        return pParty->pos.z - start;
    };

    EXPECT_EQ(climb(240), 0);
    pParty->pPartyBuffs[PARTY_BUFF_FLY].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_MASTER, 5, 0, 0);
    EXPECT_GT(climb(240), 10);
    EXPECT_LT(climb(-120), -10);
}

MM6_TEST(MouseWheelScrolls) {
    // The mouse wheel did nothing in books and lists.
    goToMap(game, "oute3.odm");
    game.runGameRoutine([] {
        for (int i = 0; i < 9; i++)
            doSavegame("", fmt::format("{}", i));
    });
    game.pressAndReleaseKey(PlatformKey::KEY_M);
    game.tick(2);
    int zoom = viewparams->uMapBookMapZoom;
    turnWheel(game, 60);
    game.tick(1);
    EXPECT_EQ(viewparams->uMapBookMapZoom, zoom);
    turnWheel(game, 60); // Touchpads scroll by less than a notch at a time.
    game.tick(1);
    EXPECT_EQ(viewparams->uMapBookMapZoom, zoom * 2);
    turnWheel(game, -120);
    game.tick(1);
    EXPECT_EQ(viewparams->uMapBookMapZoom, zoom);

    game.goToGame();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(1);
    game.pressGuiButton("GameMenu_LoadGame");
    game.tick(2);
    auto topSlot = [&] {
        game.pressGuiButton("LoadMenu_Slot0");
        game.tick(1);
        return saveLoadMenu()->selectedSlot().fileName;
    };
    std::string first = topSlot(); // The list starts at the last save, so there is more above.
    turnWheel(game, 120);
    game.tick(1);
    EXPECT_NE(topSlot(), first);
    turnWheel(game, -120);
    game.tick(1);
    EXPECT_EQ(topSlot(), first);
}

static void goToPeacefulMap(EngineController &game, const std::string &name) {
    goToMap(game, name);
    pActors.clear();
    pSpriteObjects.clear(); // Arrows in flight still name the monsters that shot them.
}

MM6_TEST(QuickKeysChangeScreens) {
    // Opening a book right after the inventory crashed.
    for (PlatformKey key : {PlatformKey::KEY_M, PlatformKey::KEY_Q, PlatformKey::KEY_R, PlatformKey::KEY_Z}) {
        for (int ticks = 0; ticks < 3; ticks++) {
            game.pressAndReleaseKey(PlatformKey::KEY_I);
            game.tick(ticks);
            game.pressAndReleaseKey(key);
            game.tick(3);
            game.goToGame();
        }
    }
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
}

MM6_TEST(ItemsNeedSomebodyReady) {
    // Right-clicking a portrait with an item on the mouse crashed while the whole party was recovering.
    goToPeacefulMap(game, "d01.blv");
    for (int i = 0; i < 4; i++) {
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick(1);
    }
    pParty->pPickedItem.itemId = static_cast<ItemId>(164); // Potion of cure wounds.
    ASSERT_FALSE(pParty->hasActiveCharacter());
    game.pressAndReleaseButton(BUTTON_RIGHT, 60, 420);
    game.tick(2);
    EXPECT_EQ(pParty->pPickedItem.itemId, static_cast<ItemId>(164));
}

MM6_TEST(WheelWhileTheSaveMenuCloses) {
    // Turning the mouse wheel while the save menu closed crashed the game.
    goToMap(game, "oute3.odm");
    for (int ticks = 0; ticks < 3; ticks++) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick(1);
        game.pressGuiButton("GameMenu_SaveGame");
        game.tick(2);
        game.pressAndReleaseButton(BUTTON_LEFT, pBtnCancel->rect.center());
        game.tick(ticks);
        turnWheel(game, -240);
        game.tick(3);
        EXPECT_EQ(current_screen_type, SCREEN_MENU);
        game.goToGame();
    }
}

MM6_TEST(QuittingEndsTurnBasedMode) {
    // Quitting a fight in turn-based mode left its monsters behind, and creating a new party crashed.
    goToMap(game, "d01.blv");
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick(1);
    ASSERT_TRUE(pParty->bTurnBasedModeOn);
    game.goToMainMenu();
    EXPECT_TRUE(pTurnEngine->pQueue.empty());
    game.startNewGame();
    EXPECT_FALSE(pParty->bTurnBasedModeOn);
}

MM6_TEST(SlidingDoesNotLeaveTheMap) {
    // On a steep hill at the edge of a map the party slid over the edge, and the question came back after every "no".
    goToPeacefulMap(game, "outd3.odm");
    pParty->pos = Vec3f(-4500, 22525, 2895);
    game.tick(20);
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_EQ(pParty->pos.y, maxPartyAxisDistance);
}

MM6_TEST(LoadingASleepingParty) {
    // Loading a save crashed if nobody in it could act.
    goToPeacefulMap(game, "d01.blv");
    for (Character &character : pParty->pCharacters)
        character.conditions.set(CONDITION_PARALYZED, pParty->GetPlayingTime());
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick(3);
    game.pressAndReleaseKey(PlatformKey::KEY_F9);
    game.skipLoadingScreen();
    game.tick(3);
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_TRUE(pParty->pCharacters[0].conditions.has(CONDITION_PARALYZED));
    EXPECT_FALSE(pParty->hasActiveCharacter());
}

MM6_TEST(AutoRunStopsAtTheEdge) {
    // With auto-run on, the question at the edge of a map came back right after "no".
    goToPeacefulMap(game, "oute3.odm");
    pParty->pos = Vec3f(-22300, 0, 1330);
    pParty->_viewYaw = 1024;
    game.pressAndReleaseKey(PlatformKey::KEY_F3);
    for (int i = 0; i < 100 && current_screen_type != SCREEN_CHANGE_LOCATION; i++)
        game.tick(1);
    ASSERT_EQ(current_screen_type, SCREEN_CHANGE_LOCATION);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(20);
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
}

MM6_TEST(SaveListsTakeKeys) {
    // Saves could only be picked with the mouse.
    goToMap(game, "oute3.odm");
    game.runGameRoutine([] {
        for (int i = 0; i < 9; i++) {
            pParty->SetGold(1000 + i);
            doSavegame("", fmt::format("{}", i));
        }
    });
    auto press = [&](PlatformKey key) {
        game.pressAndReleaseKey(key);
        game.tick(1);
    };

    press(PlatformKey::KEY_ESCAPE);
    game.pressGuiButton("GameMenu_LoadGame");
    game.tick(2);
    EXPECT_EQ(saveLoadMenu()->selectedSlot().header.name, "8");
    for (int i = 0; i < 20; i++)
        press(PlatformKey::KEY_UP);
    EXPECT_EQ(&saveLoadMenu()->selectedSlot(), &saveLoadMenu()->slots().front());
    press(PlatformKey::KEY_DOWN);
    EXPECT_EQ(saveLoadMenu()->selectedSlot().header.name, "1");
    press(PlatformKey::KEY_RETURN);
    game.skipLoadingScreen();
    EXPECT_EQ(pParty->GetGold(), 1001);

    press(PlatformKey::KEY_ESCAPE);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(2);
    const SavegameSlot *slot = &saveLoadMenu()->slots().front();
    for (int i = 0; i < 20; i++)
        press(PlatformKey::KEY_UP);
    press(PlatformKey::KEY_RETURN); // Starts to type the name of the new save.
    game.tick(1);
    press(PlatformKey::KEY_X);
    press(PlatformKey::KEY_DOWN);
    EXPECT_EQ(&saveLoadMenu()->selectedSlot(), slot);
    press(PlatformKey::KEY_RETURN);
    game.tick(3);
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
}

MM6_TEST(RecoveringCharacters) {
    // A recovering character can be selected, but the attack comes from somebody who is ready.
    prepareDrinker();
    pActors.clear();
    pParty->pCharacters[1].timeToRecovery = Duration::fromRealtimeSeconds(1000);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_2);
    game.tick(1);
    EXPECT_EQ(pParty->activeCharacterIndex(), 1);

    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick(1);
    EXPECT_EQ(std::ranges::count_if(pParty->pCharacters, [](const Character &character) { return !!character.timeToRecovery; }), 2);
}

MM6_TEST(RightButtonClosesDialogs) {
    // The right mouse button can close a house, but it has to be turned on.
    goToMap(game, "oute3.odm");
    prepareDrinker();
    for (bool isOn : {false, true}) {
        engine->config->settings.ExitDialogsWithRightButton.setValue(isOn);
        game.runGameRoutine([] { ASSERT_TRUE(enterHouse(HouseId(1))); createHouseUI(HouseId(1)); });
        game.tick(2);
        ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
        game.pressAndReleaseButton(BUTTON_RIGHT, 200, 200);
        game.tick(2);
        EXPECT_EQ(current_screen_type, isOn ? SCREEN_GAME : SCREEN_HOUSE);
        if (!isOn) {
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
            game.tick(2);
        }
    }
}

MM6_TEST(SpritesSeenFromAbove) {
    // Sprites looked too short from above.
    prepareDrinker();
    auto heightFactors = [&](int pitch) {
        std::vector<float> result;
        game.runGameRoutine([&] { pParty->_viewPitch = pitch; });
        game.tick(1);
        for (const RenderBillboard &billboard : std::span(pBillboardRenderList).first(uNumBillboardsToDraw))
            result.push_back(billboard.screenspace_projection_factor.y / billboard.screenspace_projection_factor.x);
        return result;
    };

    for (float factor : heightFactors(0))
        EXPECT_FLOAT_EQ(factor, 1);
    EXPECT_GT(std::ranges::max(heightFactors(-128)), 1.01f);
}

MM6_TEST(PaperDollAtChests) {
    // Characters can put on what they found without leaving the chest.
    goToMap(game, "oute3.odm");
    Character &character = prepareDrinker();
    character.inventory.clear();
    game.runGameRoutine([] { ASSERT_TRUE(Chest::open(0, Pid())); });
    game.tick(1);
    ASSERT_EQ(current_screen_type, SCREEN_CHEST);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
    game.tick(1);
    ASSERT_EQ(current_screen_type, SCREEN_CHEST_INVENTORY);

    character.setSkillValue(SKILL_LEATHER, CombinedSkillValue::novice());
    auto ids = pItemTable->items.indices();
    ItemId armor = *std::ranges::find_if(ids, [](ItemId id) { return pItemTable->items[id].skill == SKILL_LEATHER; });
    pParty->setHoldingItem(Item(armor));
    game.pressAndReleaseButton(BUTTON_LEFT, 560, 180);
    game.tick(1);
    EXPECT_TRUE(character.inventory.entry(ITEM_SLOT_ARMOUR));

    game.pressAndReleaseButton(BUTTON_LEFT, 615, 315);
    game.tick(1);
    EXPECT_TRUE(bRingsShownInCharScreen);
    game.pressAndReleaseButton(BUTTON_LEFT, 590, 315);
    game.tick(1);
    EXPECT_FALSE(bRingsShownInCharScreen);
}

MM6_TEST(ShooterMode) {
    // The mouse buttons shoot straight ahead in fight mode, and work as usual out of it.
    Character &character = prepareDrinker();
    character.inventory.clear();
    character.setSkillValue(SKILL_FIRE, CombinedSkillValue(1, MASTERY_NOVICE));
    character.bHaveSpell[SPELL_MM6_FLAME_ARROW] = true;
    character.uQuickSpell = SPELL_MM6_FLAME_ARROW;
    character.mana = 10;
    engine->config->settings.ShooterMode.setValue(true);
    game.pressAndReleaseKey(PlatformKey::KEY_F10); // Mouse look.
    game.tick(1);

    auto rightClick = [&] {
        pSpriteObjects.clear();
        character.timeToRecovery = 0_ticks;
        pParty->setActiveCharacterIndex(0);
        game.pressButton(BUTTON_RIGHT, 0, 0);
        game.tick(1);
        bool isPopup = isHoldingMouseRightButton();
        game.releaseButton(BUTTON_RIGHT, 0, 0);
        game.tick(1);
        return isPopup;
    };

    EXPECT_TRUE(rightClick());
    EXPECT_TRUE(pSpriteObjects.empty());

    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick(1);
    EXPECT_TRUE(keyboardInputHandler->isShooting());
    EXPECT_FALSE(character.timeToRecovery);

    EXPECT_FALSE(rightClick());
    ASSERT_EQ(pSpriteObjects.size(), 1);
    EXPECT_EQ(pSpriteObjects[0].uFacing, pParty->_viewYaw);
    EXPECT_FALSE(pSpriteObjects[0].spell_target_pid);

    character.timeToRecovery = 0_ticks;
    pParty->setActiveCharacterIndex(0);
    game.pressAndReleaseButton(BUTTON_LEFT, 0, 0);
    game.tick(1);
    EXPECT_TRUE(character.timeToRecovery);

    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick(1);
    EXPECT_FALSE(keyboardInputHandler->isShooting());
}

MM6_TEST(MouseLookInMainMenu) {
    // The mouse was stuck in the main menu after quitting a game with mouse look on.
    prepareDrinker();
    game.pressAndReleaseButton(BUTTON_MIDDLE, 0, 0);
    game.tick(1);
    EXPECT_EQ(mouse->_mouseLook, Io::Mouse::Enabled);
    game.goToMainMenu();
    game.tick(2);
    EXPECT_EQ(mouse->_mouseLook, Io::Mouse::Suspended);
    game.pressAndReleaseKey(PlatformKey::KEY_F10);
    game.tick(1);
    EXPECT_EQ(mouse->_mouseLook, Io::Mouse::Suspended);
}

MM6_TEST(SomebodyTalksWhileRecovering) {
    // Walking up to somebody who starts to talk crashed while the whole party was recovering.
    goToMap(game, "d03.blv");
    for (Actor &actor : pActors)
        actor.aiState = Removed;
    game.tick(1);
    for (int i = 0; i < 4; i++) {
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick(1);
    }
    ASSERT_FALSE(pParty->hasActiveCharacter());
    pParty->pos = Vec3f(-1280, 1280, 1);
    game.pressKey(PlatformKey::KEY_UP);
    game.tick(3);
    game.releaseKey(PlatformKey::KEY_UP);
    EXPECT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
}

MM6_TEST(MouseLookFlight) {
    // With mouse look, the party flies where it looks.
    prepareDrinker().mana = 100;
    pActors.clear();
    pParty->pPartyBuffs[PARTY_BUFF_FLY].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_MASTER, 5, 0, 0);
    game.pressKey(PlatformKey::KEY_PAGEUP);
    game.tick(10);
    game.releaseKey(PlatformKey::KEY_PAGEUP);
    game.tick(1);
    ASSERT_TRUE(pParty->bFlying);

    auto climb = [&](int pitch) {
        game.runGameRoutine([&] { pParty->_viewPitch = pitch; });
        float start = pParty->pos.z;
        game.pressKey(PlatformKey::KEY_UP);
        game.tick(3);
        game.releaseKey(PlatformKey::KEY_UP);
        game.tick(1);
        return pParty->pos.z - start;
    };

    EXPECT_LT(std::abs(climb(200)), 10); // Only bobbing without mouse look.
    game.pressAndReleaseKey(PlatformKey::KEY_F10);
    game.tick(1);
    EXPECT_GT(climb(200), 10);
    EXPECT_LT(climb(-200), -10);
}

MM6_TEST(WimpsFightUntilHurt) {
    // Goblins and other monsters with the lowest courage fled as soon as they saw the party.
    prepareDrinker();
    auto position = std::ranges::find_if(pActors, [](const Actor &actor) {
        return actor.monsterInfo.aiType == MONSTER_AI_WIMP && pMonsterStats->infos[actor.monsterId].hostilityType == HOSTILITY_LONG;
    });
    ASSERT_NE(position, pActors.end());
    Actor &goblin = *position;
    for (Actor &actor : pActors)
        if (&actor != &goblin)
            actor.aiState = Removed;

    for (bool isTurnBased : {false, true}) {
        for (bool isHurt : {false, true}) {
            goblin.monsterInfo.hostilityType = HOSTILITY_LONG;
            goblin.monsterInfo.hp = 100;
            goblin.hp = isHurt ? 39 : 41;
            goblin.pos = pParty->pos + Vec3f::fromPolar(800, pParty->_viewYaw, 0);
            goblin.aiState = Standing;
            goblin.currentActionLength = 0_ticks;
            goblin.attributes = ActorAttributes(ACTOR_HOSTILE) | ACTOR_ACTIVE | ACTOR_NEARBY;
            if (isTurnBased) {
                game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
                game.tick(1);
                ASSERT_TRUE(pParty->bTurnBasedModeOn);
            }

            bool hasFled = false;
            for (int i = 0; i < 40; i++) {
                game.tick(1);
                hasFled |= goblin.aiState == Fleeing;
            }
            EXPECT_EQ(hasFled, isHurt) << isTurnBased;

            if (isTurnBased) {
                game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
                game.tick(5);
                ASSERT_FALSE(pParty->bTurnBasedModeOn);
            }
        }
    }
}

MM6_TEST(SpellTrailsFade) {
    // The trails of spells hung in the air until the party left the map.
    Character &character = prepareDrinker();
    pActors.clear();
    character.setSkillValue(SKILL_FIRE, CombinedSkillValue(1, MASTERY_NOVICE));
    character.bHaveSpell[SPELL_MM6_FIRE_BOLT] = true;
    character.uQuickSpell = SPELL_MM6_FIRE_BOLT;
    character.mana = 50;
    auto particleCount = [] {
        return std::ranges::count_if(engine->particle_engine->pParticles, [](const Particle &particle) { return particle.type != ParticleType_Invalid; });
    };

    game.pressAndReleaseKey(PlatformKey::KEY_S);
    game.tick(5);
    EXPECT_GT(particleCount(), 0);
    game.tick(200); // The bolt flies away and its trail burns out.
    EXPECT_EQ(particleCount(), 0);
}

MM6_TEST(CrashReports) {
    // Every crash should add a line to the list and leave a report with the place in the game.
    prepareDrinker();
    writeCrashReport("first", "#0 0x01 in abort at /usr/lib/system/libsystem_c.dylib\n#1 0x02 in openDoor(int) at /game/OpenEnroth");
    writeCrashReport("second", "");

    std::string list(ufs->read("crashes/crashes.md").str());
    EXPECT_TRUE(list.contains("UTC, first in openDoor(int) [crash_")) << list;
    EXPECT_TRUE(list.contains("UTC, second [crash_")) << list;

    std::string report(ufs->read(Path("crashes") / std::ranges::min(ufs->ls("crashes")).name).str());
    EXPECT_TRUE(report.contains("Map: oute3.odm")) << report;
    EXPECT_TRUE(report.contains("Screen: SCREEN_GAME")) << report;
}

MM6_TEST(ChestsKeepTheBestItems) {
    // Valuable items went missing under cheap ones when a chest was too small for everything in it.
    Chest &chest = vChests[0];
    auto ids = pItemTable->items.indices();
    auto itemOfSize = [&](Sizei size) { return *std::ranges::find_if(ids, [&](ItemId id) { return isRegular(id) && Item(id).inventorySize() == size; }); };
    ItemId big = itemOfSize({2, 4});
    ItemId small = itemOfSize({1, 1});
    Sizei grid = chest.inventory.gridSize();
    int bigCount = (grid.w / 2) * (grid.h / 4);
    auto buriedCount = [&] {
        return std::ranges::count_if(chest.inventory.entries(), [](const auto &entry) { return entry.zone() == INVENTORY_ZONE_STASH; });
    };

    for (int i = 0; i < 20; i++) {
        // Everything fits, but only when the big items are next to each other.
        chest.inventory.clear();
        for (int j = 0; j < bigCount; j++)
            chest.inventory.stash(Item(big));
        for (int j = 0; j < 4; j++)
            chest.inventory.stash(Item(small));
        Chest::PlaceItems(0);
        EXPECT_EQ(buriedCount(), 0);

        chest.inventory.clear();
        for (int j = 0; j < grid.w * grid.h; j++)
            chest.inventory.stash(Item(small));
        chest.inventory.stash(Item(big));
        Chest::PlaceItems(0);
        EXPECT_EQ(buriedCount(), 8);
        EXPECT_TRUE(std::ranges::any_of(chest.inventory.entries(), [&](const auto &entry) { return entry->itemId == big && entry.zone() == INVENTORY_ZONE_GRID; }));
    }
}

MM6_TEST(AlwaysStrafe) {
    // The turn keys can strafe, and turn while Ctrl is held.
    prepareDrinker();
    pActors.clear();
    for (bool isStrafing : {false, true}) {
        engine->config->settings.AlwaysStrafe.setValue(isStrafing);
        for (bool isCtrl : {false, true}) {
            int yaw = pParty->_viewYaw;
            Vec3f start = pParty->pos;
            if (isCtrl)
                game.pressKey(PlatformKey::KEY_CONTROL);
            game.pressKey(PlatformKey::KEY_LEFT);
            game.tick(3);
            game.releaseKey(PlatformKey::KEY_LEFT);
            if (isCtrl)
                game.releaseKey(PlatformKey::KEY_CONTROL);
            game.tick(10); // The party slows down.
            EXPECT_EQ(pParty->_viewYaw != yaw, isStrafing == isCtrl) << isStrafing << isCtrl;
            EXPECT_EQ((pParty->pos.xy() - start.xy()).length() > 1, isStrafing != isCtrl) << isStrafing << isCtrl;
        }
    }
}

MM6_TEST(TurnBasedSpeed) {
    // Both parts of a turn can run faster than the rest of the game.
    prepareDrinker();
    pActors.clear();
    game.tick(1);
    engine->config->settings.TurnBasedMonsterSpeed.setValue(2.0f);
    engine->config->settings.TurnBasedPartySpeed.setValue(3.0f);
    int normal = 13; // Ticks in a frame, some frames have 12.

    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick(1);
    ASSERT_TRUE(pParty->bTurnBasedModeOn);
    ASSERT_EQ(pTurnEngine->turn_stage, TE_WAIT);
    EXPECT_NEAR(gameTimer->dt().ticks(), normal * 2, 2);
    game.tick(10);
    ASSERT_EQ(pTurnEngine->turn_stage, TE_ATTACK);
    EXPECT_NEAR(gameTimer->dt().ticks(), normal * 3, 3);
}

MM6_TEST(PaperDollInOpenedChest) {
    // The paper doll can show up as soon as the chest opens.
    goToMap(game, "oute3.odm");
    prepareDrinker();
    for (int setting : {0, 1, 2}) {
        engine->config->settings.PaperDollInChests.setValue(setting);
        game.runGameRoutine([] { ASSERT_TRUE(Chest::open(0, Pid())); });
        game.tick(1);
        ASSERT_EQ(current_screen_type, SCREEN_CHEST);
        EXPECT_EQ(isPaperDollShownAtChest(), setting == 2);
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick(1);
        ASSERT_EQ(current_screen_type, SCREEN_GAME);
    }
}

MM6_TEST(MouseLookVerticalSensitivity) {
    // Looking up and down has a speed of its own.
    prepareDrinker();
    pActors.clear();
    game.pressAndReleaseKey(PlatformKey::KEY_F10);
    game.tick(1);
    auto look = [&](Pointi movement) {
        pParty->_viewPitch = 0;
        pParty->_viewYaw = 1024;
        game.runGameRoutine([&] { mouse->DoMouseLook(movement); });
        return Pointi(1024 - pParty->_viewYaw, -pParty->_viewPitch);
    };
    Pointi normal = look({40, 40});
    ASSERT_GT(normal.y, 0);
    engine->config->settings.MouseLookVerticalSensitivity.setValue(2.0f);
    EXPECT_EQ(look({40, 40}), Pointi(normal.x, normal.y * 2));
}

MM6_TEST(DeathMovie) {
    // The movie about the death of the party can be turned off.
    TestCallObserver observer;
    EngineCallObserver *previousObserver = std::exchange(engine->callObserver, &observer);
    observer.setEnabled(true);
    auto movies = observer.record<std::string>(CALL_PLAY_MOVIE);
    for (bool isShown : {false, true}) {
        engine->config->settings.DeathMovie.setValue(isShown);
        int deaths = pParty->uNumDeaths;
        for (Character &character : pParty->pCharacters)
            character.SetCondition(CONDITION_DEAD, false);
        game.tick(20);
        EXPECT_EQ(pParty->uNumDeaths, deaths + 1);
        EXPECT_EQ(std::ranges::contains(movies(), "losegame"), isShown);
    }
    engine->callObserver = previousObserver;
}

MM6_TEST(ItemsOfDeadCharacters) {
    // A dead character can't tell anything about an item, unless the player wants to know anyway.
    Character &character = prepareDrinker();
    character.inventory.clear();
    character.inventory.add(Pointi(0, 0), Item(ItemId(1)));
    TestCallObserver observer;
    EngineCallObserver *previousObserver = std::exchange(engine->callObserver, &observer);
    observer.setEnabled(true);
    auto messages = observer.record<std::string>(CALL_DRAW_MESSAGE_BOX);

    game.pressAndReleaseKey(PlatformKey::KEY_I);
    game.tick(1);
    character.SetCondition(CONDITION_DEAD, false);
    for (bool isShown : {false, true}) {
        engine->config->settings.DeadCharacterShowsItemInfo.setValue(isShown);
        game.pressButton(BUTTON_RIGHT, 20, 30);
        game.tick(1);
        game.releaseButton(BUTTON_RIGHT, 20, 30);
        game.tick(1);
        AccessibleVector<std::string> texts = messages();
        ASSERT_EQ(texts.size(), 1);
        EXPECT_EQ(texts[0].empty(), isShown); // The window with the item draws its text on its own.
    }
    engine->callObserver = previousObserver;
}

MM6_TEST(ItemsFindAPlaceInThePack) {
    // An item that didn't fit under the mouse stayed in the hand, even with free space in the pack.
    Character &character = prepareDrinker();
    auto ids = pItemTable->items.indices();
    ItemId big = *std::ranges::find_if(ids, [](ItemId id) { return isRegular(id) && Item(id).inventorySize() == Sizei(2, 4); });
    game.pressAndReleaseKey(PlatformKey::KEY_I);
    game.tick(2);
    auto place = [&](Pointi cell) {
        pParty->setHoldingItem(Item(big));
        game.pressAndReleaseButton(BUTTON_LEFT, 14 + 32 * cell.x + 4, 17 + 32 * cell.y + 4);
        game.tick(1);
        return pParty->pPickedItem.itemId == ITEM_NULL;
    };

    ASSERT_EQ(current_screen_type, SCREEN_CHARACTERS);
    character.inventory.clear();
    EXPECT_TRUE(place({5, 8})); // Too close to the bottom.
    EXPECT_TRUE(character.inventory.entry(Pointi(0, 0)));
    EXPECT_TRUE(place({6, 2}));
    EXPECT_TRUE(character.inventory.entry(Pointi(6, 2)));
    EXPECT_TRUE(place({5, 0})); // Overlaps the item before.
    EXPECT_EQ(character.inventory.size(), 3);

    while (character.inventory.canAdd(Sizei(1, 1)))
        character.inventory.add(Item(*std::ranges::find_if(ids, [](ItemId id) { return isRegular(id) && Item(id).inventorySize() == Sizei(1, 1); })));
    character.inventory.take(character.inventory.entry(Pointi(13, 8)));
    EXPECT_FALSE(place({13, 8})); // No room at all.
    EXPECT_EQ(pParty->pPickedItem.itemId, big);
}

static Actor *findMonster(MonsterId id) {
    auto pos = std::ranges::find(pActors, id, [](const Actor &actor) { return actor.monsterInfo.id; });
    return pos == pActors.end() ? nullptr : &*pos;
}

static void killMonster(EngineController &game, MonsterId id) {
    Actor *actor = findMonster(id);
    ASSERT_NE(actor, nullptr);
    game.runGameRoutine([&] { Actor::Die(actor->id); });
    game.tick(3);
}

MM6_TEST(OracleOpensTheControlCenter) {
    // The way from the Oracle to the Control Center was missing, so the main story could not be finished.
    goToMap(game, "oracle.blv");
    drink(game, 3);
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    EXPECT_EQ(houseNpcs.size(), 1);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);

    pParty->_questBits.set(QBIT_MM6_CONTROL_CENTER_OPEN);
    drink(game, 3);
    ASSERT_EQ(houseNpcs.size(), 2);
    game.pressGuiButton("House_Npc1");
    game.tick(2);
    game.pressGuiButton("House_ExitNo");
    game.tick(2);
    EXPECT_EQ(current_screen_type, SCREEN_HOUSE);
    game.pressGuiButton("House_Npc1");
    game.tick(2);
    game.pressGuiButton("House_ExitYes");
    game.tick(30); // The loading screen takes some frames.
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_EQ(pMapTable->pInfos[engine->_mm6MapId].fileName, "sci-fi.blv");
}

MM6_TEST(HousesLeadToTheSewers) {
    for (auto [house, x, y] : {std::tuple(286, 4234, 13224), {290, 7557, -4224}, {316, -8171, -7633}, {323, -6575, 13740}, {331, 8853, 764}, {528, 8316, 5128}}) {
        goToMap(game, "outc2.odm");
        game.runGameRoutine([&] {
            ASSERT_TRUE(enterHouse(static_cast<HouseId>(house)));
            createHouseUI(static_cast<HouseId>(house));
        });
        game.tick(2);
        if (houseNpcs.size() > 1) {
            game.pressGuiButton(fmt::format("House_Npc{}", houseNpcs.size() - 1));
            game.tick(2);
        }
        game.pressGuiButton("House_ExitYes");
        game.tick(30); // The loading screen takes some frames.
        EXPECT_EQ(pMapTable->pInfos[engine->_mm6MapId].fileName, "sewer.blv") << house;
        EXPECT_NEAR(pParty->pos.x, x, 32) << house;
        EXPECT_NEAR(pParty->pos.y, y, 32) << house;
    }
}

MM6_TEST(HiveIsWonWithTheRitual) {
    // Destroying the reactor did nothing, so the game could not be finished.
    goToMap(game, "hive.blv");
    pParty->pCharacters[1].inventory.add(Item(ITEM_MM6_RITUAL_OF_THE_VOID));
    size_t firstDevil = pActors.size();
    pParty->pCharacters[0].conditions.set(CONDITION_DEAD, pParty->GetPlayingTime());

    killMonster(game, MONSTER_MM6_REACTOR);
    EXPECT_TRUE(pParty->_questBits[QBIT_MM6_REACTOR_DESTROYED]);
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_NEAR(pParty->pos.x, 3328, 64);
    EXPECT_NEAR(pParty->pos.y, 25920, 64);
    EXPECT_FALSE(pParty->pCharacters[0].conditions.hasAny({CONDITION_DEAD}));
    std::map<std::string, int> devils;
    for (size_t i = firstDevil; i < pActors.size(); i++)
        devils[pMonsterStats->infos[pActors[i].monsterInfo.id].internalName]++;
    EXPECT_EQ(devils, (std::map<std::string, int>{{"DemonFlyC", 7}, {"DemonC", 9}}));

    killMonster(game, MONSTER_MM6_DEMON_QUEEN);
    EXPECT_TRUE(pParty->_questBits[QBIT_MM6_QUEEN_KILLED]);
    drink(game, 60);
    game.tick(3);
    EXPECT_TRUE(pParty->_questBits[QBIT_MM6_WORLD_SAVED]);
    EXPECT_EQ(current_screen_type, SCREEN_GAMEOVER_WINDOW);
}

MM6_TEST(HiveIsLostWithoutTheRitual) {
    goToMap(game, "hive.blv");
    killMonster(game, MONSTER_MM6_REACTOR);
    EXPECT_FALSE(pParty->_questBits[QBIT_MM6_REACTOR_DESTROYED]);
    EXPECT_EQ(current_screen_type, SCREEN_GAMEOVER_WINDOW);
}

MM6_TEST(LeavingTheHiveTooEarlyLosesTheGame) {
    goToMap(game, "hive.blv");
    pParty->pCharacters[1].inventory.add(Item(ITEM_MM6_RITUAL_OF_THE_VOID));
    killMonster(game, MONSTER_MM6_REACTOR);
    engine->_pendingTransition = MapDestination(pMapTable->GetMapInfo("oute3.odm"), MAP_START_POINT_PARTY);
    uGameState = GAME_STATE_CHANGE_LOCATION;
    game.tick(3);
    EXPECT_EQ(current_screen_type, SCREEN_GAMEOVER_WINDOW);
}

MM6_TEST(NicolaiRunsAwayAtNight) {
    // Nicolai stayed with the party forever.
    prepareDrinker();
    game.runGameRoutine([] { runEvent(EvtContext(EVT_SOURCE_GLOBAL, 18)); });
    EXPECT_TRUE(pNPCStats->pNPCData[13].Hired());
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick(3);
    EXPECT_EQ(current_screen_type, SCREEN_REST);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(3);
    EXPECT_FALSE(pNPCStats->pNPCData[13].Hired());
    EXPECT_FALSE(pParty->_questBits[QBIT_MM6_NICOLAI_IN_PARTY]);
    EXPECT_EQ(current_screen_type, SCREEN_BRANCHLESS_NPC_DIALOG);
}

static bool everyoneHas(int award) {
    return std::ranges::all_of(pParty->pCharacters, [&](const Character &character) { return character._achievedAwardsBits[static_cast<AwardId>(award)]; });
}

// Opens a house, turns to a person and picks the topics one after another.
static void ask(EngineController &game, int house, int npc, std::initializer_list<int> topics) {
    game.runGameRoutine([&] {
        pParty->GetPlayingTime() = Time::fromDays(pParty->GetPlayingTime().toDays()) + Duration::fromHours(12);
        ASSERT_TRUE(enterHouse(static_cast<HouseId>(house))) << house;
        createHouseUI(static_cast<HouseId>(house));
    });
    game.tick(3);
    for (int topic : topics) {
        SCOPED_TRACE(fmt::format("house {} person {} topic {}", house, npc, topic));
        ASSERT_TRUE(window_SpeakInHouse);
        NPCData *person = &pNPCStats->pNPCData[npc];
        auto pos = std::ranges::find(houseNpcs, person, &HouseNpcDesc::npc);
        ASSERT_NE(pos, houseNpcs.end());
        if (houseNpcs.size() > 1 && currentHouseNpc == -1) {
            game.pressGuiButton(fmt::format("House_Npc{}", pos - houseNpcs.begin()));
            game.tick(2);
        }
        std::array<unsigned, 6> ids = {person->dialogue_1_evt_id, person->dialogue_2_evt_id, person->dialogue_3_evt_id,
                                  person->dialogue_4_evt_id, person->dialogue_5_evt_id, person->dialogue_6_evt_id};
        auto line = std::ranges::find(ids, static_cast<unsigned>(topic));
        ASSERT_NE(line, ids.end());
        game.runGameRoutine([&] { selectHouseNPCDialogueOption(static_cast<DialogueId>(std::to_underlying(DIALOGUE_SCRIPTED_LINE_1) + (line - ids.begin()))); });
        game.tick(3);
        EXPECT_FALSE(current_npc_text.empty());
    }
}

static void leaveHouse(EngineController &game) {
    for (int i = 0; i < 4 && current_screen_type != SCREEN_GAME; i++) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick(3);
    }
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

// Runs a map event and takes everything out of the chest, if it opens one.
static void take(EngineController &game, const std::string &map, int event, int item) {
    SCOPED_TRACE(fmt::format("{} event {} item {}", map, event, item));
    for (Character &character : pParty->pCharacters) // Makes room.
        for (InventoryEntry entry : character.inventory.entries())
            if (std::to_underlying(entry->itemId) < 400)
                character.inventory.take(entry);
    goToMap(game, map);
    for (int i = 0; i < 2 && !pParty->hasItem(static_cast<ItemId>(item)) && current_screen_type == SCREEN_GAME; i++) { // The first try can set off a trap.
        prepareDrinker();
        drink(game, event);
        game.tick(3);
    }
    if (current_screen_type == SCREEN_CHEST) {
        game.runGameRoutine([] { Chest::GrabItem(true); });
        game.tick(2);
    }
    leaveHouse(game);
    pParty->placeHeldItemInInventoryOrDrop();
    EXPECT_TRUE(pParty->hasItem(static_cast<ItemId>(item)));
}

static void loot(EngineController &game, const std::string &map, const std::string &name) {
    goToMap(game, map);
    for (Actor &actor : pActors) {
        if (actor.questName == name) {
            game.runGameRoutine([&] {
                Actor::Die(actor.id);
                actor.LootActor();
            });
        }
    }
    game.tick(2);
}

MM6_TEST(MainStory) {
    // The main story can be played from the first letter to the end.
    goToMap(game, "oute3.odm");
    if (!pParty->hasItem(static_cast<ItemId>(505)))
        pParty->pCharacters[0].inventory.add(Item(static_cast<ItemId>(505)));
    ask(game, 92, 1, {1});
    leaveHouse(game);
    ask(game, 154, 4, {9, 10});
    leaveHouse(game);

    take(game, "outb2.odm", 68, 499);
    ask(game, 154, 4, {11});
    leaveHouse(game);
    EXPECT_TRUE(everyoneHas(2));

    ask(game, 156, 5, {51});
    leaveHouse(game);
    take(game, "d07.blv", 16, 487);
    take(game, "d18.blv", 48, 433);
    ask(game, 156, 5, {52});
    leaveHouse(game);
    EXPECT_TRUE(everyoneHas(3));

    ask(game, 158, 6, {61});
    leaveHouse(game);
    loot(game, "zdwj02.blv", "Devil of Baa");
    EXPECT_TRUE(pParty->hasItem(ITEM_MM6_DEVIL_PLANS));
    ask(game, 158, 6, {62});
    leaveHouse(game);
    EXPECT_TRUE(everyoneHas(4));

    ask(game, 160, 16, {32});
    leaveHouse(game);
    goToMap(game, "sewer.blv");
    drink(game, 8);
    game.tick(3);
    leaveHouse(game);
    EXPECT_TRUE(pNPCStats->pNPCData[17].Hired());
    ask(game, 160, 16, {33});
    leaveHouse(game);
    EXPECT_TRUE(everyoneHas(5));

    ask(game, 162, 14, {79});
    leaveHouse(game);
    for (int stable = 48; stable <= 56; stable++) {
        SCOPED_TRACE(stable);
        EXPECT_FALSE(pParty->_questBits[static_cast<QuestBit>(117)]);
        ask(game, stable, 0, {});
        if (houseNpcs.size() > 1) {
            game.pressGuiButton("House_Npc0");
            game.tick(2);
        }
        game.pressGuiButton("HouseDialogue_Option4"); // Asks to fix the prices.
        game.tick(2);
        leaveHouse(game);
    }
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(117)]); // All stables fixed their prices.
    ask(game, 162, 14, {80});
    leaveHouse(game);
    EXPECT_TRUE(everyoneHas(6));

    ask(game, 164, 15, {87});
    leaveHouse(game);
    ask(game, 552, 19, {96});
    leaveHouse(game);
    ask(game, 164, 15, {89});
    leaveHouse(game);
    EXPECT_TRUE(everyoneHas(7));
    EXPECT_FALSE(pParty->_questBits[static_cast<QuestBit>(167)]);

    ask(game, 165, 304, {380});
    leaveHouse(game);
    ask(game, 154, 4, {101});
    leaveHouse(game);
    loot(game, "t7.blv", "Priest of Baa");
    EXPECT_TRUE(pParty->hasItem(static_cast<ItemId>(567)));
    EXPECT_TRUE(pParty->hasItem(static_cast<ItemId>(492)));
    take(game, "t7.blv", 40, 502);
    ask(game, 165, 304, {380});
    EXPECT_EQ(std::ranges::find(houseNpcs, &pNPCStats->pNPCData[304], &HouseNpcDesc::npc), houseNpcs.end());
    leaveHouse(game);
    EXPECT_TRUE(everyoneHas(32));
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(167)]);

    ask(game, 165, 0, {});
    ASSERT_EQ(houseNpcs.back().type, HOUSE_TRANSITION); // The way to the Oracle.
    leaveHouse(game);
    ask(game, 170, 8, {73});
    leaveHouse(game);
    take(game, "t6.blv", 32, 550);
    take(game, "cd1.blv", 59, 551);
    take(game, "cd2.blv", 57, 552);
    take(game, "cd3.blv", 62, 553);
    goToMap(game, "oracle.blv");
    drink(game, 14);
    for (int event : {5, 15, 16, 17})
        drink(game, event);
    for (int crystal : {550, 551, 552, 553})
        EXPECT_FALSE(pParty->hasItem(static_cast<ItemId>(crystal))) << crystal;
    ask(game, 170, 8, {76});
    leaveHouse(game);
    EXPECT_TRUE(everyoneHas(33));

    loot(game, "pyramid.blv", "Sentinel of Varn");
    EXPECT_TRUE(pParty->hasItem(static_cast<ItemId>(575)));
    pParty->pCharacters[0].inventory.add(Item(static_cast<ItemId>(576)));
    take(game, "pyramid.blv", 43, 577);
    take(game, "pyramid.blv", 41, 456);
    ask(game, 170, 8, {76, 77});
    EXPECT_TRUE(everyoneHas(34));
    leaveHouse(game);

    ask(game, 154, 13, {18});
    leaveHouse(game);
    goToMap(game, "oute3.odm");
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick(3);
    leaveHouse(game);
    leaveHouse(game);
    ask(game, 166, 13, {21, 26});
    leaveHouse(game);
    take(game, "outd3.odm", 231, 446);
    EXPECT_TRUE(pNPCStats->pNPCData[13].Hired());
    game.pressGuiButton("Game_Hireling1");
    game.tick(2);
    std::vector<DialogueId> options = mm6DialogueOptions(&pNPCStats->pNPCData[13], false);
    game.pressGuiButton(fmt::format("NpcDialogue_Option{}", std::ranges::find(options, DIALOGUE_SCRIPTED_LINE_2) - options.begin()));
    game.tick(2);
    leaveHouse(game);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_MM6_TANIRS_BELL);

    goToMap(game, "outd3.odm");
    drink(game, 42);
    game.tick(5);
    ASSERT_TRUE(window_SpeakInHouse);
    ASSERT_EQ(window_SpeakInHouse->houseId(), HOUSE_LIBRARY_WITH_ARCHIBALD_MM6);
    game.runGameRoutine([] { selectHouseNPCDialogueOption(DIALOGUE_SCRIPTED_LINE_1); });
    game.tick(5);
    EXPECT_EQ(window_SpeakInHouse->houseId(), HOUSE_LIBRARY_EMPTY_MM6);
    EXPECT_FALSE(current_npc_text.empty());
    leaveHouse(game);
    EXPECT_TRUE(pParty->hasItem(ITEM_MM6_RITUAL_OF_THE_VOID));
}

MM6_TEST(OwnerlessFireballHurtsNobody) {
    // Entering this dungeon closed the game, a fireball that nobody cast flies there.
    goToMap(game, "d18.blv");
    EXPECT_FALSE(pActors.empty());
}

MM6_TEST(QuestMonstersCarryTheirItems) {
    // Quest monsters were ordinary ones without a name, and the keys and letters they carry didn't exist.
    goToMap(game, "t8.blv");
    auto isQ = [](const Actor &actor) { return actor.questName == "Q"; };
    ASSERT_EQ(std::ranges::count_if(pActors, isQ), 1);
    EXPECT_EQ(std::ranges::find_if(pActors, isQ)->hp, 16000);
    EXPECT_EQ(std::ranges::find_if(pActors, isQ)->carriedItemId, ITEM_MM6_HORN_OF_ROS);

    goToMap(game, "zdwj02.blv");
    auto devil = std::ranges::find_if(pActors, [](const Actor &actor) { return actor.questName == "Devil of Baa"; });
    ASSERT_NE(devil, pActors.end());
    game.runGameRoutine([&] {
        Actor::Die(devil->id);
        devil->LootActor();
    });
    EXPECT_TRUE(pParty->hasItem(ITEM_MM6_DEVIL_PLANS));
    EXPECT_TRUE(pParty->_questBits[QBIT_MM6_FOUND_DEVIL_PLANS]); // Lets the prophet replace them.

    goToMap(game, "t8.blv");
    EXPECT_EQ(std::ranges::count_if(pActors, isQ), 1);
}

MM6_TEST(QuestMonstersResist) {
    // The genie of the dungeon was immune to electricity and not to cold.
    goToMap(game, "d08.blv");
    auto genie = std::ranges::find_if(pActors, [](const Actor &actor) { return actor.questName == "Lesser Genie"; });
    ASSERT_NE(genie, pActors.end());
    EXPECT_EQ(genie->monsterInfo.resWater, 200);
    EXPECT_EQ(genie->monsterInfo.resAir, 0);
}

MM6_TEST(DemonQueenStaysDead) {
    pParty->_questBits.set(QBIT_MM6_REACTOR_DESTROYED);
    pParty->_questBits.set(QBIT_MM6_QUEEN_KILLED);
    goToMap(game, "hive.blv");
    EXPECT_EQ(findMonster(MONSTER_MM6_REACTOR)->aiState, Removed);
    EXPECT_EQ(findMonster(MONSTER_MM6_DEMON_QUEEN)->aiState, Removed);
}

static void castAtLevel10(EngineController &game, SpellId spell, Mastery mastery) {
    // The first character casts the spell, on themselves if it needs a character.
    Character &caster = pParty->pCharacters[0];
    caster.setSkillValue(skillForSpell(spell), CombinedSkillValue(10, mastery));
    caster.mana = 200;
    game.runGameRoutine([&] { pushSpellOrRangedAttack(spell, 0, CombinedSkillValue::none(), ON_CAST_CastViaQuickSpell); });
    game.tick(1);
    if (pGUIWindow_CastTargetedSpell) {
        game.pressAndReleaseButton(BUTTON_LEFT, 50, 420);
        game.tick(1);
    }
}

MM6_TEST(SpellBuffs) {
    // Strength and duration of the spells at skill level 10 for a novice, an expert and a master, as in MM6.exe.
    struct Row {
        SpellId spell;
        std::vector<PartyBuff> partyBuffs;
        std::vector<CharacterBuff> characterBuffs;
        std::array<int, 3> powers;
        std::array<Duration, 3> durations;
        Mastery wholePartyFrom = MASTERY_NOVICE;
    };
    auto minutes = [](int a, int b, int c) { return std::array{Duration::fromMinutes(a), Duration::fromMinutes(b), Duration::fromMinutes(c)}; };
    auto hours = [](int a, int b, int c) { return std::array{Duration::fromHours(a), Duration::fromHours(b), Duration::fromHours(c)}; };
    std::vector<PartyBuff> resistances = {PARTY_BUFF_RESIST_FIRE, PARTY_BUFF_RESIST_AIR, PARTY_BUFF_RESIST_WATER, PARTY_BUFF_RESIST_MIND, PARTY_BUFF_RESIST_BODY};
    std::vector<CharacterBuff> stats = {CHARACTER_BUFF_ACCURACY, CHARACTER_BUFF_ENDURANCE, CHARACTER_BUFF_INTELLIGENCE, CHARACTER_BUFF_LUCK,
                                        CHARACTER_BUFF_STRENGTH, CHARACTER_BUFF_PERSONALITY, CHARACTER_BUFF_SPEED};
    std::vector<Row> rows = {
        {SPELL_MM6_TORCH_LIGHT, {PARTY_BUFF_TORCHLIGHT}, {}, {2, 3, 4}, hours(10, 10, 10)},
        {SPELL_MM6_WIZARD_EYE, {PARTY_BUFF_WIZARD_EYE}, {}, {1, 2, 3}, hours(10, 10, 10)},
        {SPELL_MM6_PROTECTION_FROM_FIRE, {PARTY_BUFF_RESIST_FIRE}, {}, {10, 20, 30}, hours(10, 10, 10)},
        {SPELL_MM6_PROTECTION_FROM_ELECTRICITY, {PARTY_BUFF_RESIST_AIR}, {}, {10, 20, 30}, hours(10, 10, 10)},
        {SPELL_MM6_PROTECTION_FROM_COLD, {PARTY_BUFF_RESIST_WATER}, {}, {10, 20, 30}, hours(10, 10, 10)},
        {SPELL_MM6_PROTECTION_FROM_MAGIC, {PARTY_BUFF_RESIST_MIND}, {}, {10, 20, 30}, hours(10, 10, 10)},
        {SPELL_MM6_PROTECTION_FROM_POISON, {PARTY_BUFF_RESIST_BODY}, {}, {10, 20, 30}, hours(10, 10, 10)},
        {SPELL_MM6_DAY_OF_PROTECTION, resistances, {}, {20, 30, 40}, hours(14, 14, 14)},
        {SPELL_MM6_FEATHER_FALL, {PARTY_BUFF_FEATHER_FALL}, {}, {1, 1, 1}, minutes(50, 100, 600)},
        {SPELL_MM6_WATER_WALK, {PARTY_BUFF_WATER_WALK}, {}, {1, 1, 1}, minutes(50, 100, 600)},
        {SPELL_MM6_FLY, {PARTY_BUFF_FLY}, {}, {1, 1, 1}, minutes(50, 100, 600)},
        {SPELL_MM6_GUARDIAN_ANGEL, {PARTY_BUFF_MM6_GUARDIAN_ANGEL}, {}, {1, 1, 1}, hours(10, 10, 10)},
        {SPELL_MM6_HASTE, {}, {CHARACTER_BUFF_HASTE}, {1, 1, 1}, minutes(74, 74, 94), MASTERY_EXPERT},
        {SPELL_MM6_SHIELD, {}, {CHARACTER_BUFF_SHIELD}, {1, 1, 1}, minutes(114, 114, 214), MASTERY_EXPERT},
        {SPELL_MM6_STONE_SKIN, {}, {CHARACTER_BUFF_STONESKIN}, {15, 15, 15}, minutes(114, 114, 214), MASTERY_EXPERT},
        {SPELL_MM6_BLESS, {}, {CHARACTER_BUFF_BLESS}, {15, 15, 15}, minutes(114, 114, 214), MASTERY_EXPERT},
        {SPELL_MM6_HEROISM, {}, {CHARACTER_BUFF_HEROISM}, {15, 15, 15}, minutes(114, 114, 214), MASTERY_EXPERT},
        {SPELL_MM6_HOUR_OF_POWER, {}, {CHARACTER_BUFF_BLESS, CHARACTER_BUFF_HEROISM, CHARACTER_BUFF_STONESKIN}, {15, 15, 15}, minutes(164, 214, 664)},
        {SPELL_MM6_HOUR_OF_POWER, {}, {CHARACTER_BUFF_HASTE}, {1, 1, 1}, minutes(84, 94, 184)},
        {SPELL_MM6_LUCKY_DAY, {}, {CHARACTER_BUFF_LUCK}, {30, 40, 40}, hours(10, 10, 10), MASTERY_MASTER},
        {SPELL_MM6_MEDITATION, {}, {CHARACTER_BUFF_INTELLIGENCE, CHARACTER_BUFF_PERSONALITY}, {30, 40, 40}, hours(10, 10, 10), MASTERY_MASTER},
        {SPELL_MM6_PRECISION, {}, {CHARACTER_BUFF_ACCURACY}, {30, 40, 40}, hours(10, 10, 10), MASTERY_MASTER},
        {SPELL_MM6_SPEED, {}, {CHARACTER_BUFF_SPEED}, {30, 40, 40}, hours(10, 10, 10), MASTERY_MASTER},
        {SPELL_MM6_POWER, {}, {CHARACTER_BUFF_STRENGTH, CHARACTER_BUFF_ENDURANCE}, {30, 40, 40}, hours(10, 10, 10), MASTERY_MASTER},
        {SPELL_MM6_DAY_OF_THE_GODS, {}, stats, {30, 40, 50}, hours(20, 30, 40)},
    };

    prepareDrinker();
    pActors.clear();
    pSpriteObjects.clear();
    game.tick(1);
    for (const Row &row : rows) {
        for (Mastery mastery : {MASTERY_NOVICE, MASTERY_EXPERT, MASTERY_MASTER}) {
            SCOPED_TRACE(fmt::format("spell {} mastery {}", std::to_underlying(row.spell), std::to_underlying(mastery)));
            int index = std::to_underlying(mastery) - 1;
            for (SpellBuff &buff : pParty->pPartyBuffs)
                buff.Reset();
            for (Character &character : pParty->pCharacters)
                for (SpellBuff &buff : character.pCharacterBuffs)
                    buff.Reset();

            castAtLevel10(game, row.spell, mastery);
            auto check = [&](const SpellBuff &buff) {
                Duration left = buff.expireTime - pParty->GetPlayingTime();
                EXPECT_EQ(buff.power, row.powers[index]);
                EXPECT_LE(left, row.durations[index]);
                EXPECT_GT(left, row.durations[index] - Duration::fromMinutes(1));
            };
            for (PartyBuff buff : row.partyBuffs)
                check(pParty->pPartyBuffs[buff]);
            for (CharacterBuff buff : row.characterBuffs) {
                check(pParty->pCharacters[0].pCharacterBuffs[buff]);
                for (int i = 1; i < 4; i++)
                    EXPECT_EQ(pParty->pCharacters[i].pCharacterBuffs[buff].Active(), mastery >= row.wholePartyFrom);
            }
        }
    }
}

MM6_TEST(HealingSpells) {
    // Healing Touch healed 2 instead of 3 at least, Shared Life woke up the unconscious, and Divine Intervention took its price
    // out of the spell points that it had just restored.
    prepareDrinker();
    pActors.clear();
    pSpriteObjects.clear();
    game.tick(1);
    Character &caster = pParty->pCharacters[0];
    Character &sleeper = pParty->pCharacters[1];
    for (auto [mastery, minimum, maximum] : {std::tuple(MASTERY_NOVICE, 3, 7), {MASTERY_EXPERT, 5, 9}, {MASTERY_MASTER, 7, 11}}) {
        int lowest = INT_MAX, highest = 0;
        for (int i = 0; i < 40; i++) {
            caster.health = 1;
            castAtLevel10(game, SPELL_MM6_HEALING_TOUCH, mastery);
            lowest = std::min(lowest, caster.health - 1);
            highest = std::max(highest, caster.health - 1);
        }
        EXPECT_EQ(std::pair(lowest, highest), std::pair(minimum, maximum));
    }

    for (Character &character : pParty->pCharacters)
        character.health = 10;
    sleeper.health = -2;
    sleeper.SetCondition(CONDITION_UNCONSCIOUS, 0);
    castAtLevel10(game, SPELL_MM6_SHARED_LIFE, MASTERY_NOVICE);
    EXPECT_EQ(sleeper.health, -2);
    EXPECT_TRUE(sleeper.IsUnconcious());
    EXPECT_EQ(pParty->pCharacters[2].health, 13); // 30 of the others and 10 of the spell, for three.

    pParty->GetPlayingTime() = Time::fromDays(400) + Duration::fromHours(5);
    game.tick(1);
    castAtLevel10(game, SPELL_MM6_DIVINE_INTERVENTION, MASTERY_NOVICE);
    EXPECT_FALSE(sleeper.IsUnconcious());
    EXPECT_EQ(caster.mana, caster.GetMaxMana());
}

MM6_TEST(StaticChargeCost) {
    // Experts paid 2 spell points instead of the 1 in spells.txt.
    prepareDrinker();
    castAtLevel10(game, SPELL_MM6_STATIC_CHARGE, MASTERY_EXPERT);
    EXPECT_EQ(pParty->pCharacters[0].mana, 199);
}

MM6_TEST(FailedSpells) {
    // Spells that can't be cast somewhere took half of their recovery time.
    prepareDrinker();
    Character &caster = pParty->pCharacters[0];
    game.tick(1);
    for (SpellId spell : {SPELL_MM6_INFERNO, SPELL_MM6_PRISMATIC_LIGHT, SPELL_MM6_REANIMATE}) {
        castAtLevel10(game, spell, MASTERY_MASTER);
        EXPECT_EQ(caster.mana, 200);
        EXPECT_EQ(caster.timeToRecovery, 0_ticks);
    }

    goToMap(game, "d01.blv");
    game.tick(1);
    castAtLevel10(game, SPELL_MM6_METEOR_SHOWER, MASTERY_MASTER);
    EXPECT_EQ(caster.mana, 200);
    EXPECT_EQ(caster.timeToRecovery, 0_ticks);
    castAtLevel10(game, SPELL_MM6_FLY, MASTERY_MASTER);
    EXPECT_EQ(caster.mana, 200);
    EXPECT_GT(caster.timeToRecovery, 0_ticks);
}

static int standAtBarrel(EngineController &game, float distance) {
    // Puts the party in front of a barrel in New Sorpigal, with the mouse over it, and returns its index.
    goToMap(game, "oute3.odm");
    for (Actor &actor : pActors)
        actor.aiState = Removed;
    for (int i = 0; i < pLevelDecorations.size(); i++) {
        if (std::to_underlying(pLevelDecorations[i].uDecorationDescID) != 163)
            continue;
        for (int yaw = 0; yaw < 2048; yaw += 256) {
            pParty->pos = pLevelDecorations[i].vPosition - Vec3f(distance * std::cos(yaw * M_PI / 1024), distance * std::sin(yaw * M_PI / 1024), 0);
            pParty->uFallStartZ = pParty->pos.z;
            pParty->_viewYaw = yaw;
            pParty->_viewPitch = 0;
            try {
                game.pointMouseAtDecoration(i);
                return i;
            } catch (const std::exception &) {} // Something is in the way.
        }
    }
    throw std::runtime_error("No barrel can be reached");
}

MM6_TEST(BarrelsAndBags) {
    // Barrels, bags, cooking fires and the like did nothing.
    Character &character = prepareDrinker();
    int barrel = standAtBarrel(game, 400);
    uint8_t &state = engine->_persistentVariables.decorVars[pLevelDecorations[barrel].eventVarId];
    EXPECT_GE(state, 10); // Filled when the party arrives.
    EXPECT_LE(state, 17);

    auto useAs = [&](int event) {
        state = event - 400;
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick(2);
    };
    int might = character._stats[ATTRIBUTE_MIGHT];
    int fireResistance = character.sResFireBase;
    useAs(411); // Red barrel.
    EXPECT_EQ(character._stats[ATTRIBUTE_MIGHT], might + 1);
    EXPECT_EQ(state, 10); // Empty barrel.
    useAs(419); // Steaming cauldron.
    EXPECT_EQ(character.sResFireBase, fireResistance + 1);
    EXPECT_EQ(state, 18);

    int food = pParty->GetFood();
    useAs(430); // Flour sack.
    EXPECT_EQ(pParty->GetFood(), food + 2);
    EXPECT_TRUE(pLevelDecorations[barrel].uFlags & LEVEL_DECORATION_INVISIBLE);

    goToMap(game, "d01.blv");
    goToMap(game, "oute3.odm");
    EXPECT_EQ(state, 0); // Stays used up.
    EXPECT_TRUE(pLevelDecorations[barrel].uFlags & LEVEL_DECORATION_INVISIBLE);
}

MM6_TEST(Telekinesis) {
    // Telekinesis did nothing to barrels.
    Character &caster = prepareDrinker();
    int barrel = standAtBarrel(game, 1500);
    uint8_t &state = engine->_persistentVariables.decorVars[pLevelDecorations[barrel].eventVarId];
    state = 11;
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(1);
    EXPECT_EQ(state, 11); // Too far for the hands.

    caster.setSkillValue(SKILL_MIND, CombinedSkillValue(10, MASTERY_MASTER));
    caster.mana = 200;
    game.runGameRoutine([] { pushSpellOrRangedAttack(SPELL_MM6_TELEKINESIS, 0, CombinedSkillValue::none(), ON_CAST_CastViaQuickSpell); });
    game.tick(1);
    game.pointMouseAtDecoration(barrel);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(3);
    EXPECT_EQ(state, 10); // Empty barrel.
    EXPECT_LT(caster.mana, 200);
}

MM6_TEST(TownPortal) {
    // Novices go to the last town and only from outdoors, masters choose the town.
    prepareDrinker();
    goToMap(game, "oute3.odm");
    castAtLevel10(game, SPELL_MM6_TOWN_PORTAL, MASTERY_NOVICE);
    game.tick(3);
    EXPECT_EQ(pParty->pos.x, -9705);
    EXPECT_EQ(pParty->pos.y, -6858);

    goToMap(game, "d01.blv");
    castAtLevel10(game, SPELL_MM6_TOWN_PORTAL, MASTERY_NOVICE);
    game.tick(20);
    EXPECT_EQ(pMapTable->pInfos[engine->_mm6MapId].fileName, "d01.blv");
    castAtLevel10(game, SPELL_MM6_TOWN_PORTAL, MASTERY_EXPERT);
    game.tick(30);
    EXPECT_EQ(pMapTable->pInfos[engine->_mm6MapId].fileName, "oute3.odm");

    castAtLevel10(game, SPELL_MM6_TOWN_PORTAL, MASTERY_MASTER);
    game.tick(3);
    int mana = pParty->pCharacters[0].mana;
    game.pressGuiButton("TownPortalBook_Marker3");
    game.tick(30);
    EXPECT_EQ(pMapTable->pInfos[engine->_mm6MapId].fileName, "outc2.odm");
    EXPECT_EQ(pParty->pos.x, 6991);
    EXPECT_LT(pParty->pCharacters[0].mana, mana);
}

MM6_TEST(LloydsBeacon) {
    // A beacon brings the party back to the place it was set at, from another map too.
    prepareDrinker();
    goToMap(game, "oute3.odm");
    Vec3f place = pParty->pos;
    castAtLevel10(game, SPELL_MM6_LLOYDS_BEACON, MASTERY_NOVICE);
    game.tick(3);
    game.pressGuiButton("LloydsBook_Slot0");
    game.tick(3);
    ASSERT_TRUE(pParty->pCharacters[0].vBeacons[0]);

    goToMap(game, "d01.blv");
    pParty->pCharacters[0].timeToRecovery = 0_ticks;
    castAtLevel10(game, SPELL_MM6_LLOYDS_BEACON, MASTERY_NOVICE);
    game.tick(3);
    game.pressGuiButton("LloydsBook_Recall");
    game.tick(1);
    game.pressGuiButton("LloydsBook_Slot0");
    game.tick(30);
    EXPECT_EQ(pMapTable->pInfos[engine->_mm6MapId].fileName, "oute3.odm");
    EXPECT_LT((pParty->pos - place).length(), 5);
}

MM6_TEST(SpellsOnItems) {
    // Enchant Item enchants valuable items and breaks cheap ones, only masters enchant weapons.
    // Golden Touch pays 40, 60 or 80% of the value and spares artifacts.
    Character &caster = prepareDrinker();
    auto castOnItem = [&](SpellId spell, Mastery mastery, int id) {
        caster.inventory.clear();
        caster.inventory.add(Pointi(0, 0), Item(static_cast<ItemId>(id)));
        caster.timeToRecovery = 0_ticks;
        castAtLevel10(game, spell, mastery);
        game.pressAndReleaseButton(BUTTON_LEFT, 28, 32);
        game.tick(3);
        for (int i = 0; i < 60 && current_screen_type != SCREEN_GAME; i++) // The inventory closes by itself.
            game.tick(1);
        InventoryEntry entry = caster.inventory.entry(Pointi(0, 0));
        return entry ? *entry : Item();
    };
    for (auto [mastery, gold] : {std::pair(MASTERY_NOVICE, 460), std::pair(MASTERY_EXPERT, 690), std::pair(MASTERY_MASTER, 920)}) {
        Item armor = castOnItem(SPELL_MM6_ENCHANT_ITEM, mastery, 70); // Worth 1150.
        EXPECT_TRUE(armor.standardEnchantment || armor.specialEnchantment != ITEM_ENCHANTMENT_NULL);
        EXPECT_TRUE(castOnItem(SPELL_MM6_ENCHANT_ITEM, mastery, 66).IsBroken());
        EXPECT_EQ(castOnItem(SPELL_MM6_ENCHANT_ITEM, mastery, 5).specialEnchantment != ITEM_ENCHANTMENT_NULL, mastery == MASTERY_MASTER);

        int before = pParty->GetGold();
        EXPECT_EQ(castOnItem(SPELL_MM6_GOLDEN_TOUCH, mastery, 70).itemId, ITEM_NULL);
        EXPECT_EQ(pParty->GetGold(), before + gold);
        EXPECT_EQ(castOnItem(SPELL_MM6_GOLDEN_TOUCH, mastery, 400).itemId, ITEM_MM6_ARTIFACT_MORDRED);
    }
}

MM6_TEST(ColdAndElectricTraps) {
    // The cold trap was reduced by the resistance to electricity, and the electric trap by the one to cold.
    prepareDrinker();
    goToMap(game, "d01.blv");
    auto damageOf = [&](SpriteId trap, int electricity, int cold) {
        Character &character = pParty->pCharacters[0];
        int damage = 0;
        for (int i = 0; i < 100; i++) {
            character.health = 1000;
            character.conditions.resetAll();
            character.setSkillValue(SKILL_PERCEPTION, CombinedSkillValue::none());
            character.sResAirBase = electricity;
            character.sResWaterBase = cold;
            SpriteObject object;
            object.spriteId = trap;
            object.vPosition = pParty->pos;
            object.explosionTraps();
            damage += 1000 - character.health;
        }
        return damage;
    };
    game.runGameRoutine([&] {
        EXPECT_LT(damageOf(SPRITE_TRAP_LIGHTNING, 0, 200) * 2, damageOf(SPRITE_TRAP_LIGHTNING, 200, 0)); // This id is the cold trap in MM6.
        EXPECT_LT(damageOf(SPRITE_TRAP_COLD, 200, 0) * 2, damageOf(SPRITE_TRAP_COLD, 0, 200));
    });
}

MM6_TEST(Promotions) {
    // The quests of the lords promote everyone of the right class, the others get an honorary award.
    struct Row {
        int event;
        Class from;
        Class to;
        int award;
        int item;
        std::vector<int> questBits;
    };
    std::vector<Row> rows = {
        {69, CLASS_KNIGHT, CLASS_CAVALIER, 16, 0, {}},
        {71, CLASS_CAVALIER, CLASS_CHAMPION, 18, 508, {}},
        {14, CLASS_PALADIN, CLASS_CRUSADER, 8, 0, {}},
        {16, CLASS_CRUSADER, CLASS_HERO, 10, 455, {}},
        {92, CLASS_ARCHER, CLASS_WARRIOR_MAGE, 28, 486, {}},
        {100, CLASS_WARRIOR_MAGE, CLASS_MASTER_ARCHER, 30, 0, {156, 157, 158, 159, 160, 161}},
        {36, CLASS_CLERIC, CLASS_PRIEST, 20, 0, {106}},
        {38, CLASS_PRIEST, CLASS_PRIEST_OF_SUN, 22, 0, {108}},
        {365, CLASS_DRUID, CLASS_GREAT_DRUID, 24, 0, {}},
        {366, CLASS_GREAT_DRUID, CLASS_ARCH_DRUID, 26, 0, {}},
        {58, CLASS_SORCERER, CLASS_WIZARD, 12, 0, {}},
        {60, CLASS_WIZARD, CLASS_ARCHAMGE, 14, 457, {}}
    };
    prepareDrinker();
    pNPCStats->pNPCData[11].flags |= NPC_HIRED; // The rescued princess.
    for (const Row &row : rows) {
        for (Character &character : pParty->pCharacters)
            character.classType = row.from;
        Character &other = pParty->pCharacters[3];
        other.classType = row.from == CLASS_KNIGHT ? CLASS_ARCHER : CLASS_KNIGHT;
        Class otherClass = other.classType;
        Character &character = pParty->pCharacters[0];
        character.inventory.clear();
        if (row.item) {
            Item item;
            item.itemId = static_cast<ItemId>(row.item);
            ASSERT_TRUE(character.inventory.tryAdd(item)) << row.event;
        }
        for (int bit : row.questBits)
            pParty->_questBits.set(static_cast<QuestBit>(bit));
        uint64_t experience = character.experience;
        int health = character.GetMaxHealth();

        game.runGameRoutine([&] { runEvent(EvtContext(EVT_SOURCE_GLOBAL, row.event)); });

        EXPECT_EQ(character.classType, row.to) << row.event;
        EXPECT_EQ(pParty->pCharacters[2].classType, row.to) << row.event;
        EXPECT_EQ(other.classType, otherClass) << row.event;
        EXPECT_TRUE(character._achievedAwardsBits[static_cast<AwardId>(row.award)]) << row.event;
        EXPECT_TRUE(other._achievedAwardsBits[static_cast<AwardId>(row.award + 1)]) << row.event;
        EXPECT_FALSE(character._achievedAwardsBits[static_cast<AwardId>(row.award + 1)]) << row.event;
        EXPECT_GT(character.experience, experience) << row.event;
        EXPECT_GT(character.GetMaxHealth(), health) << row.event;
    }
}

MM6_TEST(ThievesAndBrokenItems) {
    // Thieves took worn and enchanted things too, and up to two of them. MM6's take one plain thing from the pack.
    prepareDrinker();
    goToMap(game, "d01.blv");
    ASSERT_FALSE(pActors.empty());
    Actor &thief = pActors[0];
    thief.carriedItemId = ITEM_NULL;
    Character &character = pParty->pCharacters[0];
    for (Character &owner : pParty->pCharacters)
        owner.inventory.clear();
    Item sword;
    sword.itemId = static_cast<ItemId>(1);
    character.inventory.equip(ITEM_SLOT_MAIN_HAND, sword);
    Item enchanted;
    enchanted.itemId = static_cast<ItemId>(2);
    enchanted.specialEnchantment = ITEM_ENCHANTMENT_OF_COLD;
    character.inventory.add(enchanted);
    auto attack = [&](MonsterSpecialAttack type) {
        game.runGameRoutine([&] {
            for (int i = 0; i < 20; i++)
                character.ReceiveSpecialAttackEffect(type, &thief);
        });
    };

    attack(SPECIAL_ATTACK_STEAL);
    EXPECT_EQ(std::ranges::distance(character.inventory.entries()), 2);
    EXPECT_EQ(thief.carriedItemId, ITEM_NULL);

    Item dagger;
    dagger.itemId = static_cast<ItemId>(15);
    character.inventory.add(dagger);
    character.inventory.add(dagger);
    attack(SPECIAL_ATTACK_STEAL);
    EXPECT_EQ(std::ranges::distance(character.inventory.entries()), 3);
    EXPECT_EQ(thief.carriedItemId, dagger.itemId);

    game.runGameRoutine([&] {
        Actor::Die(thief.id);
        thief.LootActor();
    });
    int daggers = pParty->pPickedItem.itemId == dagger.itemId;
    for (Character &owner : pParty->pCharacters)
        daggers += std::ranges::distance(owner.inventory.entries(dagger.itemId));
    EXPECT_EQ(daggers, 2); // The body gives it back.

    attack(SPECIAL_ATTACK_BREAK_WEAPON);
    EXPECT_TRUE(character.inventory.entry(ITEM_SLOT_MAIN_HAND)->IsBroken());
    attack(SPECIAL_ATTACK_BREAK_ANY);
    EXPECT_TRUE(std::ranges::all_of(character.inventory.entries(), [](InventoryEntry entry) { return entry->IsBroken(); }));
}

MM6_TEST(SavingThrows) {
    // Resistances helped against the wrong attacks. The attribute that helps comes from MM6.exe.
    prepareDrinker();
    Character &character = pParty->pCharacters[0];
    character.inventory.clear();
    auto hits = [&](MonsterSpecialAttack type, int16_t Character::*helps) {
        int result = 0;
        int16_t before = character.*helps;
        character.*helps = 5000;
        for (int i = 0; i < 200; i++) {
            character.conditions.resetAll();
            result += character.ReceiveSpecialAttackEffect(type, nullptr);
        }
        character.*helps = before;
        character.conditions.resetAll();
        return result;
    };
    game.runGameRoutine([&] {
        for (MonsterSpecialAttack type : {SPECIAL_ATTACK_PARALYZED, SPECIAL_ATTACK_PETRIFIED, SPECIAL_ATTACK_DEAD,
                                          SPECIAL_ATTACK_ERADICATED, SPECIAL_ATTACK_AGING, SPECIAL_ATTACK_MANA_DRAIN}) {
            EXPECT_LT(hits(type, &Character::sResMindBase), 20) << std::to_underlying(type); // Magic resistance.
            EXPECT_GT(hits(type, &Character::sResBodyBase), 100) << std::to_underlying(type);
        }
        EXPECT_LT(hits(SPECIAL_ATTACK_POISON_WEAK, &Character::sResBodyBase), 20); // Poison resistance.
        EXPECT_GT(hits(SPECIAL_ATTACK_FEAR, &Character::sResMindBase), 100);
        EXPECT_GT(hits(SPECIAL_ATTACK_INSANE, &Character::sResMindBase), 100);
    });
}

MM6_TEST(WeaponAndArmorSkills) {
    // Shields, leather and spears gave the bonuses of MM7. The numbers come from MM6.exe.
    struct Row {
        ItemSlot slot;
        int itemId;
        std::array<int, 3> armorClass; // What ten skill points add for a novice, an expert and a master.
        std::array<int, 3> damage;
    };
    Character &character = pParty->pCharacters[0];
    for (const Row &row : {Row{ITEM_SLOT_MAIN_HAND, 61, {0, 10, 10}, {0, 0, 0}},  // Staff.
                           Row{ITEM_SLOT_MAIN_HAND, 1, {0, 0, 0}, {0, 0, 0}},     // Sword.
                           Row{ITEM_SLOT_MAIN_HAND, 15, {0, 0, 0}, {0, 0, 0}},    // Dagger.
                           Row{ITEM_SLOT_MAIN_HAND, 23, {0, 0, 0}, {0, 0, 10}},   // Axe.
                           Row{ITEM_SLOT_MAIN_HAND, 31, {0, 10, 10}, {0, 0, 10}}, // Spear.
                           Row{ITEM_SLOT_MAIN_HAND, 50, {0, 0, 0}, {0, 10, 10}},  // Mace.
                           Row{ITEM_SLOT_OFF_HAND, 84, {10, 20, 30}, {0, 0, 0}},  // Shield.
                           Row{ITEM_SLOT_ARMOUR, 66, {10, 10, 10}, {0, 0, 0}},    // Leather.
                           Row{ITEM_SLOT_ARMOUR, 71, {10, 10, 10}, {0, 0, 0}},    // Chain.
                           Row{ITEM_SLOT_ARMOUR, 76, {10, 10, 10}, {0, 0, 0}}}) { // Plate.
        character.inventory.clear();
        Item item;
        item.itemId = static_cast<ItemId>(row.itemId);
        character.inventory.equip(row.slot, item);
        character.setSkillValue(item.skill(), CombinedSkillValue::none());
        int armorClass = character.GetActualAC();
        int damage = character.GetMeleeDamageMaximal();
        for (int i = 0; i < 3; i++) {
            character.setSkillValue(item.skill(), CombinedSkillValue(10, static_cast<Mastery>(i + 1)));
            EXPECT_EQ(character.GetActualAC() - armorClass, row.armorClass[i]) << row.itemId << " " << i;
            EXPECT_EQ(character.GetMeleeDamageMaximal() - damage, row.damage[i]) << row.itemId << " " << i;
        }
    }
}

MM6_TEST(StrongMonstersResistEffects) {
    // Strong monsters were stunned, slowed and charmed far too often. MM6.exe counts their whole level.
    ASSERT_FALSE(pActors.empty());
    Actor &actor = pActors[0];
    actor.monsterInfo.resMind = 0;
    actor.monsterInfo.level = 90;
    int effects = 0;
    game.runGameRoutine([&] {
        for (int i = 0; i < 2000; i++)
            effects += actor.DoesDmgTypeDoDamage(DAMAGE_MIND);
    });
    EXPECT_GT(effects, 400); // One in four.
    EXPECT_LT(effects, 600);
}

MM6_TEST(CompanionsRaiseAllMagic) {
    // Apprentices, mystics and spell masters helped only with the four elements. In MM6 they help with every school.
    Character &character = pParty->pCharacters[0];
    pParty->pHirelings[0].name = "A";
    for (Skill skill : allMagicSkills()) {
        character.setSkillValue(skill, CombinedSkillValue(5, MASTERY_NOVICE));
        for (auto [profession, bonus] : {std::pair(NPC_PROFESSION_SCOUT, 0), {NPC_PROFESSION_APPRENTICE, 2},
                                         {NPC_PROFESSION_MYSTIC, 3}, {NPC_PROFESSION_SPELL_MASTER, 4}}) {
            pParty->pHirelings[0].profession = profession;
            EXPECT_EQ(character.getActualSkillValue(skill).level(), 5 + bonus) << std::to_underlying(skill) << " " << bonus;
        }
    }
}

MM6_TEST(BlasterMaster) {
    // The master of blasters taught for free.
    Character &character = prepareDrinker();
    character.setSkillValue(SKILL_BLASTER, CombinedSkillValue(4, MASTERY_EXPERT));
    ASSERT_TRUE(character.inventory.tryAdd(Item(ITEM_BLASTER)));
    pParty->SetGold(5000);
    ask(game, 223, 130, {215});
    game.runGameRoutine([] { selectHouseNPCDialogueOption(DIALOGUE_MASTERY_TEACHER_LEARN); });
    game.tick(1);
    EXPECT_EQ(character.getSkillValue(SKILL_BLASTER).mastery(), MASTERY_MASTER);
    EXPECT_EQ(pParty->GetGold(), 0);
}

MM6_TEST(SideQuests) {
    // People give side quests, wait until the job is done, and pay for it.
    struct Row {
        int house;
        int npc;
        int start;
        int finish;
        int questBit;
        int item; // What they want: a thing, a rescued person, or something done on a map.
        int person;
        int doneBit;
        int gold;
        int award;
    };
    std::vector<Row> rows = {
        {89, 291, 3, 4, 83, 543, 0, 0, 2000, 53},
        {89, 291, 5, 6, 84, 475, 0, 0, 5000, 54},
        {102, 32, 290, 291, 124, 498, 0, 0, 0, 37},
        {90, 37, 292, 293, 125, 503, 0, 0, 3000, 38},
        {92, 1, 296, 297, 126, 449, 0, 0, 1000, 39},
        {433, 77, 303, 304, 128, 479, 0, 0, 5000, 40},
        {295, 171, 305, 306, 129, 464, 0, 0, 7500, 41},
        {470, 207, 308, 309, 130, 481, 0, 0, 1000, 42},
        {385, 267, 310, 311, 131, 0, 0, 23, 3000, 43},
        {416, 290, 315, 316, 134, 0, 0, 21, 3000, 45},
        {254, 118, 317, 318, 136, 0, 108, 0, 500, 46},
        {296, 76, 322, 323, 137, 400, 0, 0, 30000, 47},
        {89, 3, 324, 325, 138, 0, 193, 0, 2000, 48},
        {471, 154, 328, 329, 139, 0, 195, 0, 500, 49},
        {297, 200, 331, 332, 140, 0, 155, 0, 1500, 50},
        {251, 212, 334, 335, 141, 0, 0, 17, 4000, 52},
        {245, 201, 355, 356, 144, 480, 0, 0, 5000, 55},
        {352, 330, 122, 123, 204, 0, 0, 9, 5000, 60}
    };
    prepareDrinker();
    Character &character = pParty->pCharacters[0];
    for (const Row &row : rows) {
        SCOPED_TRACE(row.questBit);
        QuestBit quest = static_cast<QuestBit>(row.questBit);
        AwardId award = static_cast<AwardId>(row.award);
        character.inventory.clear();

        ask(game, row.house, row.npc, {row.start, row.finish}); // Comes back with empty hands.
        leaveHouse(game);
        EXPECT_TRUE(pParty->_questBits[quest]);
        EXPECT_FALSE(character._achievedAwardsBits[award]);

        if (row.item) {
            Item item;
            item.itemId = static_cast<ItemId>(row.item);
            ASSERT_TRUE(character.inventory.tryAdd(item));
        }
        if (row.person)
            pNPCStats->pNPCData[row.person].flags |= NPC_HIRED;
        if (row.doneBit)
            pParty->_questBits.set(static_cast<QuestBit>(row.doneBit));
        int gold = pParty->GetGold();
        uint64_t experience = character.experience;

        ask(game, row.house, row.npc, {row.finish});
        leaveHouse(game);
        EXPECT_FALSE(pParty->_questBits[quest]);
        EXPECT_TRUE(character._achievedAwardsBits[award]);
        EXPECT_EQ(pParty->GetGold() - gold, row.gold);
        EXPECT_GT(character.experience, experience);
        if (row.person)
            EXPECT_FALSE(pNPCStats->pNPCData[row.person].Hired());
    }
}

MM6_TEST(QuickLoadKeepsMonsters) {
    // Loading a save used to send every monster home, fully healed and no longer hostile.
    pParty->pos = Vec3f(-14881, -13149, 586);
    game.tick(20); // Goblins notice the party and come closer.
    int goblin = std::ranges::find(pActors, Pursuing, &Actor::aiState) - pActors.begin();
    ASSERT_LT(goblin, pActors.size());
    pActors[goblin].hp = 3;
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick(1);
    Vec3f savedPos = pActors[goblin].pos;
    ASSERT_GT((savedPos - pActors[goblin].initialPosition).length(), 250);
    game.tick(20);
    game.pressAndReleaseKey(PlatformKey::KEY_F9);
    game.skipLoadingScreen();
    EXPECT_LT((pActors[goblin].pos - savedPos).length(), 200);
    EXPECT_EQ(pActors[goblin].hp, 3);
    EXPECT_NE(pActors[goblin].monsterInfo.hostilityType, HOSTILITY_FRIENDLY);
}

MM6_TEST(QuickLoadAfterMainMenuLoad) {
    // Quick loading in a game that was loaded from the main menu used to end in the main menu.
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick(1);
    game.goToMainMenu();
    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(4);
    game.pressGuiButton("LoadMenu_Slot0");
    game.tick(2);
    game.pressGuiButton("LoadMenu_Load");
    game.skipLoadingScreen();
    pParty->SetGold(777);
    game.pressAndReleaseKey(PlatformKey::KEY_F9);
    game.skipLoadingScreen();
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_EQ(GetCurrentMenuID(), MENU_NONE);
    EXPECT_EQ(pParty->GetGold(), 200);
}

MM6_TEST(OriginalSavesKeepMaps) {
    // Maps in saves of the original started over, with all monsters alive, chests full and barrels untouched.
    LodReader original(dfs->read("data/new.lod"), LOD_ALLOW_DUPLICATES); // The save that the original starts new games from.
    Blob state = lod::decodeMaybeCompressed(original.read("oute3.ddm"));
    OutdoorDelta_MM6 map;
    BlobInputStream stream(state);
    deserialize(stream, &map);
    size_t actorsAt = 8 + sizeof(map.fullyRevealedCells) + sizeof(map.partiallyRevealedCells) + 4;
    size_t chestsAt = actorsAt + map.actors.size() * sizeof(Actor_MM6) + 4 + map.spriteObjects.size() * sizeof(SpriteObject_MM6) + 4;
    size_t variablesAt = chestsAt + map.chests.size() * sizeof(Chest_MM6);

    map.actors[0].aiState = std::to_underlying(Dead);
    map.actors[1].aiState = std::to_underlying(Removed);
    map.actors[2].hp = 7;
    map.actors[2].pos = Vec3s(-9000, -11000, 200);
    map.chests[1].items = {};
    map.chests[1].items[0].itemId = 1;
    map.chests[1].items[0].specialEnchantmentOrGoldAmount = 4;
    map.chests[1].flags = std::to_underlying(CHEST_ITEMS_PLACED);
    map.eventVariables.mapVars[3] = 9;
    map.eventVariables.decorVars[0] = 0; // An emptied barrel.

    std::string bytes(state.str());
    memcpy(bytes.data() + actorsAt, map.actors.data(), map.actors.size() * sizeof(Actor_MM6));
    memcpy(bytes.data() + chestsAt, map.chests.data(), map.chests.size() * sizeof(Chest_MM6));
    memcpy(bytes.data() + variablesAt, &map.eventVariables, sizeof(map.eventVariables));

    Blob save;
    BlobOutputStream output(&save);
    LodWriter writer(&output, LodInfo{LOD_VERSION_MM6, "newmaps for MMVI", "chapter"});
    for (const std::string &name : original.ls())
        writer.write(name, name == "oute3.ddm" ? Blob::fromString(bytes) : original.read(name));
    writer.close();
    output.close();
    ufs->write(fmt::format("saves/{}", getCurrentQuickSave()), save);

    for (int i = 0; i < 2; i++) { // The second time from our own save.
        game.pressAndReleaseKey(PlatformKey::KEY_F9);
        game.skipLoadingScreen();
        EXPECT_EQ(pActors.size(), map.actors.size());
        EXPECT_EQ(pActors[0].aiState, Dead);
        EXPECT_EQ(pActors[1].aiState, Removed);
        EXPECT_EQ(pActors[2].hp, 7);
        EXPECT_LT((pActors[2].pos - Vec3f(-9000, -11000, 200)).length(), 200);
        int items = 0;
        for (InventoryEntry entry : vChests[1].inventory.entries()) {
            EXPECT_EQ(entry->itemId, static_cast<ItemId>(1));
            EXPECT_EQ(entry->specialEnchantment, static_cast<ItemEnchantment>(4));
            items++;
        }
        EXPECT_EQ(items, 1);
        EXPECT_EQ(engine->_persistentVariables.mapVars[3], 9);
        EXPECT_EQ(engine->_persistentVariables.decorVars[0], 0);
        EXPECT_EQ(engine->_persistentVariables.decorVars[1], map.eventVariables.decorVars[1]);
        game.pressAndReleaseKey(PlatformKey::KEY_F5);
        game.tick(1);
    }
}

MM6_TEST(JumpHeight) {
    // Jumps were as high and short as in MM7, and holding the key jumped again before the party landed.
    float ground = pParty->pos.z;
    float highest = ground;
    int landings = 0;
    game.pressKey(PlatformKey::KEY_X);
    for (int i = 0; i < 40; i++) {
        game.tick();
        highest = std::max(highest, pParty->pos.z);
        landings += pParty->pos.z == ground;
    }
    game.releaseKey(PlatformKey::KEY_X);
    EXPECT_NEAR(highest - ground, 48, 4); // With 100 ms per frame, 61 with short ones.
    EXPECT_GE(landings, 3);
}

MM6_TEST(MonstersAttackOnceRecovered) {
    // Monsters next to the party stood around for a second after they had recovered from their last attack.
    prepareDrinker();
    auto position = std::ranges::find_if(pActors, [](const Actor &actor) {
        return actor.monsterInfo.aiType == MONSTER_AI_WIMP && pMonsterStats->infos[actor.monsterId].hostilityType == HOSTILITY_LONG;
    });
    ASSERT_NE(position, pActors.end());
    Actor &goblin = *position;
    for (Actor &actor : pActors)
        if (&actor != &goblin)
            actor.aiState = Removed;
    goblin.monsterInfo.hostilityType = HOSTILITY_LONG;
    goblin.pos = pParty->pos + Vec3f::fromPolar(200, pParty->_viewYaw, 0);
    goblin.attributes = ActorAttributes(ACTOR_HOSTILE) | ACTOR_ACTIVE | ACTOR_NEARBY;

    int attacks = 0;
    AIState oldState = goblin.aiState;
    for (int i = 0; i < 100; i++) {
        game.tick();
        attacks += goblin.aiState == AttackingMelee && oldState != AttackingMelee;
        oldState = goblin.aiState;
    }
    EXPECT_EQ(attacks, 6); // One every 1.7 seconds.
}

MM6_TEST(MonstersReachLessFarDiagonally) {
    // Monsters at the edge of their reach attacked equally often from all sides, MM6 measures some directions longer.
    prepareDrinker();
    auto position = std::ranges::find_if(pActors, [](const Actor &actor) {
        return actor.monsterInfo.aiType == MONSTER_AI_WIMP && pMonsterStats->infos[actor.monsterId].hostilityType == HOSTILITY_LONG;
    });
    ASSERT_NE(position, pActors.end());
    Actor &goblin = *position;
    for (Actor &actor : pActors)
        if (&actor != &goblin)
            actor.aiState = Removed;

    std::vector<int> attacks;
    for (Vec3f direction : {Vec3f(1, 0, 0), Vec3f(0.88f, 0.475f, 0)}) {
        goblin.monsterInfo.hostilityType = HOSTILITY_LONG;
        goblin.attributes = ActorAttributes(ACTOR_HOSTILE) | ACTOR_ACTIVE | ACTOR_NEARBY;
        goblin.aiState = Standing;
        int count = 0;
        AIState oldState = Standing;
        for (int i = 0; i < 200; i++) {
            goblin.pos = pParty->pos + direction * (goblin.radius + 295);
            for (Character &character : pParty->pCharacters)
                character.health = character.GetMaxHealth();
            game.tick();
            count += goblin.aiState == AttackingMelee && oldState != AttackingMelee;
            oldState = goblin.aiState;
        }
        attacks.push_back(count);
    }
    EXPECT_EQ(attacks, std::vector({12, 7}));
}

MM6_TEST(StandingPartyRecovers) {
    // With "always run" on the party recovered at half speed even when it stood still, and so attacked half as often.
    engine->config->settings.AlwaysRun.setValue(true);
    Character &character = pParty->pCharacters[0];
    for (bool isRunning : {false, true}) {
        character.timeToRecovery = 200_ticks;
        if (isRunning)
            game.pressKey(PlatformKey::KEY_UP);
        game.tick(10);
        if (isRunning)
            game.releaseKey(PlatformKey::KEY_UP);
        EXPECT_EQ(character.timeToRecovery, isRunning ? 136_ticks : 72_ticks);
    }
}

MM6_TEST(MonstersFinishCastingAnimation) {
    // Monsters threw their spells after half a second, in the middle of their attack animation.
    prepareDrinker();
    auto position = std::ranges::find_if(pActors, [](const Actor &actor) {
        return actor.monsterInfo.aiType == MONSTER_AI_WIMP && pMonsterStats->infos[actor.monsterId].hostilityType == HOSTILITY_LONG;
    });
    ASSERT_NE(position, pActors.end());
    Actor &goblin = *position;
    for (Actor &actor : pActors)
        if (&actor != &goblin)
            actor.aiState = Removed;
    goblin.monsterInfo.hostilityType = HOSTILITY_LONG;
    goblin.monsterInfo.spell1Id = SPELL_MM6_FIRE_BOLT;
    goblin.monsterInfo.spell1UseChance = 100;
    goblin.monsterInfo.spell1SkillMastery = CombinedSkillValue(2, MASTERY_NOVICE);
    goblin.pos = pParty->pos + Vec3f::fromPolar(200, pParty->_viewYaw, 0);
    goblin.attributes = ActorAttributes(ACTOR_HOSTILE) | ACTOR_ACTIVE | ACTOR_NEARBY;

    for (int i = 0; i < 40 && goblin.aiState != AttackingRanged3; i++)
        game.tick();
    ASSERT_EQ(goblin.aiState, AttackingRanged3);
    EXPECT_EQ(goblin.currentActionLength, pSpriteFrameTable->pSpriteSFrames[goblin.spriteIds[ANIM_AtkRanged]].animationLength);
}

MM6_TEST(PortraitAnimationsPlay) {
    // Nodding crashed: MM6 repeats the portrait id in the middle of this animation. Waking up has no animation in MM6.
    Character &character = prepareDrinker();
    for (PortraitId portrait : {PORTRAIT_YES, PORTRAIT_NO, PORTRAIT_WAKE_UP}) {
        character.portrait = PORTRAIT_NORMAL;
        character.playEmotion(portrait, 0_ticks);
        for (Duration time; time < character.portraitTimeLength; time += 1_ticks)
            EXPECT_GT(pPortraitFrameTable->animationFrameIndex(pPortraitFrameTable->animationId(portrait), time), 0);
        game.tick(2);
    }
}

MM6_TEST(VoiceLinesHaveTheirOwnIds) {
    // MM6 files three voice lines under the ids of others, so they were never heard.
    for (auto [id, name] : std::initializer_list<std::pair<int, std::string_view>>{
             {5282, "MaleC41a"}, {5382, "MaleD41a"}, {5556, "MaleF28a"}, {5957, "GirlB28b"}, {6032, "GirlC16a"}, {6033, "GirlC16b"}}) {
        const SoundInfo *sound = pSoundList->soundInfo(static_cast<SoundId>(id));
        ASSERT_TRUE(sound) << name;
        EXPECT_EQ(sound->name, name);
    }
}

MM6_TEST(WrappedTextKeepsItsMargin) {
    // Lines after the first one of an indented text are drawn indented, but were wrapped as if they weren't, and ran out of the spell description.
    GUIFont *font = assets->pFontSmallnum.get();
    int margin = 80, width = 328;
    int wrapped = 0;
    for (SpellId spell : pSpellStats->pInfos.indices()) {
        const SpellInfo &info = pSpellStats->pInfos[spell];
        for (const std::string &text : {info.pBasicSkillDesc, info.pExpertSkillDesc, info.pMasterSkillDesc}) {
            std::string result = font->WrapText(fmt::format("\t{:03}{}", margin, text), width, 0);
            for (size_t pos = result.find('\n'); pos != std::string::npos; pos = result.find('\n', pos + 1)) {
                EXPECT_LE(margin + font->GetLineWidth(result.substr(pos + 1)), width) << result;
                wrapped++;
            }
        }
    }
    EXPECT_GT(wrapped, 0);
}

MM6_TEST(TeleportsKeepFacing) {
    // Teleports that don't name a direction turned the party to the east.
    goToMap(game, "d07.blv");
    pParty->_viewYaw = 1536;
    drink(game, 47);
    EXPECT_EQ(pParty->pos.toInt(), Vec3i(7, 3107, 1));
    EXPECT_EQ(pParty->_viewYaw, 1536);

    goToMap(game, "d08.blv");
    drink(game, 53);
    game.tick(1);
    game.pressGuiButton("Transition_Yes");
    game.tick(10); // The next map loads.
    EXPECT_EQ(pMapTable->pInfos[engine->_mm6MapId].fileName, "outc1.odm");
    EXPECT_EQ(pParty->_viewYaw, placementForStartPoint(MAP_START_POINT_PARTY)->yaw);
}

MM6_TEST(BarrelAlwaysHasAnItem) {
    // The barrel of the Abandoned Temple with a level 1 amulet was empty.
    goToMap(game, "d02.blv");
    drink(game, 17);
    EXPECT_EQ(pParty->pPickedItem.itemId, ItemId(130)); // The cheapest amulet.
}

MM6_TEST(StairsUnfoldWhileClimbing) {
    // Steps of the Silver Helm Outpost that unfold when the party walks up on the one before stayed folded.
    goToMap(game, "d07.blv");
    for (Actor &actor : pActors)
        actor.aiState = Removed;
    pParty->pos = Vec3f(-1750, 5488, 256);
    pParty->_viewYaw = 1024;
    game.tick(1);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE); // The button at the wall unfolds the first steps.
    game.tick(20);

    pParty->pos = Vec3f(-1400, 4810, 256);
    game.pressKey(PlatformKey::KEY_UP);
    for (int i = 0; i < 100 && pParty->pos.x > -2450; i++)
        game.tick(1);
    game.releaseKey(PlatformKey::KEY_UP);
    game.tick(20); // The party comes down on the landing.
    EXPECT_EQ(std::lround(pParty->pos.z), 641);
}

MM6_TEST(SecretDoorsDontOpenByBumping) {
    // A bump into a door runs the script of the floor in front of it, so the secret doors of the Abandoned Temple stay closed.
    goToMap(game, "d02.blv");
    for (Actor &actor : pActors)
        actor.aiState = Removed;
    pParty->pos = Vec3f(7810, 9700, -1880);
    pParty->_viewYaw = 1536;
    game.pressKey(PlatformKey::KEY_UP);
    game.tick(20);
    game.releaseKey(PlatformKey::KEY_UP);
    EXPECT_EQ(std::lround(pParty->pos.y), 9638);

    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick(20);
    game.pressKey(PlatformKey::KEY_UP);
    game.tick(20);
    game.releaseKey(PlatformKey::KEY_UP);
    EXPECT_LT(pParty->pos.y, 9500);
}

MM6_TEST(NoSlidingOnSlopes) {
    // The party slowly slid down every slope in a dungeon while standing still.
    goToMap(game, "t8.blv"); // Its entrance is on a slope.
    game.tick(5);
    Vec3f pos = pParty->pos;
    game.tick(20);
    EXPECT_EQ(pParty->pos, pos);
}

MM6_TEST(DoorstepsHaveAFloor) {
    // The game crashed at the first door of the Temple of Baa. It opens a bit too far and folds the outline of its doorstep.
    goToMap(game, "t1.blv");
    for (Actor &actor : pActors)
        actor.aiState = Removed;
    pParty->pos = Vec3f(-13766, 120, -256);
    pParty->_viewYaw = 0;
    game.tick(1);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick(20); // The door opens.
    game.pressKey(PlatformKey::KEY_UP);
    game.tick(10);
    game.releaseKey(PlatformKey::KEY_UP);
    EXPECT_GT(pParty->pos.x, -13600);
}

MM6_TEST(SteepSlopesCanBeClimbed) {
    // The way to the barrels of the Abandoned Temple leads over a steep rock that the party slid off.
    goToMap(game, "d02.blv");
    for (Actor &actor : pActors)
        actor.aiState = Removed;
    drink(game, 1); // The door on top of it.
    game.tick(30);
    pParty->pos = Vec3f(3330, 7150, -1167);
    pParty->_viewYaw = 512;
    game.pressKey(PlatformKey::KEY_UP);
    game.tick(30);
    game.releaseKey(PlatformKey::KEY_UP);
    EXPECT_GT(pParty->pos.y, 7600);
}

MM6_TEST(LowLedgesLiftTheParty) {
    // The party walked into the low platforms of the Hive and sank into the floor.
    goToMap(game, "hive.blv");
    for (Actor &actor : pActors)
        actor.aiState = Removed;
    pParty->pos = Vec3f(850, 8720, -767);
    pParty->_viewYaw = 768;
    game.pressKey(PlatformKey::KEY_UP);
    game.tick(1);
    game.releaseKey(PlatformKey::KEY_UP);
    game.tick(1);
    EXPECT_NEAR(pParty->pos.z, -730, 1);
}

MM6_TEST(FloorsEndAtTheirEdges) {
    // A thin triangle far away counted as the floor under the party in the Hive and lifted it off the ground.
    goToMap(game, "hive.blv");
    for (Actor &actor : pActors)
        actor.aiState = Removed;
    pParty->pos = Vec3f(3420.7f, 7718, -1541);
    game.tick(3);
    EXPECT_LT(pParty->pos.z, -1530);
}

MM6_TEST(MonstersStayOnBridges) {
    // Monsters that a hit pushed fell off the bridge of the Supreme Temple.
    goToMap(game, "t6.blv");
    Actor &monster = pActors[0];
    for (Actor &actor : pActors)
        actor.aiState = Removed;
    monster.aiState = InPain;
    monster.currentActionAnimation = ANIM_GotHit;
    monster.currentActionLength = 256_ticks;
    monster.currentActionTime = 0_ticks;
    monster.monsterInfo.flying = false;
    monster.pos = Vec3f(400, 200, 2065);
    monster.sectorId = pIndoor->GetSector(monster.pos);
    monster.velocity = Vec3f(700, -700, 0);
    game.tick(15);
    EXPECT_GT(monster.pos.z, 2060);
}

// Picks a topic in the conversation that a map event has started.
static void tell(EngineController &game, int npc, int topic) {
    SCOPED_TRACE(fmt::format("person {} topic {}", npc, topic));
    ASSERT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
    const NPCData &person = pNPCStats->pNPCData[npc];
    std::array<unsigned, 6> ids = {person.dialogue_1_evt_id, person.dialogue_2_evt_id, person.dialogue_3_evt_id,
                              person.dialogue_4_evt_id, person.dialogue_5_evt_id, person.dialogue_6_evt_id};
    auto line = std::ranges::find(ids, static_cast<unsigned>(topic));
    ASSERT_NE(line, ids.end());
    DialogueId option = static_cast<DialogueId>(std::to_underlying(DIALOGUE_SCRIPTED_LINE_1) + (line - ids.begin()));
    game.runGameRoutine([&] { static_cast<GUIWindow_Mm6Dialogue *>(pDialogueWindow.get())->selectOption(option); });
    game.tick(2);
    EXPECT_FALSE(current_npc_text.empty());
}

MM6_TEST(LordOfFire) {
    // The Lord of Fire wants two crystals from the chests of his hall put into the doors, and pays for it.
    prepareDrinker();
    goToMap(game, "d04.blv");
    drink(game, 52);
    game.tick(3);
    tell(game, 298, 357);
    leaveHouse(game);

    for (auto [chest, door] : {std::pair(41, 10), std::pair(44, 20)}) {
        EXPECT_FALSE(pParty->_questBits[static_cast<QuestBit>(71)]);
        take(game, "d04.blv", chest, 482);
        drink(game, door);
        game.tick(1);
    }
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(71)]);

    uint64_t experience = pParty->pCharacters[0].experience;
    drink(game, 52);
    game.tick(3);
    tell(game, 298, 360);
    leaveHouse(game);
    EXPECT_TRUE(everyoneHas(57));
    EXPECT_EQ(pParty->pCharacters[0].experience, experience + 10000);
}

MM6_TEST(GhostOfBalthasar) {
    // The ghost in the Lair of the Wolf wants the pearl of the werewolf leader.
    prepareDrinker();
    goToMap(game, "d17.blv");
    drink(game, 90);
    game.tick(3);
    for (int topic : {338, 339, 340, 341}) // Has nothing to give yet.
        tell(game, 295, topic);
    leaveHouse(game);
    EXPECT_FALSE(everyoneHas(51));

    loot(game, "d17.blv", "Werewolf Leader");
    pParty->placeHeldItemInInventoryOrDrop();
    ASSERT_TRUE(pParty->hasItem(static_cast<ItemId>(458)));
    uint64_t experience = pParty->pCharacters[0].experience;
    drink(game, 90);
    game.tick(3);
    tell(game, 295, 341);
    leaveHouse(game);
    EXPECT_FALSE(pParty->hasItem(static_cast<ItemId>(458)));
    EXPECT_TRUE(everyoneHas(51));
    EXPECT_EQ(pParty->pCharacters[0].experience, experience + 5000);
}

MM6_TEST(Statuettes) {
    // Five statuettes from a chest in Blackshire belong on pedestals all over Enroth, and make Twillen young again.
    prepareDrinker();
    ask(game, 253, 87, {351});
    leaveHouse(game);
    take(game, "outb2.odm", 73, 450);
    for (int item : {451, 452, 453, 454})
        EXPECT_TRUE(pParty->hasItem(static_cast<ItemId>(item))) << item;

    for (auto [map, event, item] : {std::tuple("outa1.odm", 103, 450), std::tuple("outb1.odm", 150, 451), std::tuple("outb3.odm", 105, 453),
                                    std::tuple("outc3.odm", 221, 452), std::tuple("outd2.odm", 221, 454)}) {
        goToMap(game, map);
        for (int i = 0; i < 4; i++)
            if (!pParty->pCharacters[i].inventory.find(static_cast<ItemId>(item)))
                pParty->setActiveCharacterIndex(i); // Somebody else carries the statuette.
        drink(game, event);
        game.tick(1);
    }
    uint64_t experience = pParty->pCharacters[0].experience;
    ask(game, 253, 41, {354});
    leaveHouse(game);
    EXPECT_TRUE(everyoneHas(56));
    EXPECT_EQ(pParty->pCharacters[0].experience, experience + 75000);
}

MM6_TEST(FarMonstersAreVisible) {
    // Monsters at the other end of a long hall in the Lair of the Wolf were not drawn.
    goToMap(game, "d17.blv");
    for (Actor &actor : pActors)
        actor.aiState = Removed;
    Actor &monster = pActors[0];
    monster.aiState = Standing;
    monster.moveSpeed = 0;
    monster.pos = Vec3f(0, 4096, 2);
    monster.sectorId = pIndoor->GetSector(monster.pos + Vec3f(0, 0, 60));
    pParty->pos = Vec3f(-512, 21504, 2);
    pBLVRenderParams->uPartySectorID = pIndoor->GetSector(pParty->pos + Vec3f(0, 0, 60));
    pParty->_viewYaw = TrigLUT.atan2(512, -17408);
    pParty->_viewPitch = 0;
    game.tick(1);
    EXPECT_TRUE(std::ranges::any_of(std::span(pBillboardRenderList).first(uNumBillboardsToDraw),
                                    [](const RenderBillboard &billboard) { return billboard.object_pid == Pid(OBJECT_Actor, 0); }));
}

MM6_TEST(PartyWithoutFloorGoesBack) {
    // The game quit when the party got to a place without a floor.
    goToMap(game, "d01.blv");
    game.tick(1);
    Vec3f pos = pParty->pos;
    pParty->pos = Vec3f(30000, 30000, 0);
    game.tick(1);
    EXPECT_EQ(pParty->pos, pos);
}

MM6_TEST(DungeonPuzzles) {
    // Altars, heads and shrines of the temples pay only when they are used in the right order.
    auto use = [&](std::initializer_list<int> events) {
        for (int event : events) {
            prepareDrinker();
            drink(game, event);
            game.tick(1);
        }
    };
    auto doorMoves = [](int id) {
        return std::ranges::any_of(pIndoor->doors, [&](const BLVDoor &door) { return door.doorId == id && door.state != DOOR_OPEN; });
    };

    Character &character = pParty->pCharacters[0];
    goToMap(game, "t5.blv");
    auto stats = character._stats;
    use({17, 19, 16, 18, 20, 21, 3}); // The last one is the door behind the altars.
    for (Attribute stat : {ATTRIBUTE_PERSONALITY, ATTRIBUTE_ACCURACY, ATTRIBUTE_MIGHT, ATTRIBUTE_ENDURANCE, ATTRIBUTE_SPEED, ATTRIBUTE_LUCK})
        EXPECT_EQ(character._stats[stat], stats[stat] + 5) << std::to_underlying(stat);
    EXPECT_TRUE(doorMoves(3));

    goToMap(game, "t7.blv");
    uint64_t experience = character.experience;
    use({40, 73, 74, 19, 75}); // The chest without its keys used to count as the second head.
    EXPECT_EQ(character.experience, experience);
    use({71, 72, 73, 74, 75}); // The spiral comes after the four small heads.
    EXPECT_EQ(character.experience, experience + 50000);

    goToMap(game, "t6.blv");
    int resistance = character.sResFireBase;
    use({43}); // The altars come first.
    EXPECT_EQ(character.sResFireBase, resistance);
    use({40, 41, 42, 43, 43});
    EXPECT_EQ(character.sResFireBase, resistance + 10);
}

MM6_TEST(LockedDoorTellsSo) {
    // The locked door of the Control Center said nothing.
    goToMap(game, "sci-fi.blv");
    pParty->pos = Vec3f(-1050, 4210, 394);
    pBLVRenderParams->uPartySectorID = pIndoor->GetSector(pParty->pos + Vec3f(0, 0, 60));
    pParty->_viewYaw = TrigLUT.uIntegerPi;
    pParty->_viewPitch = 0;
    game.tick(1);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick(1);
    EXPECT_EQ(engine->_statusBar->get(), levelString(5));
}

MM6_TEST(TorchesDontCatchSpace) {
    // Space did nothing in front of a head of the Superior Temple, the torches next to it caught the key.
    goToMap(game, "t7.blv");
    for (Actor &actor : pActors)
        actor.aiState = Removed;
    pParty->pos = Vec3f(-5504, -7100, 1);
    pBLVRenderParams->uPartySectorID = pIndoor->GetSector(pParty->pos + Vec3f(0, 0, 60));
    pParty->_viewYaw = TrigLUT.atan2(0, -1);
    pParty->_viewPitch = 0;
    game.tick(1);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick(1);
    EXPECT_EQ(engine->_statusBar->get(), levelString(15));
}

MM6_TEST(WallsReactToBumps) {
    // The two teleport walls of Castle Alamos and the locked door of the Control Center did nothing when the party walked into them.
    auto walkInto = [&](const std::string &map, Vec3f pos, Vec3f direction) {
        goToMap(game, map);
        for (Actor &actor : pActors)
            actor.aiState = Removed;
        pParty->pos = pos;
        pBLVRenderParams->uPartySectorID = pIndoor->GetSector(pos + Vec3f(0, 0, 60));
        pParty->_viewYaw = TrigLUT.atan2(direction.x, direction.y);
        pParty->_viewPitch = 0;
        game.tick(1);
        game.pressKey(PlatformKey::KEY_UP);
        game.tick(5);
        game.releaseKey(PlatformKey::KEY_UP);
    };
    walkInto("cd1.blv", Vec3f(-3500, 2928, 224), Vec3f(-1, 0, 0));
    EXPECT_GT(pParty->pos.y, 14000);
    walkInto("cd1.blv", Vec3f(-1312, 15260, 40), Vec3f(0, 1, 0));
    EXPECT_LT(pParty->pos.y, 8500);
    walkInto("sci-fi.blv", Vec3f(-1000, 4210, 394), Vec3f(-1, 0, 0));
    EXPECT_EQ(engine->_statusBar->get(), levelString(5));
}

MM6_TEST(AnybodyCarriesTheKey) {
    // Doors looked for their key only in the pack of the active character.
    goToMap(game, "d03.blv");
    for (Character &character : pParty->pCharacters)
        character.inventory.clear();
    pParty->setActiveCharacterIndex(0);
    auto door = std::ranges::find(pIndoor->doors, 4, &BLVDoor::doorId);
    ASSERT_NE(door, pIndoor->doors.end());
    drink(game, 4);
    EXPECT_EQ(door->state, DOOR_OPEN); // Nobody has the key.
    pParty->pCharacters[2].inventory.add(Item(static_cast<ItemId>(560)));
    drink(game, 4);
    EXPECT_NE(door->state, DOOR_OPEN);
    EXPECT_FALSE(pParty->hasItem(static_cast<ItemId>(560)));
}

MM6_TEST(NewGameForgetsPeople) {
    // A second game started with "quick start" kept the companions and topics of the first.
    pNPCStats->pNPCData[13].flags |= NPC_HIRED;
    pNPCStats->pNPCData[13].dialogue_1_evt_id = 19;
    game.startNewGame();
    EXPECT_FALSE(pNPCStats->pNPCData[13].Hired());
    EXPECT_EQ(pNPCStats->pNPCData[13].dialogue_1_evt_id, pNPCStats->pOriginalNPCData[13].dialogue_1_evt_id);
}

MM6_TEST(ScriptedFireballsAreHarmless) {
    // Fireballs that scripts throw did random damage or crashed the game.
    goToMap(game, "oute3.odm");
    pActors.clear();
    pParty->pos = Vec3f(-14320, 16272, 100);
    int health = pParty->pCharacters[0].health;
    drink(game, 220);
    bool hit = false;
    for (int i = 0; i < 20; i++) {
        game.tick();
        hit |= std::ranges::any_of(pSpriteObjects, [](const SpriteObject &sprite) { return sprite.uObjectDescID && sprite.spriteId == SPRITE_SPELL_FIRE_FIREBALL_IMPACT; });
    }
    EXPECT_TRUE(hit);
    EXPECT_EQ(pParty->pCharacters[0].health, health);
}

MM6_TEST(DevilLeavesThePlans) {
    // Devils leave no body, and the Devil of Baa took the plans for the main quest with it.
    goToMap(game, "zdwj02.blv");
    pActors.resize(1);
    EXPECT_EQ(pActors[0].carriedItemId, ITEM_MM6_DEVIL_PLANS);
    pParty->pos = pActors[0].pos + Vec3f(300, 0, 0);
    pParty->_viewYaw = 1024;
    pParty->_viewPitch = -120;
    game.runGameRoutine([] { Actor::Die(0); });
    game.tick(40); // The body disappears once the devil has fallen, and its last shots hit.
    EXPECT_EQ(pActors[0].aiState, Removed);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick(2);
    EXPECT_TRUE(pParty->hasItem(ITEM_MM6_DEVIL_PLANS));
    EXPECT_TRUE(pParty->_questBits[QBIT_MM6_FOUND_DEVIL_PLANS]);
}

MM6_TEST(DragonsLairStarts) {
    // Dragon's Lair has no start point, and starting the game right in it failed.
    goToMap(game, "zddb01.blv");
    EXPECT_NE(pParty->floor_face_id, -1);
}

// People who offer a topic, with the houses they live in.
static std::vector<std::pair<int, int>> peopleWithTopic(int eventId) {
    std::vector<std::pair<int, int>> result;
    for (int i = 1; i < pNPCStats->uNumNewNPCs; i++) {
        const NPCData &npc = pNPCStats->pNPCData[i];
        for (unsigned topic : {npc.dialogue_1_evt_id, npc.dialogue_2_evt_id, npc.dialogue_3_evt_id})
            if (topic == static_cast<unsigned>(eventId))
                result.emplace_back(i, std::to_underlying(npc.house));
    }
    return result;
}

MM6_TEST(Teachers) {
    // Every skill can be trained to expert and master, by those who are good enough. Prices and levels are from MM6.exe.
    struct Row {
        Skill skill;
        int expertPrice;
        int masterPrice;
        int masterLevel; // Zero if the level doesn't matter.
    };
    std::vector<Row> rows = {
        {SKILL_STAFF, 2000, 5000, 8}, {SKILL_SWORD, 2000, 0, 8}, {SKILL_DAGGER, 2000, 5000, 8}, {SKILL_AXE, 2000, 0, 0},
        {SKILL_SPEAR, 2000, 5000, 8}, {SKILL_BOW, 2000, 0, 8}, {SKILL_MACE, 2000, 5000, 8}, {SKILL_BLASTER, 2000, 5000, 0},
        {SKILL_SHIELD, 2000, 5000, 10}, {SKILL_LEATHER, 1000, 3000, 10}, {SKILL_CHAIN, 1000, 0, 10}, {SKILL_PLATE, 1000, 0, 0},
        {SKILL_FIRE, 1000, 4000, 12}, {SKILL_AIR, 1000, 4000, 0}, {SKILL_WATER, 1000, 4000, 12}, {SKILL_EARTH, 1000, 4000, 12},
        {SKILL_SPIRIT, 1000, 0, 0}, {SKILL_MIND, 1000, 4000, 12}, {SKILL_BODY, 1000, 4000, 12}, {SKILL_LIGHT, 2000, 0, 0},
        {SKILL_DARK, 2000, 0, 0}, {SKILL_ITEM_ID, 500, 2500, 7}, {SKILL_MERCHANT, 2000, 4000, 7}, {SKILL_REPAIR, 500, 2500, 7},
        {SKILL_BODYBUILDING, 500, 2500, 7}, {SKILL_MEDITATION, 500, 2500, 7}, {SKILL_PERCEPTION, 500, 2500, 7},
        {SKILL_DIPLOMACY, 500, 2500, 0}, {SKILL_TRAP_DISARM, 500, 2500, 7}, {SKILL_LEARNING, 2000, 5000, 7}
    };

    Character &character = prepareDrinker();
    ASSERT_TRUE(character.inventory.tryAdd(Item(static_cast<ItemId>(498))));
    ask(game, 102, 32, {290, 291}); // The master of axes teaches after his quest.
    leaveHouse(game);

    ASSERT_TRUE(character.inventory.tryAdd(Item(ITEM_BLASTER)));
    character.experience = 1000000;
    for (Attribute attribute : allStatAttributes())
        character._stats[attribute] = 40;
    for (int award = 8; award < 32; award++)
        character._achievedAwardsBits.set(static_cast<AwardId>(award)); // All promotions.

    for (int i = 0; i < rows.size(); i++) {
        const Row &row = rows[i];
        currentLocationInfo().reputation = row.skill == SKILL_DARK ? -1000 : 1000;
        for (bool isMaster : {false, true}) {
            auto people = peopleWithTopic(200 + 2 * i + isMaster);
            EXPECT_EQ(people.size(), isMaster ? 1 : 2) << i;
            for (auto [npc, house] : people) {
                SCOPED_TRACE(fmt::format("skill {} master {} house {}", i, isMaster, house));
                int level = isMaster ? row.masterLevel : 4;
                CombinedSkillValue unready(std::max(1, level - 1), isMaster ? MASTERY_EXPERT : MASTERY_NOVICE);
                CombinedSkillValue ready(std::max(1, level), unready.mastery());
                auto learn = [&](CombinedSkillValue skill) {
                    pParty->SetGold(10000);
                    character.setSkillValue(row.skill, skill);
                    ask(game, house, npc, {200 + 2 * i + isMaster});
                    game.runGameRoutine([] { selectHouseNPCDialogueOption(DIALOGUE_MASTERY_TEACHER_LEARN); });
                    leaveHouse(game);
                    return character.getSkillValue(row.skill).mastery();
                };
                if (level) {
                    EXPECT_EQ(learn(unready), unready.mastery());
                    EXPECT_EQ(pParty->GetGold(), 10000);
                }
                EXPECT_EQ(learn(ready), isMaster ? MASTERY_MASTER : MASTERY_EXPERT);
                EXPECT_EQ(pParty->GetGold(), 10000 - (isMaster ? row.masterPrice : row.expertPrice));
            }
        }
    }
}

MM6_TEST(GuildsSellTheirSpells) {
    // The party can join all guilds, and their books teach every spell except the last ones of light and dark magic.
    for (int event = 381; event <= 397; event++) {
        auto people = peopleWithTopic(event);
        ASSERT_FALSE(people.empty()) << event;
        prepareDrinker();
        pParty->SetGold(1000);
        ask(game, people[0].second, people[0].first, {event});
        game.runGameRoutine([] { selectHouseNPCDialogueOption(DIALOGUE_MAGIC_GUILD_JOIN); });
        leaveHouse(game);
        for (const Character &member : pParty->pCharacters)
            EXPECT_TRUE(member._achievedAwardsBits[static_cast<AwardId>(event - 381 + 64)]) << event;
    }

    Character &character = prepareDrinker();
    std::ranges::fill(character.bHaveSpell, false);
    character.inventory.clear();
    for (Skill skill : allMagicSkills())
        character.setSkillValue(skill, CombinedSkillValue::novice());
    for (int house = 120; house <= 136; house += 2) { // The better guild of each school.
        SCOPED_TRACE(house);
        for (int visit = 0; visit < 8; visit++) {
            pParty->SetGold(1000000);
            game.runGameRoutine([&] {
                std::ranges::fill(pParty->PartyTimes.guildNextRefreshTime, Time());
                pParty->GetPlayingTime() = Time::fromDays(400) + Duration::fromHours(house == 136 ? 23 : 12); // The dark guild opens at night.
                ASSERT_TRUE(enterHouse(static_cast<HouseId>(house)));
                createHouseUI(static_cast<HouseId>(house));
            });
            game.tick(2);
            game.pressAndReleaseButton(BUTTON_LEFT, pDialogueWindow->GetControl(pDialogueWindow->pStartingPosActiveItem)->rect.center());
            game.tick(2);
            for (int i = 0; i < 12; i++) {
                game.pressAndReleaseButton(BUTTON_LEFT, 47 + 70 * (i % 6), i < 6 ? 110 : 270);
                game.tick(1);
                game.runGameRoutine([&] {
                    InventoryEntry book = character.inventory.entry(Pointi(0, 0));
                    ASSERT_TRUE(book);
                    pParty->pPickedItem = character.inventory.take(book);
                    character.useItem(0, true);
                    pParty->pPickedItem.Reset(); // A spell that is known already.
                });
            }
            leaveHouse(game);
        }
    }
    std::vector<int> unknown;
    for (int spell = 1; spell <= 99; spell++)
        if (!character.bHaveSpell[static_cast<SpellId>(spell)])
            unknown.push_back(spell);
    EXPECT_EQ(unknown, std::vector({std::to_underlying(SPELL_MM6_DIVINE_INTERVENTION) + 0, std::to_underlying(SPELL_MM6_DARK_CONTAINMENT) + 0}));
}

// Walks around a thing with an event until Space triggers it.
static bool useThing(EngineController &game, int eventId, std::function<bool()> isDone) {
    Vec3f center;
    for (const BLVFace &face : pOutdoor->faces)
        if (face.eventId == eventId && face.Clickable())
            center = face.boundingBox.center();
    for (const LevelDecoration &decoration : pLevelDecorations)
        if (decoration.uEventID == eventId)
            center = decoration.vPosition;
    for (float distance : {150.0f, 250.0f, 400.0f, 600.0f, 800.0f}) {
        for (int yaw = 0; yaw < 2048; yaw += 256) {
            prepareDrinker();
            Vec3f pos = center - Vec3f::fromPolar(distance, yaw, 0);
            int faceId = 0;
            bool isOnWater = false;
            pos.z = ODM_GetFloorLevel(pos + Vec3f(0, 0, 200), &isOnWater, &faceId);
            pParty->pos = pos;
            pParty->velocity = Vec3f();
            pParty->uFallStartZ = pos.z;
            pParty->_viewYaw = yaw;
            pParty->_viewPitch = 0;
            game.tick(2);
            game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
            game.tick(2);
            bool result = isDone();
            leaveHouse(game); // Closes messages and chests too.
            if (result)
                return true;
        }
    }
    return false;
}

MM6_TEST(AttackingAfterARest) {
    // After a rest right after a fight the attack key did nothing until a portrait was clicked.
    goToPeacefulMap(game, "d01.blv");
    for (int i = 0; i < 4; i++) {
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick(1);
    }
    ASSERT_FALSE(pParty->hasActiveCharacter());
    pParty->pCharacters[0].health = 1;
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick(3);
    game.pressGuiButton("Rest_RestAndHeal");
    for (int i = 0; i < 1000 && (i < 2 || current_screen_type == SCREEN_REST); i++)
        game.tick(1);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_EQ(pParty->pCharacters[0].health, pParty->pCharacters[0].GetMaxHealth());
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick(1);
    EXPECT_TRUE(std::ranges::any_of(pParty->pCharacters, [](const Character &character) { return character.timeToRecovery > 0_ticks; }));
}

MM6_TEST(ObeliskTreasure) {
    // The treasure of the obelisks opens once all of them have been read, and holds the two spell books that no guild sells.
    auto openTreasure = [&] {
        goToPeacefulMap(game, "outb3.odm");
        return useThing(game, 108, [] { return current_screen_type == SCREEN_CHEST; });
    };
    pParty->SetGold(0);
    EXPECT_FALSE(openTreasure());

    int questBit = 361;
    for (auto [map, event] : std::vector<std::pair<std::string, int>>{
        {"outa2.odm", 200}, {"outa3.odm", 210}, {"outb1.odm", 152}, {"outb2.odm", 212}, {"outb3.odm", 107}, {"outc1.odm", 213}, {"outc2.odm", 213},
        {"outc3.odm", 223}, {"outd1.odm", 224}, {"outd2.odm", 223}, {"outd3.odm", 232}, {"oute1.odm", 227}, {"oute2.odm", 212}, {"oute3.odm", 240}}) {
        goToPeacefulMap(game, map);
        EXPECT_TRUE(useThing(game, event, [&] { return pParty->_questBits[static_cast<QuestBit>(questBit)]; })) << map;
        questBit++;
    }

    ASSERT_TRUE(openTreasure());
    EXPECT_EQ(pParty->GetGold(), 250000);
    std::vector<int> items;
    for (InventoryEntry entry : vChests[6].inventory.entries())
        items.push_back(std::to_underlying(entry->itemId));
    std::ranges::sort(items);
    EXPECT_EQ(items, std::vector({387, 398, 412, 413, 414}));
}

MM6_TEST(ShrinesOfTheMonth) {
    // Each shrine helps in its own month and only once, with 10 points on the first visit and 3 in later years.
    std::vector<std::pair<std::string, int>> shrines = { // By month.
        {"outd2.odm", 261}, {"oute2.odm", 261}, {"outd1.odm", 261}, {"outc1.odm", 261}, {"outc2.odm", 261}, {"outc3.odm", 261},
        {"oute3.odm", 261}, {"outb1.odm", 262}, {"outd3.odm", 261}, {"outb1.odm", 261}, {"oute1.odm", 261}, {"outb2.odm", 261}};
    auto valuesOf = [](const Character &character) {
        return std::vector<int>{character._stats[ATTRIBUTE_MIGHT], character._stats[ATTRIBUTE_INTELLIGENCE], character._stats[ATTRIBUTE_PERSONALITY],
                                character._stats[ATTRIBUTE_ENDURANCE], character._stats[ATTRIBUTE_ACCURACY], character._stats[ATTRIBUTE_SPEED],
                                character._stats[ATTRIBUTE_LUCK], character.sResFireBase, character.sResAirBase, character.sResWaterBase,
                                character.sResBodyBase, character.sResMindBase};
    };
    for (int month = 0; month < 12; month++) {
        auto [map, event] = shrines[month];
        SCOPED_TRACE(map);
        goToPeacefulMap(game, map);
        auto gainAt = [&](int year, int visitMonth) {
            int before = valuesOf(pParty->pCharacters[3])[month];
            pParty->GetPlayingTime() = Time::fromDays(28 * (12 * year + visitMonth) + 10) + Duration::fromHours(12);
            game.tick(1);
            useThing(game, event, [&] { return valuesOf(pParty->pCharacters[3])[month] != before; });
            return valuesOf(pParty->pCharacters[3])[month] - before;
        };
        pParty->_questBits.reset(static_cast<QuestBit>(206)); // The Seer resets it every month.
        EXPECT_EQ(gainAt(1, (month + 1) % 12), 0);
        EXPECT_EQ(gainAt(1, month), 10);
        EXPECT_EQ(gainAt(1, month), 0);
        pParty->_questBits.reset(static_cast<QuestBit>(206));
        EXPECT_EQ(gainAt(2, month), 3);
    }
}

MM6_TEST(Collectors) {
    // Collectors pay for each thing they get, whoever carries it.
    struct Row {
        int house;
        int npc;
        int topic;
        int item;
        int gold;
    };
    for (const Row &row : std::vector<Row>{
        {327, 329, 113, 462, 2000}, {525, 369, 114, 465, 1000}, {526, 370, 115, 470, 5}, {330, 179, 116, 471, 10}, {524, 368, 117, 472, 1000},
        {527, 371, 118, 473, 300}, {528, 372, 119, 476, 500}, {530, 374, 120, 477, 25}, {531, 375, 121, 482, 500}, {472, 288, 312, 474, 300}}) {
        SCOPED_TRACE(row.item);
        for (int carrier = -1; carrier < 4; carrier++) {
            prepareDrinker();
            ItemId itemId = static_cast<ItemId>(row.item);
            if (carrier >= 0)
                ASSERT_TRUE(pParty->pCharacters[carrier].inventory.tryAdd(Item(itemId)));
            int gold = pParty->GetGold();
            ask(game, row.house, row.npc, {row.topic});
            leaveHouse(game);
            EXPECT_EQ(pParty->GetGold() - gold, carrier >= 0 ? row.gold : 0);
            for (Character &character : pParty->pCharacters)
                EXPECT_FALSE(character.inventory.find(itemId));
        }
    }
}

MM6_TEST(TraitorOnTheCouncil) {
    // Silvertongue is unmasked with the letter from the temple of Baa.
    Character &character = prepareDrinker();
    auto carries = [&](int id) { return !!character.inventory.find(static_cast<ItemId>(id)); };
    for (Character &member : pParty->pCharacters)
        member._achievedAwardsBits.set(static_cast<AwardId>(2)); // Humphrey's help, or Silvertongue doesn't refuse to vote.

    ask(game, 165, 304, {380});
    leaveHouse(game);
    ask(game, 154, 4, {101});
    leaveHouse(game);
    EXPECT_TRUE(carries(485));
    ASSERT_TRUE(character.inventory.tryAdd(Item(static_cast<ItemId>(502))));
    ask(game, 154, 4, {102});
    leaveHouse(game);
    int reputation = currentLocationInfo().reputation;
    ask(game, 165, 304, {380});
    leaveHouse(game);

    EXPECT_FALSE(carries(502));
    EXPECT_TRUE(character._achievedAwardsBits[static_cast<AwardId>(32)]);
    EXPECT_EQ(currentLocationInfo().reputation, reputation + 200);
    EXPECT_EQ(std::to_underlying(pNPCStats->pNPCData[304].house), 0);
}

MM6_TEST(CorruptedSilverHelms) {
    // The proof against the Silver Helms can go to either lord, and brings gold and experience only once.
    for (bool isStoneFirst : {false, true}) {
        SCOPED_TRACE(isStoneFirst);
        Character &character = prepareDrinker();
        game.runGameRoutine([] { runEvent(EvtContext(EVT_SOURCE_GLOBAL, 300)); }); // The ghost of John Silver tells about the ankh.
        ASSERT_TRUE(character.inventory.tryAdd(Item(static_cast<ItemId>(448))));
        int gold = pParty->GetGold();
        uint64_t experience = character.experience;
        if (!isStoneFirst) {
            ask(game, 162, 14, {362});
            leaveHouse(game);
        }
        ask(game, 160, 16, {isStoneFirst ? 363 : 364});
        leaveHouse(game);
        EXPECT_EQ(pParty->GetGold() - gold, 5000);
        EXPECT_EQ(character.experience - experience, 10000);
        EXPECT_EQ(pNPCStats->pNPCData[14].dialogue_3_evt_id, 0);
        EXPECT_EQ(pNPCStats->pNPCData[16].dialogue_3_evt_id, 0);
    }
}

MM6_TEST(DrinkForTheCursed) {
    // The drink in Agar's Laboratory kills everybody except the cursed, who get 50 intellect once.
    goToMap(game, "d19.blv");
    pActors.clear();
    Character &character = prepareDrinker();
    int intellect = character._stats[ATTRIBUTE_INTELLIGENCE];
    drink(game, 35);
    EXPECT_TRUE(character.IsDead());
    for (int i = 0; i < 2; i++) {
        character.conditions.resetAll();
        character.SetCondition(CONDITION_CURSED, 0);
        drink(game, 35);
        EXPECT_EQ(character._stats[ATTRIBUTE_INTELLIGENCE], intellect + 50);
    }
}

MM6_TEST(TrainingHalls) {
    // Every training hall trains up to its own level, and the one of Free Haven has no limit.
    for (auto [house, limit] : std::initializer_list<std::pair<int, int>>{
        {79, 15}, {80, 60}, {81, 40}, {83, 20}, {84, 100}, {85, 200}, {86, 30}, {87, 80}, {88, 50}, {82, 1000}}) {
        SCOPED_TRACE(house);
        for (int level : {limit - 1, limit}) {
            Character &character = prepareDrinker();
            pParty->GetPlayingTime() += Duration::fromHours(36 - pParty->uCurrentHour); // Noon.
            game.tick(1);
            pParty->SetGold(1000000);
            character.uLevel = level;
            character.uSkillPoints = 0;
            character.experience = 1000000000;
            game.runGameRoutine([&] {
                ASSERT_TRUE(enterHouse(static_cast<HouseId>(house)));
                createHouseUI(static_cast<HouseId>(house));
            });
            game.tick(2);
            game.pressAndReleaseButton(BUTTON_LEFT, pDialogueWindow->GetControl(pDialogueWindow->pStartingPosActiveItem)->rect.center());
            game.tick(2);
            leaveHouse(game);

            bool isTrained = level < limit || house == 82;
            EXPECT_EQ(character.uLevel, level + isTrained);
            EXPECT_EQ(character.uSkillPoints, isTrained ? (level + 1) / 10 + 5 : 0);
            EXPECT_EQ(pParty->GetGold() < 1000000, isTrained);
        }
    }
}

MM6_TEST(CuresFromTheSpellBook) {
    // Every bad condition has a spell in the book that takes it away.
    prepareDrinker();
    Character &patient = pParty->pCharacters[1];
    for (auto [spell, condition] : std::initializer_list<std::pair<SpellId, Condition>>{
        {SPELL_MM6_AWAKEN, CONDITION_SLEEP}, {SPELL_MM6_STONE_TO_FLESH, CONDITION_PETRIFIED}, {SPELL_MM6_REMOVE_CURSE, CONDITION_CURSED},
        {SPELL_MM6_RAISE_DEAD, CONDITION_DEAD}, {SPELL_MM6_RESURRECTION, CONDITION_ERADICATED}, {SPELL_MM6_REMOVE_FEAR, CONDITION_FEAR},
        {SPELL_MM6_CURE_PARALYSIS, CONDITION_PARALYZED}, {SPELL_MM6_CURE_INSANITY, CONDITION_INSANE}, {SPELL_MM6_CURE_WEAKNESS, CONDITION_WEAK},
        {SPELL_MM6_CURE_POISON, CONDITION_POISON_SEVERE}, {SPELL_MM6_CURE_DISEASE, CONDITION_DISEASE_SEVERE}}) {
        for (Mastery mastery : {MASTERY_NOVICE, MASTERY_EXPERT, MASTERY_MASTER}) {
            SCOPED_TRACE(fmt::format("spell {} mastery {}", std::to_underlying(spell), std::to_underlying(mastery)));
            Character &caster = prepareDrinker();
            caster.bHaveSpell[spell] = true;
            caster.setSkillValue(skillForSpell(spell), CombinedSkillValue(10, mastery));
            caster.mana = 100;
            caster.timeToRecovery = 0_ticks;
            patient.conditions.resetAll();
            patient.conditions.set(condition, pParty->GetPlayingTime() - Duration::fromMinutes(10));

            game.pressAndReleaseKey(PlatformKey::KEY_C);
            game.tick(1);
            game.pressGuiButton(fmt::format("SpellBook_School{}", std::to_underlying(magicSchoolForSpell(spell))));
            game.tick(1);
            for (int i = 0; i < 2; i++) {
                game.pressGuiButton(fmt::format("SpellBook_Spell{}", spellIndexInMagicSchool(spell)));
                game.tick(1);
            }
            game.tick(1); // The book closes, and then the spell asks for a target.
            if (spell != SPELL_MM6_AWAKEN) // Wakes everybody at once.
                game.pressAndReleaseButton(BUTTON_LEFT, 165, 420); // The second portrait.
            game.tick(1);
            EXPECT_FALSE(patient.conditions.has(condition));
            EXPECT_EQ(caster.mana, 100 - pSpellDatas[spell].mana_per_skill[mastery]);
        }
    }
}

MM6_TEST(ShotsStopAtWalls) {
    // Shots flew through walls when they crossed several rooms in one frame, or along a wall that the party stood next to.
    struct Row {
        std::string map;
        Vec3f pos;
        int yaw;
        int wall;
    };
    for (const Row &row : std::vector<Row>{
        {"cd1.blv", Vec3f(-1408, 6128, -276), 1659, 364}, {"hive.blv", Vec3f(5696, 11200, -1530), 419, 1941}, {"d01.blv", Vec3f(1984, 2278, -768), 1059, 385}}) {
        SCOPED_TRACE(row.map);
        goToPeacefulMap(game, row.map);
        Character &character = prepareDrinker();
        character.inventory.clear();
        character.inventory.equip(ITEM_SLOT_MAIN_HAND, Item(ITEM_BLASTER));
        character.setSkillValue(SKILL_BLASTER, CombinedSkillValue(10, MASTERY_NOVICE));
        character.timeToRecovery = 0_ticks;
        pParty->pos = row.pos;
        pParty->velocity = Vec3f();
        pParty->uFallStartZ = row.pos.z;
        pParty->_viewYaw = row.yaw;
        pParty->_viewPitch = 0;
        game.tick(1);
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick(1);
        EXPECT_GT(character.timeToRecovery, 0_ticks); // The shot went off.

        for (int i = 0; i < 5; i++) {
            game.tick(1);
            for (const SpriteObject &shot : pSpriteObjects)
                if (shot.uObjectDescID && shot.spell_caster_pid == Pid(OBJECT_Character, 0))
                    EXPECT_GT(pIndoor->faces[row.wall].facePlane.signedDistanceTo(shot.vPosition), -1);
        }
    }
}

MM6_TEST(ShiftedRussianTexts) {
    // Lines are missing in the Russian texts of two maps, so shrines, an obelisk and bones showed the text of something else.
    auto isBefore = [](int first, int second) { return levelString(first).starts_with("+10") && levelString(second).starts_with("+3"); };
    goToMap(game, "outb1.odm");
    EXPECT_TRUE(isBefore(16, 17)); // Shrine of cold.
    EXPECT_TRUE(isBefore(23, 24)); // Shrine of fire.
    EXPECT_TRUE(levelString(19).contains("_")); // Obelisk clue (English or Russian).
    EXPECT_FALSE(levelString(15).empty());

    goToMap(game, "d05.blv");
    for (int bones : {25, 26, 31})
        EXPECT_TRUE(levelString(bones).contains("+5")) << bones;
    EXPECT_EQ(levelString(29), "");
    EXPECT_FALSE(levelString(28).empty());
}

MM6_TEST(ViewAngles) {
    // The view had the angles of MM7, so everything outdoors looked a quarter too small, and dungeons a bit too close.
    goToMap(game, "oute3.odm");
    game.tick(1);
    EXPECT_NEAR(pCamera3D->ViewPlaneDistPixels, 400, 1); // Same as in the original.

    goToMap(game, "d01.blv");
    game.tick(1);
    EXPECT_NEAR(pCamera3D->ViewPlaneDistPixels, 369, 1);
    EXPECT_NEAR(pCamera3D->horizonY(), 162, 1); // It was in the middle of the view, 18 pixels lower.
}

MM6_TEST(LowCavesAndHangingBraziers) {
    // The party got stuck in low caves, between the floor and the ceiling, and at braziers that hang above its feet.
    struct {
        std::string name;
        Vec3f pos;
        int yaw;
        float distance;
    } rows[] = {
        {"low cave", Vec3f(19197, -655, -280), 448, 250},
        {"brazier", Vec3f(3321, 3850, -633), 256, 300},
    };
    goToPeacefulMap(game, "d02.blv");
    ::application->component<EngineDeterministicComponent>()->restart(16, RANDOM_ENGINE_MERSENNE_TWISTER); // 62 frames per second.
    for (const auto &row : rows) {
        pParty->pos = row.pos;
        pParty->_viewYaw = row.yaw;
        game.pressKey(PlatformKey::KEY_UP);
        game.tick(50);
        game.releaseKey(PlatformKey::KEY_UP);
        game.tick(10); // Slow down.
        EXPECT_GT((pParty->pos - row.pos).length(), row.distance) << row.name;
    }
}

MM6_TEST(WalkingSpeed) {
    // Strafing was half again too fast outdoors, and in dungeons the party and monsters were slower the more frames there were.
    // Returns units per second.
    auto speed = [&](std::initializer_list<PlatformKey> keys) {
        for (PlatformKey key : keys)
            game.pressKey(key);
        game.tick(10); // Pick up speed.
        Vec3f start = pParty->pos;
        game.tick(50);
        float result = (pParty->pos - start).xy().length() / 0.4f;
        for (PlatformKey key : keys)
            game.releaseKey(key);
        game.tick(10); // Slow down.
        return result;
    };

    struct {
        std::string map;
        Vec3f pos;
        int yaw;
    } rows[] = {
        {"oute3.odm", Vec3f(-9963, -5826, 161), 0},
        {"d01.blv", Vec3f(576, 6700, 193), 1536},
    };
    for (const auto &row : rows) {
        SCOPED_TRACE(row.map);
        goToMap(game, row.map);
        ::application->component<EngineDeterministicComponent>()->restart(8, RANDOM_ENGINE_MERSENNE_TWISTER); // 125 frames per second.
        pActors.clear();
        pParty->pos = row.pos;
        pParty->_viewYaw = row.yaw;
        EXPECT_NEAR(speed({PlatformKey::KEY_CONTROL, PlatformKey::KEY_RIGHT}), 192, 8); // Same as in the original.
        EXPECT_NEAR(speed({PlatformKey::KEY_UP}), 768, 16);
    }
}

GAME_TEST(Mm6, AcidBurstHitSound) {
    // Acid Burst hit without a sound.
    if (!engine->resources()->isMm6())
        GTEST_SKIP() << "Needs the data of MM6.";
    auto soundsTape = tapes.sounds();
    game.startNewGame();
    goToPeacefulMap(game, "d01.blv");
    pParty->pos = Vec3f(1984, 2278, -768);
    pParty->uFallStartZ = pParty->pos.z;
    game.tick(1);
    test.startTaping();
    Vec3f eye = pParty->pos + Vec3f(0, 0, pParty->eyeLevel);
    castScriptSpellMm6(SPELL_MM6_ACID_BURST, MASTERY_NOVICE, 1, eye, eye + Vec3f(-1000, -100, 0));
    game.tick(10); // The spell flies to the wall.
    EXPECT_EQ(soundsTape.flatten(), tape(SoundId(12070), SoundId(12071)));
}

GAME_TEST(Mm6, NearestMonstersAreHeard) {
    // Monsters were silent while another one made the same sound, and could be heard from any distance.
    if (!engine->resources()->isMm6())
        GTEST_SKIP() << "Needs the data of MM6.";
    auto soundsTape = tapes.sounds();
    game.startNewGame();
    goToPeacefulMap(game, "oute3.odm");
    pActors.resize(7);
    for (Actor &actor : pActors)
        actor.aiState = Removed;
    game.tick(1);
    test.startTaping();
    auto makeSound = [&](int id, float distance, SoundId sound) {
        pActors[id].pos = pParty->pos + Vec3f(distance, 0, 0);
        pAudioPlayer->playSound(sound, SOUND_MODE_PID, Pid(OBJECT_Actor, id));
        game.tick(1);
    };
    makeSound(0, 4200, SOUND_gong); // Too far away.
    makeSound(1, 1000, SOUND_shoot_bow01);
    makeSound(2, 1000, SOUND_shoot_blaster01);
    makeSound(3, 1000, SOUND_shoot_bow01);
    makeSound(4, 1000, SOUND_shoot_blaster01);
    makeSound(5, 2000, SOUND_flute); // Four nearer monsters are heard already.
    makeSound(6, 500, SOUND_chimes);
    EXPECT_EQ(soundsTape.flatten(), tape(SOUND_shoot_bow01, SOUND_shoot_blaster01, SOUND_shoot_bow01, SOUND_shoot_blaster01, SOUND_chimes));
}

GAME_TEST(Mm6, ClosingChestClicks) {
    // Closing a chest was silent.
    if (!engine->resources()->isMm6())
        GTEST_SKIP() << "Needs the data of MM6.";
    auto soundsTape = tapes.sounds();
    game.startNewGame();
    goToPeacefulMap(game, "oute3.odm");
    game.tick(1);
    test.startTaping();
    Chest::open(1, Pid());
    game.tick(1);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(1);
    EXPECT_EQ(soundsTape.flatten(), tape(SOUND_openchest0101, SOUND_StartMainChoice02));
}

GAME_TEST(Mm6, ArrowsThatHitAreHeard) {
    // Arrows that hit a character were silent.
    if (!engine->resources()->isMm6())
        GTEST_SKIP() << "Needs the data of MM6.";
    auto soundsTape = tapes.sounds();
    auto healthTape = charTapes.hps();
    game.startNewGame();
    goToMap(game, "oute3.odm");
    pActors.resize(1);
    pActors[0].pos = pParty->pos + Vec3f(500, 0, 0);
    pActors[0].monsterInfo.level = 100; // Always hits.
    pActors[0].monsterInfo.attack1DamageBonus = 5;
    test.startTaping();
    game.tick(1);
    game.runGameRoutine([] {
        AIDirection direction;
        Actor::GetDirectionInfo(Pid(OBJECT_Actor, 0), Pid::character(0), &direction, 0);
        Actor::AI_RangedAttack(0, &direction, MONSTER_PROJECTILE_ARROW, ABILITY_ATTACK1);
    });
    game.tick(1);
    EXPECT_GT(healthTape.size(), 1);
    EXPECT_CONTAINS(soundsTape.flatten(), SOUND_MM6_ARROW_HIT);
}

GAME_TEST(Mm6, YellingIsHeard) {
    // Characters yelled without a sound.
    if (!engine->resources()->isMm6())
        GTEST_SKIP() << "Needs the data of MM6.";
    auto soundsTape = tapes.sounds();
    game.startNewGame();
    goToPeacefulMap(game, "oute3.odm");
    pParty->pCharacters[0].uSex = SEX_MALE;
    pParty->pCharacters[1].uSex = SEX_FEMALE;
    game.tick(1);
    test.startTaping();
    auto yell = [&] {
        game.pressKey(PlatformKey::KEY_Y);
        game.tick(1);
        game.releaseKey(PlatformKey::KEY_Y);
        game.tick(1);
    };
    yell();
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_2);
    game.tick(1);
    yell();
    EXPECT_EQ(soundsTape.flatten(), tape(SOUND_MM6_MALE_YELL, SOUND_MM6_FEMALE_YELL));
}

GAME_TEST(Mm6, StableWithoutCoachesIgnoresClicks) {
    // On days without a coach, clicking on "come back another day" beeped.
    if (!engine->resources()->isMm6())
        GTEST_SKIP() << "Needs the data of MM6.";
    auto soundsTape = tapes.sounds();
    game.startNewGame();
    goToPeacefulMap(game, "oute3.odm");
    pParty->SetGold(1000);
    pParty->GetPlayingTime() += Duration::fromDays(1); // No coach leaves on the second day.
    game.tick(1);
    ASSERT_TRUE(enterHouse(HouseId(48)));
    createHouseUI(HouseId(48));
    game.tick(5);
    test.startTaping();
    game.moveMouse(560, 215);
    game.tick(1);
    game.pressAndReleaseButton(BUTTON_LEFT, 560, 215);
    game.tick(2);
    EXPECT_MISSES(soundsTape.flatten(), SOUND_error);
}

MM6_TEST(HiddenCoachesCannotBePicked) {
    // The arrow keys picked coaches that don't leave today, and even ones that don't exist, which crashed the game.
    goToPeacefulMap(game, "oute3.odm");
    pParty->SetGold(1000);
    game.runGameRoutine([] {
        ASSERT_TRUE(enterHouse(HouseId(48)));
        createHouseUI(HouseId(48));
    });
    game.tick(2);
    int coach = pDialogueWindow->pCurrentPosActiveItem; // The only one of this stable.
    for (PlatformKey key : {PlatformKey::KEY_DOWN, PlatformKey::KEY_DOWN, PlatformKey::KEY_UP}) {
        game.pressAndReleaseKey(key);
        game.tick(1);
        EXPECT_EQ(pDialogueWindow->pCurrentPosActiveItem, coach);
    }
    EXPECT_EQ(pParty->GetGold(), 1000);
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick(2);
    EXPECT_LT(pParty->GetGold(), 1000);
}

GAME_TEST(Mm6, RunningBackwardsSoundsLikeRunning) {
    // Running backwards in a dungeon sounded like walking.
    if (!engine->resources()->isMm6())
        GTEST_SKIP() << "Needs the data of MM6.";
    auto stepsTape = tapes.custom([] { return pParty->currentWalkingSound; });
    game.startNewGame();
    goToPeacefulMap(game, "d01.blv");
    pParty->pos = Vec3f(478, 6894, 193);
    pParty->_viewYaw = 512; // The corridor is behind the party.
    engine->config->settings.AlwaysRun.setValue(true);
    game.tick(5);
    test.startTaping();
    game.tick(1);
    game.pressKey(PlatformKey::KEY_DOWN);
    game.tick(2);
    game.releaseKey(PlatformKey::KEY_DOWN);
    EXPECT_EQ(stepsTape, tape(SOUND_Invalid, SOUND_RunWood));
}

GAME_TEST(Mm6, StandingOnTileBorders) {
    // The game quit when the party was less than a thousandth of a unit away from the border of a sloped tile.
    if (!engine->resources()->isMm6())
        GTEST_SKIP() << "Needs the data of MM6.";
    game.startNewGame();
    goToPeacefulMap(game, "oute3.odm");
    pParty->pos = Vec3f(-22528, -0.00001f, 1330);
    game.tick(1);
    EXPECT_EQ(uGameState, GAME_STATE_PLAYING);
}

GAME_TEST(Mm6, ChandeliersGiveLight) {
    // Chandeliers, braziers and crystals in dungeons gave no light, only torches did.
    if (!engine->resources()->isMm6())
        GTEST_SKIP() << "Needs the data of MM6.";
    game.startNewGame();
    goToMap(game, "d19.blv");
    EXPECT_EQ(pStationaryLightsStack->uNumLightsActive, 3);
}

GAME_TEST(Mm6, MonsterGroupsSpreadOut) {
    // All monsters of a group stood on the same spot when the party entered a map for the first time.
    if (!engine->resources()->isMm6())
        GTEST_SKIP() << "Needs the data of MM6.";
    game.startNewGame();
    goToMap(game, "outd2.odm");
    std::map<std::pair<float, float>, int> crowds;
    for (const Actor &actor : pActors)
        crowds[{actor.initialPosition.x, actor.initialPosition.y}]++;
    EXPECT_LE(std::ranges::max(crowds | std::views::values), 2);
}

GAME_TEST(Mm6, SaveAndMainMenuPictures) {
    // The scroll marker of the load menu was an X, the time had two spaces after it, and the buttons of the main menu
    // showed a box around them under the mouse.
    if (!engine->resources()->isMm6())
        GTEST_SKIP() << "Needs the data of MM6.";
    auto textTape = tapes.allGUIWindowsText();
    auto pictureTape = tapes.hudTextures();
    game.startNewGame();
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick(1);
    test.startTaping();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_LoadGame");
    game.tick(3);
    game.pressGuiButton("LoadMenu_Slot0");
    game.tick(1);
    EXPECT_MISSES(pictureTape.flatten(), "con_x");
    EXPECT_TRUE(std::ranges::any_of(textTape.flatten(), [](std::string_view text) {
        return text.contains(fmt::format("9:00{}\n1 ", localization->amPm(false)));
    }));

    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(1);
    game.goToMainMenu();
    game.hoverGuiButton("MainMenu_LoadGame");
    game.tick(1);
    EXPECT_TRUE(std::ranges::any_of(pictureTape.flatten(), [](std::string_view name) {
        return name.starts_with("start0") && name.ends_with("b"); // The button glows, any step will do.
    }));
    EXPECT_MISSES(pictureTape.flatten(), "mmloa1");
}

GAME_TEST(Mm6, LuckDoesNotReducePhysicalDamage) {
    // Lucky characters often took only half the damage of blows, arrows and falling rocks.
    if (!engine->resources()->isMm6())
        GTEST_SKIP() << "Needs the data of MM6.";
    auto healthTape = charTapes.hps();
    game.startNewGame();
    goToMap(game, "t5.blv");
    for (Character &character : pParty->pCharacters) {
        character._stats[ATTRIBUTE_LUCK] = 500;
        character.health = 1000;
    }
    test.startTaping();
    game.tick(1);
    game.runGameRoutine([] {
        for (int i = 0; i < 20; i++)
            runEvent(EvtContext(EVT_SOURCE_MAP, 16)); // The trap takes 10 health from everybody.
    });
    game.tick(1);
    EXPECT_EQ(healthTape.delta(), std::vector<int>({-200, -200, -200, -200}));
}

MM6_TEST(ChestTrapsHurtLate) {
    // Chest traps hurt the moment the chest was opened, so the party could not get away from the explosion.
    goToMap(game, "d05.blv");
    pActors.clear();
    auto moveTo = [&](Vec3f pos) {
        pParty->pos = pos;
        pParty->uFallStartZ = pos.z;
        pBLVRenderParams->uPartySectorID = pIndoor->GetSector(pos + Vec3f(0, 0, 60));
        pParty->_viewYaw = TrigLUT.uIntegerHalfPi;
        pParty->_viewPitch = 0;
        game.tick(1);
    };
    Vec3f entrance = pParty->pos;
    auto isHurt = [] { return pParty->pCharacters[0].health < 500; };
    for (bool runsAway : {false, true}) {
        for (Character &character : pParty->pCharacters)
            character.health = 500;
        for (Chest &chest : vChests)
            chest.flags |= CHEST_TRAPPED;
        moveTo(Vec3f(800, 11720, 128));
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        game.tick(3);
        EXPECT_EQ(std::ranges::count_if(vChests, &Chest::Trapped), std::ssize(vChests) - 1);
        EXPECT_FALSE(isHurt());
        if (runsAway)
            moveTo(entrance);
        game.tick(7); // The explosion burns out.
        EXPECT_EQ(isHurt(), !runsAway);
    }
}

MM6_TEST(HardMapsHaveWeakMonstersToo) {
    // Only one in ten monsters of the hardest maps was of the weakest rank, it should be about one in three.
    goToMap(game, "hive.blv");
    auto isWeakest = [](const Actor &actor) {
        return monsterTierForMonsterId(actor.monsterInfo.id) == MONSTER_TIER_A;
    };
    EXPECT_GT(std::ranges::count_if(pActors, isWeakest) * 5, std::ssize(pActors));
}

MM6_TEST(MonstersLookAlongTheGround) {
    // Some monsters of Goblinwatch noticed the party from places where they should not see it.
    goToMap(game, "d01.blv");
    for (Actor &actor : pActors | std::views::drop(1))
        actor.aiState = Removed;
    Actor &monster = pActors[0];
    monster.attributes &= ~(ACTOR_ACTIVE | ACTOR_NEARBY);
    monster.pos = Vec3f(-14435, 7881, -868);
    monster.sectorId = pIndoor->GetSector(monster.pos + Vec3f(0, 0, 50));
    pParty->pos = Vec3f(-17723, 6747, -968);
    pParty->uFallStartZ = pParty->pos.z;
    pBLVRenderParams->uPartySectorID = pBLVRenderParams->uPartyEyeSectorID = pIndoor->GetSector(pParty->pos + Vec3f(0, 0, 160));
    game.tick(5);
    EXPECT_FALSE(monster.ActorNearby());
}

// Opens a conversation with somebody in the street who doesn't like the reputation of the party.
static NPCData *meetStranger(EngineController &game, NpcProfession profession) {
    pActors.resize(1);
    pActors[0].npcId = 5000;
    NPCData *person = getNPCData(5000);
    *person = NPCData();
    person->name = "Ann";
    person->portraitId = 129;
    person->rep = 600;
    person->profession = profession;
    game.runGameRoutine([] { initializeNPCDialogue(5000, false, &pActors[0]); });
    game.tick(1);
    return person;
}

MM6_TEST(StrangersActLikeTheirProfession) {
    // With the Russian texts all strangers were of an unknown kind, and nobody could be bribed or threatened.
    goToMap(game, "oute3.odm");
    for (auto [profession, isGenerous] : {std::pair(NPC_PROFESSION_SAILOR, true), std::pair(NPC_PROFESSION_TRADER, false)}) {
        NPCData *person = meetStranger(game, profession);
        int reputation = pParty->GetPartyReputation();
        game.pressGuiButton("NpcDialogue_Option0"); // Begging.
        game.tick(1);
        EXPECT_EQ(pParty->GetPartyReputation() - reputation, isGenerous ? -10 : 0);
        EXPECT_EQ(std::to_underlying(person->flags), isGenerous ? 2 : 1);
        leaveHouse(game);
    }
}

MM6_TEST(DiplomacyCountsTwiceForNovices) {
    // A novice's skill counted once and an expert's twice, it should be two and three times.
    goToMap(game, "oute3.odm");
    for (auto [mastery, price, loss] : {std::tuple(MASTERY_NOVICE, 47, 44), std::tuple(MASTERY_EXPERT, 45, 41), std::tuple(MASTERY_MASTER, 44, 38)}) {
        for (Character &character : pParty->pCharacters)
            character.pActiveSkills[SKILL_DIPLOMACY] = CombinedSkillValue(3, mastery);
        meetStranger(game, NPC_PROFESSION_SAILOR);
        EXPECT_EQ(mm6BribePrice(), price);
        int reputation = pParty->GetPartyReputation();
        game.pressGuiButton("NpcDialogue_Option1"); // A threat.
        game.tick(1);
        EXPECT_EQ(reputation - pParty->GetPartyReputation(), loss);
        leaveHouse(game);
    }
}

MM6_TEST(StrangersTalkAboutTheDay) {
    // Strangers told on Monday what they should tell on Sunday.
    goToMap(game, "oute3.odm");
    std::string table(engine->resources()->eventsText("proftext.txt").str());
    std::string row = table.substr(table.find("\n8\t"));
    NPCData *sailor = meetStranger(game, NPC_PROFESSION_SAILOR);
    pParty->uCurrentDayOfMonth = 6; // The first Sunday.
    std::string sunday = mm6DialogueOptionString(DIALOGUE_12, sailor);
    pParty->uCurrentDayOfMonth = 7;
    std::string monday = mm6DialogueOptionString(DIALOGUE_12, sailor);
    ASSERT_NE(row.find(sunday), std::string::npos);
    EXPECT_LT(row.find(sunday), row.find(monday)); // Sunday is the first day in the file.
}

MM6_TEST(OffersWithoutDetails) {
    // Peasants and others without special abilities offered more information, and then had nothing to say.
    goToMap(game, "oute3.odm");
    for (auto [profession, optionCount] : {std::pair(NPC_PROFESSION_SAILOR, 2), std::pair(static_cast<NpcProfession>(52), 1)}) {
        NPCData *person = meetStranger(game, profession);
        person->canJoin = true;
        game.pressGuiButton("NpcDialogue_Option0"); // Begging, so that they talk.
        game.tick(1);
        game.pressGuiButton("NpcDialogue_Option1"); // Asking them to join.
        game.tick(1);
        EXPECT_EQ(mm6DialogueOptions(person, true).size(), optionCount);
        leaveHouse(game);
    }
}

MM6_TEST(HiredHealersCureFirst) {
    // Hired healers left poisoned characters below full health, and the master among them could not cure the eradicated.
    goToPeacefulMap(game, "oute3.odm");
    for (auto [profession, isMaster] : {std::pair(NPC_PROFESSION_EXPERT_HEALER, false), std::pair(NPC_PROFESSION_MASTER_HEALER, true)}) {
        NPCData &healer = pParty->pHirelings[0];
        healer = NPCData();
        healer.name = "Ann";
        healer.portraitId = 129;
        healer.profession = profession;
        healer.flags = NPC_HIRED;
        pParty->CountHirelings();
        Character &poisoned = pParty->pCharacters[0];
        Character &eradicated = pParty->pCharacters[1];
        poisoned.conditions.set(CONDITION_POISON_WEAK, pParty->GetPlayingTime());
        eradicated.conditions.set(CONDITION_ERADICATED, pParty->GetPlayingTime());
        game.pressGuiButton("Game_Hireling1");
        game.tick(1);
        EXPECT_EQ(current_npc_text, ""); // Companions don't greet the party.
        std::vector<DialogueId> options = mm6DialogueOptions(&healer, false);
        game.pressGuiButton(fmt::format("NpcDialogue_Option{}", std::ranges::find(options, DIALOGUE_USE_HIRED_NPC_ABILITY) - options.begin()));
        game.tick(1);
        EXPECT_FALSE(poisoned.conditions.has(CONDITION_POISON_WEAK));
        EXPECT_EQ(poisoned.health, poisoned.GetMaxHealth());
        EXPECT_EQ(eradicated.IsEradicated(), !isMaster);
    }
}

MM6_TEST(RussianNamesAreDeclined) {
    // The Russian messages of fights showed names in the nominative, like "убивает Кобра".
    if (!localization->str(LSTR_S_INFLICTS_LU_POINTS_KILLING_S).contains("^P"))
        GTEST_SKIP() << "Needs the Russian texts.";
    goToMap(game, "d02.blv");
    auto encoded = [](std::string_view utf8) { return txt::utf8ToEncoded(utf8, ENCODING_WINDOWS_1251); };
    Actor &monster = pActors[0];
    monster.questName.clear();
    monster.uniqueNameIndex = 0;
    for (auto [name, killed] : {std::pair("Кобра", "Кобру"), std::pair("Большая мышь", "Большую мышь"), std::pair("Паук", "Паука")}) {
        for (MonsterId id : pMonsterStats->infos.indices())
            if (pMonsterStats->infos[id].name == encoded(name))
                monster.monsterInfo.id = id;
        monster.aiState = Standing;
        game.runGameRoutine([&] {
            while (monster.aiState != Dying) {
                monster.hp = 1;
                Actor::DamageMonsterFromParty(Pid(OBJECT_Character, 0), 0, Vec3f());
            }
        });
        EXPECT_TRUE(engine->_statusBar->get().ends_with(encoded(killed))) << txt::encodedToUtf8(engine->_statusBar->get(), ENCODING_WINDOWS_1251);
    }
}

MM6_TEST(BottlesAreDeclined) {
    // Taking an empty bottle from a chest said "Вы нашли Бутылка для снадобий!".
    if (!localization->str(LSTR_S_INFLICTS_LU_POINTS_KILLING_S).contains("^P"))
        GTEST_SKIP() << "Needs the Russian texts.";
    goToPeacefulMap(game, "d01.blv");
    vChests[1].flags = CHEST_OPENED | CHEST_ITEMS_PLACED;
    vChests[1].inventory.clear();
    vChests[1].inventory.add(Item(ITEM_163)); // The empty bottle of MM6.
    Chest::open(1, Pid());
    game.tick(1);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick(1);
    EXPECT_EQ(txt::encodedToUtf8(engine->_statusBar->get(), ENCODING_WINDOWS_1251), "Вы нашли Бутылку для снадобий!");
}

MM6_TEST(NamedMonstersAreRussian) {
    // Monsters with a name of their own, like the Queen Spider, had English names in the Russian version.
    if (!localization->str(LSTR_S_INFLICTS_LU_POINTS_KILLING_S).contains("^P"))
        GTEST_SKIP() << "Needs the Russian texts.";
    for (auto [map, name] : {std::pair("d02.blv", "Царица-паук"), std::pair("d12.blv", "Чернокнижник"), std::pair("zdwj02.blv", "Дьявол Баа")}) {
        goToMap(game, map);
        auto named = std::ranges::find_if(pActors, [](const Actor &actor) { return !actor.questName.empty(); });
        ASSERT_NE(named, pActors.end());
        EXPECT_EQ(txt::encodedToUtf8(named->GetDisplayName(), ENCODING_WINDOWS_1251), name);
    }
}

MM6_TEST(ClassDescriptions) {
    // Clerics, sorcerers and druids had no description, the other classes that of somebody else.
    static constexpr std::array<Class, 6> classes = {CLASS_KNIGHT, CLASS_CLERIC, CLASS_SORCERER, CLASS_PALADIN, CLASS_ARCHER, CLASS_DRUID};
    Blob blob = engine->resources()->eventsText("class.txt");
    for (auto [line, i] : split(blob.str()).by("\r\n").drop(1).skip("").zip(std::views::iota(0))) {
        std::array<std::string_view, 2> tokens = split(line).by('\t');
        EXPECT_EQ(localization->classDescription(static_cast<Class>(std::to_underlying(classes[i / 3]) + i % 3)), unquote(tokens[1]));
    }
}

MM6_TEST(MonstersShootPastEachOther) {
    // In dungeons a monster of another kind in front caught the shots of those behind it.
    goToMap(game, "d01.blv");
    auto other = std::ranges::find_if(pActors, [](const Actor &actor) { return actor.monsterInfo.id != pActors[0].monsterInfo.id; });
    ASSERT_NE(other, pActors.end());
    std::swap(pActors[1], *other);
    pActors.resize(2);
    for (int i = 0; i < 2; i++) {
        pActors[i].id = i;
        pActors[i].aiState = Standing;
        pActors[i].pos = pParty->pos + Vec3f(0, 250 * i - 500, 0);
        pActors[i].sectorId = pIndoor->GetSector(pActors[i].pos + Vec3f(0, 0, 50));
        pActors[i].buffs[ACTOR_BUFF_PARALYZED].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_MASTER, 0, 0, 0);
    }
    pActors[0].monsterInfo.level = 100; // Always hits.
    pActors[0].monsterInfo.attack1DamageBonus = 5;
    prepareDrinker();
    int health = pActors[1].hp;
    game.runGameRoutine([] {
        AIDirection direction;
        Actor::GetDirectionInfo(Pid(OBJECT_Actor, 0), Pid::character(0), &direction, 0);
        Actor::AI_RangedAttack(0, &direction, MONSTER_PROJECTILE_ARROW, ABILITY_ATTACK1);
    });
    game.tick(3); // The arrow flies to the party.
    EXPECT_TRUE(std::ranges::any_of(pParty->pCharacters, [](const Character &character) { return character.health < 1000; }));
    EXPECT_EQ(pActors[1].hp, health);
}

MM6_TEST(ItemsGoWhereTheMouseIs) {
    // The place of an item depended on where it was grabbed.
    Character &character = prepareDrinker();
    auto ids = pItemTable->items.indices();
    auto itemOfSize = [&](Sizei size) { return *std::ranges::find_if(ids, [&](ItemId id) { return isRegular(id) && Item(id).inventorySize() == size; }); };
    ItemId big = itemOfSize({2, 4});
    ItemId small = itemOfSize({1, 1});
    auto click = [&](Pointi cell) {
        game.pressAndReleaseButton(BUTTON_LEFT, 14 + 32 * cell.x + 28, 17 + 32 * cell.y + 28);
        game.tick(1);
    };
    auto itemAt = [&](Pointi cell) {
        InventoryEntry entry = character.inventory.entry(cell);
        return entry && entry.geometry().topLeft() == cell ? entry->itemId : ITEM_NULL;
    };
    character.inventory.clear();
    character.inventory.add(Pointi(0, 0), Item(big));
    game.pressAndReleaseKey(PlatformKey::KEY_I);
    game.tick(2);

    click({1, 3}); // Grabbed by its lower right corner.
    EXPECT_EQ(pParty->pPickedItem.itemId, big);
    click({4, 2});
    EXPECT_EQ(itemAt({4, 2}), big);

    pParty->setHoldingItem(Item(small));
    click({5, 5}); // Swapped, the small one takes the corner of the big one.
    EXPECT_EQ(pParty->pPickedItem.itemId, big);
    EXPECT_EQ(itemAt({4, 2}), small);

    click({13, 8}); // No room for it there.
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_EQ(itemAt({0, 0}), big);

    pParty->setHoldingItem(Item(small));
    click({0, 8});
    character.inventory.take(character.inventory.entry(Pointi(0, 0)));
    pParty->setHoldingItem(Item(big));
    click({0, 8}); // Swapped too, the big one goes to the first free place.
    EXPECT_EQ(pParty->pPickedItem.itemId, small);
    EXPECT_EQ(itemAt({0, 0}), big);
}

MM6_TEST(ChestsTakeTheFirstFreePlace) {
    // Items went where the mouse was, in MM6 a chest puts them into the first free place.
    goToPeacefulMap(game, "d01.blv");
    prepareDrinker();
    vChests[1].flags = CHEST_OPENED | CHEST_ITEMS_PLACED;
    vChests[1].inventory.clear();
    Chest::open(1, Pid());
    game.tick(1);
    ASSERT_EQ(current_screen_type, SCREEN_CHEST);
    auto ids = pItemTable->items.indices();
    pParty->setHoldingItem(Item(*std::ranges::find_if(ids, [](ItemId id) { return isRegular(id) && Item(id).inventorySize() == Sizei(1, 1); })));
    game.pressAndReleaseButton(BUTTON_LEFT, 240, 180);
    game.tick(1);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_TRUE(vChests[1].inventory.entry(Pointi(0, 0)));
}

MM6_TEST(ProfessionsOfWomen) {
    // Some women in the streets had the profession of a man, like "Марина повар".
    if (!localization->str(LSTR_S_THE_S).contains("^P"))
        GTEST_SKIP() << "Needs the Russian texts.";
    NPCData person;
    person.profession = NPC_PROFESSION_COOK;
    for (auto [name, title] : {std::pair("Марина", "Марина повариха"), std::pair("Денис", "Денис повар"), std::pair("Анна", "Анна повариха")}) {
        person.name = txt::utf8ToEncoded(name, ENCODING_WINDOWS_1251);
        EXPECT_EQ(txt::encodedToUtf8(NameAndTitle(&person), ENCODING_WINDOWS_1251), title);
    }
}

MM6_TEST(ConditionsAreDescribed) {
    // Most conditions only showed their name, nobody knew what a curse does.
    if (!localization->str(LSTR_S_THE_S).contains("^P"))
        GTEST_SKIP() << "Needs the Russian texts.";
    for (Condition condition : Segment(CONDITION_CURSED, CONDITION_ERADICATED))
        EXPECT_FALSE(russianConditionDescription(condition).empty()) << std::to_underlying(condition);
}

MM6_TEST(PartyCreationHelp) {
    // Learning and the buttons had no help, and the help of chosen skills ended with an empty line for a fourth rank.
    for (Class cls : {CLASS_KNIGHT, CLASS_CLERIC, CLASS_SORCERER, CLASS_PALADIN, CLASS_ARCHER, CLASS_DRUID})
        for (Skill skill : allVisibleSkills())
            if (skillMaxMasteryPerClass[cls][skill] != MASTERY_NONE)
                EXPECT_FALSE(localization->skillDescription(skill).empty()) << std::to_underlying(cls) << " " << std::to_underlying(skill);
    EXPECT_TRUE(localization->skillDescription(SKILL_DODGE).empty());
    EXPECT_FALSE(CharacterUI_GetSkillDescText(0, SKILL_LEARNING).contains(localization->masteryName(MASTERY_GRANDMASTER)));
    for (LstrId id : {LSTR_ADD, LSTR_ADDS_A_POINT_FROM_THE_HIGHLIGHTED_SKILL, LSTR_SUBTRACT, LSTR_SUBTRACTS_A_POINT_FROM_THE_HIGHLIGHTED,
                      LSTR_OK_BUTTON, LSTR_CLICK_HERE_TO_ACCEPT_THIS_PARTY_AND})
        EXPECT_FALSE(localization->str(id).empty()) << std::to_underlying(id);
}

MM6_TEST(WaterMonstersStayInTheWater) {
    // Water elementals and sea serpents walked out on the beach.
    goToMap(game, "oute1.odm");
    auto isWaterMonster = [](const Actor &actor) {
        return supertypeForMonsterId(actor.monsterInfo.id) == MONSTER_SUPERTYPE_WATER_ELEMENTAL;
    };
    pParty->pos = Vec3f(-10496, -17152, 200); // A beach with water elementals next to it.
    pParty->uFallStartZ = pParty->pos.z;
    for (Character &character : pParty->pCharacters)
        character.health = 10000;
    EXPECT_GT(std::ranges::count_if(pActors, isWaterMonster), 20);
    for (int i = 0; i < 300; i++) {
        game.tick(1);
        for (const Actor &actor : pActors)
            if (isWaterMonster(actor))
                ASSERT_TRUE(pOutdoor->pTerrain.isWaterByPos(actor.pos)) << actor.id;
    }
}

MM6_TEST(GoblinsWaitAtTheShore) {
    // Goblins ran away from the shore when the party stood in the water.
    goToMap(game, "oute3.odm");
    Actor &goblin = *std::ranges::find(pActors, static_cast<MonsterId>(76), [](const Actor &actor) { return actor.monsterInfo.id; });
    for (Actor &actor : pActors)
        if (actor.id != goblin.id)
            actor.aiState = Removed;
    goblin.pos = Vec3f(13800, 19200, 1);
    goblin.attributes |= ACTOR_HOSTILE;
    pParty->pos = Vec3f(15400, 19200, 1);
    pParty->uFallStartZ = pParty->pos.z;
    for (int i = 0; i < 300; i++) {
        game.tick(1);
        ASSERT_FALSE(pOutdoor->pTerrain.isWaterByPos(goblin.pos));
    }
    EXPECT_LT((goblin.pos - pParty->pos).length(), 1600);
}

MM6_TEST(GoblinsClimbSteepHills) {
    // Goblins on a steep hill shot down to its foot and never reached the party.
    goToMap(game, "oute3.odm");
    Actor &goblin = *std::ranges::find(pActors, static_cast<MonsterId>(76), [](const Actor &actor) { return actor.monsterInfo.id; });
    for (Actor &actor : pActors)
        if (actor.id != goblin.id)
            actor.aiState = Removed;
    goblin.pos = Vec3f(-20792, 2260, 744);
    goblin.buffs[ACTOR_BUFF_PARALYZED].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_MASTER, 1, 0, 0);
    ::application->component<EngineDeterministicComponent>()->restart(8, RANDOM_ENGINE_MERSENNE_TWISTER); // 125 frames per second.
    game.tick(125); // The goblin slides down a bit.
    EXPECT_LT(goblin.pos.z, 744);
    EXPECT_GT(goblin.pos.z, 600);
}

MM6_TEST(PartyCreepsUpSteepHills) {
    // The party neither slid down steep hills nor got up them, and at 60 frames per second it hardly got up.
    for (int frameTimeMs : {8, 16, 32}) {
        SCOPED_TRACE(frameTimeMs);
        goToMap(game, "oute3.odm");
        pActors.clear();
        ::application->component<EngineDeterministicComponent>()->restart(frameTimeMs, RANDOM_ENGINE_MERSENNE_TWISTER);
        Vec3f hill(-19256, 16084, 319);
        pParty->pos = hill;
        pParty->uFallStartZ = hill.z;
        pParty->_viewYaw = 1536; // Uphill.
        game.tick(992 / frameTimeMs);
        EXPECT_NEAR(pParty->pos.z, hill.z - 10, 5);
        float startZ = pParty->pos.z;
        game.pressKey(PlatformKey::KEY_UP);
        game.tick(800 / frameTimeMs);
        game.releaseKey(PlatformKey::KEY_UP);
        EXPECT_NEAR(pParty->pos.z, startZ + 125, 15);
    }
}

MM6_TEST(ThrownItemsMakeMonstersFlinch) {
    // An item thrown at a monster fell down at its feet and the monster did not care.
    for (const char *map : {"oute3.odm", "d01.blv"}) {
        SCOPED_TRACE(map);
        goToMap(game, map);
        Actor &goblin = *std::ranges::find(pActors, static_cast<MonsterId>(76), [](const Actor &actor) { return actor.monsterInfo.id; });
        for (Actor &actor : pActors)
            if (actor.id != goblin.id)
                actor.aiState = Removed;
        bool isOutdoors = uCurrentlyLoadedLevelType == LEVEL_OUTDOOR;
        pParty->pos = isOutdoors ? Vec3f(-9963, -5826, 161) : Vec3f(576, 6700, 81);
        pParty->_viewYaw = isOutdoors ? 0 : 1536;
        pParty->uFallStartZ = pParty->pos.z;
        goblin.pos = pParty->pos + (isOutdoors ? Vec3f(150, 0, 0) : Vec3f(0, -150, 0));
        goblin.buffs[ACTOR_BUFF_PARALYZED].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_MASTER, 1, 0, 0);
        pParty->pPickedItem.itemId = static_cast<ItemId>(1);
        game.tick(1);
        game.pressAndReleaseButton(BUTTON_LEFT, 30, 30);
        bool hasFlinched = false;
        for (int i = 0; i < 10; i++) {
            game.tick(1);
            hasFlinched |= goblin.aiState == InPain;
        }
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        EXPECT_TRUE(hasFlinched);
    }
}

MM6_TEST(HintsFitTheLine) {
    // Long hints ran out of their line to the right, like the one of a teacher the party can't pay.
    auto check = [](const std::string &text) {
        EXPECT_LE(StatusBar::font(text)->GetLineWidth(text), StatusBar::STATUS_BAR_TEXT_WIDTH) << txt::encodedToUtf8(text, ENCODING_WINDOWS_1251);
    };
    for (MapId mapId : pMapTable->pInfos.indices()) {
        const std::string &map = pMapTable->pInfos[mapId].fileName;
        if (map.empty() || map.starts_with("zdtl"))
            continue;
        goToMap(game, map);
        for (const EventTrigger &trigger : engine->_localEventMap.enumerateTriggers(EVENT_StatusText))
            check(levelString(engine->_localEventMap.instruction(trigger.eventId, trigger.eventStep).data.text_id));
    }
    for (const EventTrigger &trigger : engine->_globalEventMap.enumerateTriggers(EVENT_StatusText))
        check(pNPCTopics[engine->_globalEventMap.instruction(trigger.eventId, trigger.eventStep).data.text_id - 1].pText);
    for (int refusal = 260; refusal <= 266; refusal++)
        check(pNPCTopics[refusal].pText);
    check(localization->str(LSTR_CHOOSE_ATTACK_SPELL));
}
