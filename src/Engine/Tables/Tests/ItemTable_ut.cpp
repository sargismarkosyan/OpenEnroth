#include <memory>
#include <string>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Tables/ItemTable.h"

#include "Utility/Memory/Blob.h"

UNIT_TEST(ItemTable, LoadMm6) {
    // MM6 tables have fewer columns, resistances and enchantments than MM7 ones, and rows with sums between sections.
    auto table = std::make_unique<ItemTable>();

    std::string standard = "\r\n\r\nheader\r\n\t\r\n";
    for (int i = 0; i < 14; i++)
        standard += "stat" + std::to_string(i) + "\tof\t1\t0\t0\t0\t0\t0\t0\t0\t2\r\n";
    standard += "\r\n\t\t14\r\n\r\n\ttitle\r\n\tlvl\tmin\tmax\r\n";
    for (int i = 1; i <= 6; i++)
        standard += "\t" + std::to_string(i) + "\t" + std::to_string(i) + "\t9\r\n";
    table->LoadStandardEnchantments(Blob::fromString(standard), true);
    EXPECT_EQ(table->standardEnchantments[ATTRIBUTE_RESIST_WATER].attributeName, "stat12");
    EXPECT_EQ(table->standardEnchantments[ATTRIBUTE_RESIST_EARTH].attributeName, "");
    EXPECT_EQ(table->standardEnchantments[ATTRIBUTE_RESIST_BODY].attributeName, "stat13");
    EXPECT_EQ(table->standardEnchantmentChanceSumByItemType[ITEM_TYPE_ARMOUR], 14);
    EXPECT_EQ(table->standardEnchantmentRangeByTreasureLevel[ITEM_TREASURE_LEVEL_6].front(), 6);

    table->LoadSpecialEnchantments(Blob::fromString("\r\n\r\nheader\r\n\r\n"
        "desc\tof A\t1\t0\t0\t0\t0\t0\t0\t0\t0\t0\t0\t3\tX 10\tB\t\r\n"
        "\r\n\t\t437\t437\r\n"), true);
    EXPECT_EQ(table->specialEnchantments[ITEM_ENCHANTMENT_OF_PROTECTION].valueMul, 10);
    EXPECT_EQ(table->specialEnchantments[ITEM_ENCHANTMENT_OF_PROTECTION].chanceByItemType[ITEM_TYPE_AMULET], 3);
    EXPECT_EQ(table->specialEnchantments[ITEM_ENCHANTMENT_OF_GODS].chanceByItemType[ITEM_TYPE_SINGLE_HANDED], 0);

    table->LoadItems(Blob::fromString("\r\nheader\r\n"
        "0\t\t\t\t\t\t\t\t\t\t\t\t\t\t\t\r\n"
        "1\ticon\tSword\t50\tWeapon\tSword\t3d4\t5\t8\t1\tBlade\t7\t4\t499\t8\tNotes\r\n"
        "164\ticon\tPotion\t5\tBottle\tMisc\tP1\t0\t1\t0\tBottle\t7\t0\t0\t0\tNotes\r\n"), true);
    const ItemData &sword = table->items[static_cast<ItemId>(1)];
    EXPECT_EQ(sword.damageDice, 3);
    EXPECT_EQ(sword.damageRoll, 4);
    EXPECT_EQ(sword.paperdollAnchorOffset, Pointi(499, 8));
    EXPECT_EQ(sword.description, "Notes");
    EXPECT_EQ(table->items[static_cast<ItemId>(164)].type, ITEM_TYPE_POTION);
    EXPECT_EQ(table->items[static_cast<ItemId>(164)].damageDice, 0);

    std::string random = "\r\n\r\nheader\r\n0\t\r\n";
    for (int i = 1; i <= 399; i++)
        random += std::to_string(i) + "\ticon\t0\t0\t0\t0\t0\t1\r\n";
    random += "\r\n\t\t0\t0\t0\t0\t0\t399\r\n\r\nheader\r\n\tStandard\t0\t0\t0\t0\t0\t75\r\n\tSpecial\t0\t0\t0\t0\t0\t25\r\nWeapons\tSpecial\t0\t0\t0\t0\t0\t50\r\n";
    table->LoadRandomItems(Blob::fromString(random), true);
    EXPECT_EQ(table->itemChanceSumByTreasureLevel[ITEM_TREASURE_LEVEL_6], 399);
    EXPECT_EQ(table->standardEnchantmentChanceForEquipment[ITEM_TREASURE_LEVEL_6], 75);
    EXPECT_EQ(table->specialEnchantmentChanceForWeapons[ITEM_TREASURE_LEVEL_6], 50);
}
