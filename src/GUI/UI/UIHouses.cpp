#include "UIHouses.h"

#include <cmath>
#include <cstdlib>
#include <memory>
#include <vector>
#include <utility>
#include <string>

#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/Data/AwardEnums.h"
#include "Engine/Data/HouseEnumFunctions.h"
#include "Engine/Graphics/Camera.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Localization.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Party.h"
#include "Engine/PriceCalculator.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Tables/HouseTable.h"
#include "Engine/Tables/TransitionTable.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIFont.h"
#include "GUI/GUIWindow.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/UI/UIDialogue.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UIStatusBar.h"
#include "GUI/UI/UITransition.h"
#include "GUI/UI/NPCTopics.h"
#include "GUI/UI/UIDialogueMm6.h"
#include "GUI/UI/Houses/MagicGuild.h"
#include "GUI/UI/Houses/Bank.h"
#include "GUI/UI/Houses/Jail.h"
#include "GUI/UI/Houses/Tavern.h"
#include "GUI/UI/Houses/Temple.h"
#include "GUI/UI/Houses/Training.h"
#include "GUI/UI/Houses/Transport.h"
#include "GUI/UI/Houses/MercenaryGuild.h"
#include "GUI/UI/Houses/TownHall.h"
#include "GUI/UI/Houses/ShopMm6.h"
#include "GUI/UI/Houses/Shops.h"

#include "Io/KeyboardInputHandler.h"

#include "Media/Audio/AudioPlayer.h"
#include "Media/MediaPlayer.h"

#include "Utility/Math/TrigLut.h"

std::shared_ptr<GraphicsImage> _591428_endcap;

std::vector<HouseNpcDesc> houseNpcs;
int currentHouseNpc;

static const std::array<const HouseAnimDescr, 196> pAnimatedRooms = { { // 0x4E5F70
    { "", 0x4, 0x1F4, HOUSE_TYPE_INVALID, 0, 0 },
    { "Human Armor01", 0x20, 0x2C0, HOUSE_TYPE_ARMOR_SHOP, 58, 0 },
    { "Necromancer Armor01", 0x20, 0x2D7, HOUSE_TYPE_ARMOR_SHOP, 70, 0 },
    { "Dwarven Armor01", 0x20, 0x2EE, HOUSE_TYPE_ARMOR_SHOP, 5, 0 },
    { "Wizard Armor", 0x20, 0x3BD, HOUSE_TYPE_ARMOR_SHOP, 19, 0 },
    { "Warlock Armor", 0x20, 0x2D6, HOUSE_TYPE_ARMOR_SHOP, 35, 0 },
    { "Elf Armor", 0x20, 0x2BC, HOUSE_TYPE_ARMOR_SHOP, 79, 0 },
    { "Human Alchemisht01", 0xE, 0x2BE, HOUSE_TYPE_ALCHEMY_SHOP, 95, 0 },
    { "Necromancer Alchemist01", 0xE, 0x2D6, HOUSE_TYPE_ALCHEMY_SHOP, 69, 0 },
    { "Dwarven Achemist01", 0xE, 0x387, HOUSE_TYPE_ALCHEMY_SHOP, 4, 0 },
    { "Wizard Alchemist", 0xE, 0x232, HOUSE_TYPE_ALCHEMY_SHOP, 25, 0 },
    { "Warlock Alchemist", 0xE, 0x2BE, HOUSE_TYPE_ALCHEMY_SHOP, 42, 0 },
    { "Elf Alchemist", 0xE, 0x38A, HOUSE_TYPE_ALCHEMY_SHOP, 84, 0 },
    { "Human Bank01", 0x6, 0x384, HOUSE_TYPE_BANK, 52, 0 },
    { "Necromancer Bank01", 0x6, 0x2D8, HOUSE_TYPE_BANK, 71, 0 },
    { "Dwarven Bank", 0x6, 0x2F3, HOUSE_TYPE_BANK, 6, 0 },
    { "Wizard Bank", 0x6, 0x3BA, HOUSE_TYPE_BANK, 20, 0 },
    { "Warlock Bank", 0x6, 0x39F, HOUSE_TYPE_BANK, 36, 0 },
    { "Elf Bank", 0x6, 0x2BC, HOUSE_TYPE_BANK, 80, 0 }, // Vanilla MM7 has 71, the Evil Bank lines.
    { "Boat01", 0xF, 0x4C, HOUSE_TYPE_BOAT, 53, 3 },
    { "Boat01d", 0xF, 0x4C, HOUSE_TYPE_BOAT, 53, 3 }, // this movie doesn't exist
    { "Human Magic Shop01", 0xA, 0x2C8, HOUSE_TYPE_MAGIC_SHOP, 54, 0 },
    { "Necromancer Magic Shop01", 0xE, 0x2DC, HOUSE_TYPE_MAGIC_SHOP, 66, 0 },
    { "Dwarven Magic Shop01", 0x2A, 0x2EF, HOUSE_TYPE_MAGIC_SHOP, 91, 0 },
    { "Wizard Magic Shop", 0x1E, 0x2DF, HOUSE_TYPE_MAGIC_SHOP, 15, 0 },
    { "Warlock Magic Shop", 0x7, 0x3B9, HOUSE_TYPE_MAGIC_SHOP, 31, 0 },
    { "Elf Magic Shop", 0x24, 0x2CC, HOUSE_TYPE_MAGIC_SHOP, 82, 0 },
    { "Human Stables01", 0x21, 0x31, HOUSE_TYPE_STABLE, 48, 3 },
    { "Necromancer Stables", 0x21, 0x2DD, HOUSE_TYPE_STABLE, 67, 3 },
    { "", 0x21, 0x2F0, HOUSE_TYPE_STABLE, 91, 3 },
    { "Wizard Stables", 0x21, 0x3BA, HOUSE_TYPE_STABLE, 16, 3 },
    { "Warlock Stables", 0x21, 0x181, HOUSE_TYPE_STABLE, 32, 3 }, // movie exist but unused in MM7 as Nighon doesn't have stables
    { "Elf Stables", 0x21, 0x195, HOUSE_TYPE_STABLE, 77, 3 },
    { "Human Tavern01", 0xD, 0x2C2, HOUSE_TYPE_TAVERN, 49, 0 },
    { "Necromancer Tavern 01", 0xD, 0x3B0, HOUSE_TYPE_TAVERN, 57, 0 },
    { "Dwarven Tavern01", 0xD, 0x2FE, HOUSE_TYPE_TAVERN, 94, 0 },
    { "Wizard Tavern", 0xD, 0x3BB, HOUSE_TYPE_TAVERN, 17, 0 },
    { "Warlock Tavern", 0xD, 0x3A8, HOUSE_TYPE_TAVERN, 33, 0 },
    { "Elf Tavern", 0xD, 0x2CD, HOUSE_TYPE_TAVERN, 78, 0 },
    { "Human Temple01", 0x24, 0x2DB, HOUSE_TYPE_TEMPLE, 50, 3 },
    { "Necromancer Temple", 0x24, 0x2DF, HOUSE_TYPE_TEMPLE, 60, 3 },
    { "Dwarven Temple01", 0x24, 0x2F1, HOUSE_TYPE_TEMPLE, 86, 3 },
    { "Wizard Temple", 0x24, 0x2E0, HOUSE_TYPE_TEMPLE, 10, 3 },
    { "Warlock Temple", 0x24, 0x3A4, HOUSE_TYPE_TEMPLE, 27, 3 },
    { "Elf Temple", 0x24, 0x2CE, HOUSE_TYPE_TEMPLE, 72, 3 },
    { "Human Town Hall", 0x10, 0x39C, HOUSE_TYPE_TOWN_HALL, 14, 0 },
    { "Necromancer Town Hall01", 0x10, 0x3A4, HOUSE_TYPE_TOWN_HALL, 61, 0 },
    { "Dwarven Town Hall", 0x10, 0x2DB, HOUSE_TYPE_TOWN_HALL, 88, 0 }, // this movie doesn't exist, stone city doesn't have town hall
    { "Wizard Town Hall", 0x10, 0x3BD, HOUSE_TYPE_TOWN_HALL, 11, 0 },
    { "Warlock Town Hall", 0x10, 0x2DB, HOUSE_TYPE_TOWN_HALL, 28, 0 },
    { "Elf Town Hall", 0x10, 0x27A, HOUSE_TYPE_TOWN_HALL, 73, 0 },
    { "Human Training Ground01", 0x18, 0x2C7, HOUSE_TYPE_TRAINING_GROUND, 44, 0 },
    { "Necromancer Training Ground", 0x18, 0x3AD, HOUSE_TYPE_TRAINING_GROUND, 62, 0 },
    { "Dwarven Training Ground", 0x18, 0x2F2, HOUSE_TYPE_TRAINING_GROUND, 89, 0 },
    { "Wizard Training Ground", 0x18, 0x3A3, HOUSE_TYPE_TRAINING_GROUND, 12, 0 },
    { "Warlock Training Ground", 0x18, 0x3A6, HOUSE_TYPE_TRAINING_GROUND, 29, 0 },
    { "Elf Training Ground", 0x18, 0x19F, HOUSE_TYPE_TRAINING_GROUND, 74, 0 },
    { "Human Weapon Smith01", 0x16, 0x2C1, HOUSE_TYPE_WEAPON_SHOP, 45, 4 },
    { "Necromancer Weapon Smith01", 0x16, 0x2D9, HOUSE_TYPE_WEAPON_SHOP, 63, 4 },
    { "Dwarven Weapon Smith01", 0x16, 0x2EE, HOUSE_TYPE_WEAPON_SHOP, 85, 4 }, // Vanilla MM7 has 82, the Elf Magic Shop's. The sound table loader moves the dwarf smith's lines to the free room 85.
    { "Wizard Weapon Smith", 0x16, 0x2D5, HOUSE_TYPE_WEAPON_SHOP, 13, 4 },
    { "Warlock Weapon Smith", 0x16, 0x2D7, HOUSE_TYPE_WEAPON_SHOP, 23, 4 },
    { "Elf Weapon Smith", 0x16, 0x2CA, HOUSE_TYPE_WEAPON_SHOP, 75, 4 },
    { "Air Guild", 0x1D, 0xA4, HOUSE_TYPE_AIR_GUILD, 1, 3 },
    { "Body Guild", 0x19, 0x3BF, HOUSE_TYPE_BODY_GUILD, 2, 0 },
    { "Dark Guild", 0x19, 0x2D1, HOUSE_TYPE_DARK_GUILD, 3, 0 },
    { "Earth Guild", 0x19, 0x2CB, HOUSE_TYPE_EARTH_GUILD, 83, 0 },
    { "Fire Guild", 0x1C, 0x2BF, HOUSE_TYPE_FIRE_GUILD, 56, 0 },
    { "Light Guild", 0x1C, 0x2D5, HOUSE_TYPE_LIGHT_GUILD, 46, 0 },
    { "Mind Guild", 0x1C, 0xE5, HOUSE_TYPE_MIND_GUILD, 40, 0 },
    { "Spirit Guild", 0x1C, 0x2D2, HOUSE_TYPE_SPIRIT_GUILD, 41, 0 },
    { "Water Guild", 0x1B, 0x2D3, HOUSE_TYPE_WATER_GUILD, 24, 0 },
    { "Lord and Judge Out01", 1, 0, HOUSE_TYPE_HOUSE, 39, 0 },
    { "Human Poor House 1", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Human Poor House 2", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Human Poor House 3", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Human Medium House 1", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Human Medium House 2", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Human Medium House 3", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 }, // this movie doesn't exist
    { "Human Rich House 1", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Human Rich House 2", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Human Rich House 3", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 }, // this movie doesn't exist
    { "Elven Poor House 1", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Elven Poor House 2", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Elven Poor House 3", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 }, // this movie doesn't exist
    { "Elven Medium House 1", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Elven Medium House 2", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Elven Medium House 3", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 }, // this movie doesn't exist
    { "Elven Rich House 1", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Elven Rich House 2", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Elven Rich House 3", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Dwarven Poor House 1", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Dwarven Poor House 2", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Dwarven Poor House 3", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 }, // this movie doesn't exist
    { "Dwarven Medium House 1", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Dwarven Medium House 2", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Dwarven Medium House 3", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 }, // this movie doesn't exist
    { "Dwarven Rich House 1", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Dwarven Rich House 2", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Dwarven Rich House 3", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 }, // this movie doesn't exist
    { "Wizard Poor House 1", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Wizard Poor House 2", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Wizard Poor House 3", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 }, // this movie doesn't exist
    { "Wizard Medium House 1", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Wizard Medium House 2", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Wizard Medium House 3", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 }, // this movie doesn't exist
    { "Wizard Rich House 1", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Wizard Rich House 2", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Wizard Rich House 3", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 }, // this movie doesn't exist
    { "Necromancer Poor House 1", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Necromancer Poor House 2", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Necromancer Poor House 3", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 }, // this movie doesn't exist
    { "Necromancer Medium House 1", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Necromancer Medium House 2", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Necromancer Medium House 3", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 }, // this movie doesn't exist
    { "Necromancer Rich House 1", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Necromancer Rich House 2", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Necromancer Rich House 3", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 }, // this movie doesn't exist
    { "Warlock Poor House 1", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Warlock Poor House 2", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Warlock Poor House 3", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 }, // this movie doesn't exist
    { "Warlock Medium House 1", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Warlock Medium House 2", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Warlock Medium House 3", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 }, // this movie doesn't exist
    { "Warlock Rich House 1", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Warlock Rich House 2", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Warlock Rich House 3", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Out01 Temple of the Moon", 0x24, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "Out01 Dragon Cave", 0x24, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "Out02 Castle Harmondy", 0x24, 0, HOUSE_TYPE_CASTLE, 0, 0 },
    { "Out02 White Cliff Cave", 0x24, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "Out03 Erathian Sewer", 0x24, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "Out03 Fort Riverstride", 0x24, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "Out03 Castle Gryphonheart", 0x24, 0, HOUSE_TYPE_CASTLE, 0, 0 },
    { "Out04 Elf Castle", 0x24, 0, HOUSE_TYPE_CASTLE, 0, 0 },
    { "Out04 Tularean Caves", 0x24, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "Out04 Clanker's Laboratory", 0x24, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "Out05 Hall of the Pit", 0x24, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "Out05 Watchtower 6", 0x24, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "Out06 School of Sorcery", 0x24, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "Out06 Red Dwarf Mines", 0x24, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "Out07 Castle Lambent", 0x24, 0, HOUSE_TYPE_CASTLE, 0, 0 },
    { "Out07 Walls of Mist", 0x24, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "Out07 Temple of the Light", 0x24, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "Out08 Evil Entrance", 0x24, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "Out08 Breeding Zone", 0x24, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "Out08 Temple of the Dark", 0x24, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "Out09 Grand Temple of the Moon", 0x24, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "Out09 Grand Temple of the Sun", 0x24, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "Out10 Thunderfist Mountain", 0x24, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "Out10 The Maze", 0x24, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "Out10 Connecting Tunnel Cave #1", 0x24, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "", 0x24, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "", 0x24, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "Out11 Stone City", 0x24, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "", 0x24, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "Out12 Colony Zod", 0x24, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "Out12 Connecting Tunnel Cave #1", 0x24, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "", 0x24, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "", 0x24, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "Out13 Mercenary Guild", 0x24, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "Out13 Tidewater Caverns", 0x24, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "Out13 Wine Cellar", 0x24, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "Out14 Titan's Stronghold", 0x24, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "Out14 Temple of Baa", 0x24, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "Out14 Hall under the Hill", 0x24, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "Out15 The Linclon", 0x24, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "Jail", 0x24, 0, HOUSE_TYPE_JAIL, 0, 0 },
    { "Harmondale Throne Room", 0x24, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Gryphonheart Throne Room", 0x24, 0, HOUSE_TYPE_THRONE_ROOM, 0, 0 },
    { "Elf Castle Throne Room", 0x24, 0, HOUSE_TYPE_THRONE_ROOM, 0, 0 },
    { "Wizard Castle Throne Room", 0x24, 0, HOUSE_TYPE_THRONE_ROOM, 0, 0 },
    { "Necromancer Castle Throne Rooms", 0x24, 0, HOUSE_TYPE_THRONE_ROOM, 0, 0 },
    { "Master Thief", 0x24, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Dwarven King", 0x24, 0, HOUSE_TYPE_THRONE_ROOM, 0, 0 },
    { "Arms Master", 0x24, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Warlock", 0x24, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Lord Markam", 0x24, 0, HOUSE_TYPE_THRONE_ROOM, 0, 0 },
    { "Arbiter Neutral Town", 0x24, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Arbiter Good Town", 0x24, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Arbiter Evil Town", 0x24, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Necromancer Throne Room Empty", 0x24, 0, HOUSE_TYPE_THRONE_ROOM, 0, 0 },
    { "", 0x24, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "", 0x24, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "", 0x24, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "", 0x24, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Boat01", 0xF, 0, HOUSE_TYPE_HOUSE, 53, 3 },
    { "", 0x24, 0, HOUSE_TYPE_BOAT, 0, 0 },
    { "", 0x24, 0, HOUSE_TYPE_BOAT, 0, 0 },
    { "", 0x24, 0, HOUSE_TYPE_BOAT, 0, 0 },
    { "", 0x24, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "Arbiter Room Neutral", 0x24, 0, HOUSE_TYPE_HOUSE, 0, 0 }, // this movie doesn't exist
    { "Out02 Castle Harmondy Abandoned", 0x24, 0, HOUSE_TYPE_CASTLE, 0, 0 },
    { "Human Temple02", 0x24, 0x3AB, HOUSE_TYPE_TEMPLE, 27, 0 },
    { "Player Castle Good", 0x24, 0, HOUSE_TYPE_CASTLE, 0, 0 },
    { "Player Castle Bad", 0x24, 0, HOUSE_TYPE_CASTLE, 0, 0 }
} };

static const std::array<const HouseAnimDescr, 119> mm6AnimatedRooms = { { // 0x4BE888 in MM6.exe.
    { "", 4, 500, HOUSE_TYPE_INVALID, 0, 0 },
    { "blcksrch", 22, 505, HOUSE_TYPE_WEAPON_SHOP, 34, 4 },
    { "Blcksmid", 13, 506, HOUSE_TYPE_WEAPON_SHOP, 33, 0 },
    { "blcksPor", 23, 507, HOUSE_TYPE_WEAPON_SHOP, 32, 0 },
    { "Apthcrch", 10, 501, HOUSE_TYPE_MAGIC_SHOP, 46, 0 },
    { "Apthcmid", 14, 502, HOUSE_TYPE_MAGIC_SHOP, 45, 0 },
    { "Apthcwch", 42, 503, HOUSE_TYPE_MAGIC_SHOP, 44, 0 },
    { "magrch", 30, 516, HOUSE_TYPE_MAGIC_SHOP, 43, 0 },
    { "magmid", 7, 517, HOUSE_TYPE_MAGIC_SHOP, 42, 0 },
    { "magicpor", 36, 518, HOUSE_TYPE_MAGIC_SHOP, 41, 3 },
    { "genstrch", 14, 513, HOUSE_TYPE_GENERAL_STORE, 40, 0 },
    { "genstmid", 12, 514, HOUSE_TYPE_GENERAL_STORE, 39, 0 },
    { "genstpor", 11, 515, HOUSE_TYPE_GENERAL_STORE, 38, 0 },
    { "Cityrich", 16, 0, HOUSE_TYPE_TOWN_HALL, 14, 0 },
    { "Citymid", 41, 0, HOUSE_TYPE_TOWN_HALL, 13, 0 },
    { "CityPoor", 14, 0, HOUSE_TYPE_TOWN_HALL, 12, 5 },
    { "CitySpec", 30, 0, HOUSE_TYPE_TOWN_HALL, 0, 0 },
    { "Citytrtr", 16, 0, HOUSE_TYPE_TOWN_HALL, 0, 0 },
    { "throne06", 25, 0, HOUSE_TYPE_THRONE_ROOM, 61, 0 },
    { "throne03", 9, 0, HOUSE_TYPE_THRONE_ROOM, 60, 0 },
    { "throne02", 34, 0, HOUSE_TYPE_THRONE_ROOM, 59, 0 },
    { "throne01", 19, 0, HOUSE_TYPE_THRONE_ROOM, 63, 0 },
    { "throne05", 18, 0, HOUSE_TYPE_THRONE_ROOM, 62, 0 },
    { "throne04", 38, 0, HOUSE_TYPE_THRONE_ROOM, 64, 0 },
    { "tavpoor1", 13, 175, HOUSE_TYPE_TAVERN, 21, 0 },
    { "tavrich", 15, 530, HOUSE_TYPE_TAVERN, 20, 4 },
    { "tavpoor2", 21, 20, HOUSE_TYPE_TAVERN, 22, 0 },
    { "TavMid", 36, 297, HOUSE_TYPE_TAVERN, 23, 0 },
    { "tavpirat", 13, 358, HOUSE_TYPE_TAVERN, 24, 4 },
    { "tavgob", 20, 552, HOUSE_TYPE_TAVERN, 25, 0 },
    { "temppoor", 36, 550, HOUSE_TYPE_TEMPLE, 16, 3 },
    { "tempmid", 31, 549, HOUSE_TYPE_TEMPLE, 18, 0 },
    { "temprich", 18, 548, HOUSE_TYPE_TEMPLE, 17, 0 },
    { "tempevil", 30, 551, HOUSE_TYPE_TEMPLE, 19, 3 },
    { "tempruin", 32, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "t7", 24, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "t6", 49, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "t1", 24, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "t4", 49, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "t5", 20, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "t8", 49, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "oracrich", 17, 0, HOUSE_TYPE_SEER, 2, 0 },
    { "oracpoor", 33, 0, HOUSE_TYPE_SEER, 1, 0 },
    { "circus1", 55, 0, HOUSE_TYPE_CIRCUS, 0, 0 },
    { "Bank", 6, 504, HOUSE_TYPE_BANK, 15, 0 },
    { "stables", 33, 385, HOUSE_TYPE_STABLE, 11, 3 },
    { "ship", 15, 72, HOUSE_TYPE_BOAT, 10, 3 },
    { "jail", 49, 0, HOUSE_TYPE_JAIL, 0, 0 },
    { "thfrich", 37, 533, HOUSE_TYPE_SHADOW_GUILD, 28, 0 },
    { "thfpoor", 35, 534, HOUSE_TYPE_SHADOW_GUILD, 27, 0 },
    { "thfpirat", 36, 535, HOUSE_TYPE_SHADOW_GUILD, 26, 4 },
    { "mercrich", 39, 519, HOUSE_TYPE_MERCENARY_GUILD, 31, 0 },
    { "mercmid", 39, 520, HOUSE_TYPE_MERCENARY_GUILD, 30, 0 },
    { "mercpoor", 39, 521, HOUSE_TYPE_MERCENARY_GUILD, 29, 4 },
    { "elemFire", 28, 510, HOUSE_TYPE_FIRE_GUILD, 47, 0 },
    { "elemerth", 27, 509, HOUSE_TYPE_EARTH_GUILD, 50, 0 },
    { "elemair", 29, 508, HOUSE_TYPE_AIR_GUILD, 48, 3 },
    { "elemwatr", 26, 511, HOUSE_TYPE_WATER_GUILD, 49, 0 },
    { "elemall", 43, 512, HOUSE_TYPE_ELEMENTAL_GUILD, 56, 3 },
    { "mirpthl", 24, 332, HOUSE_TYPE_LIGHT_GUILD, 54, 3 },
    { "mirpthd", 24, 91, HOUSE_TYPE_DARK_GUILD, 55, 3 },
    { "mirpthdl", 24, 0, HOUSE_TYPE_MIRRORED_PATH_GUILD, 58, 3 },
    { "selfspir", 25, 260, HOUSE_TYPE_SPIRIT_GUILD, 51, 0 },
    { "selfmind", 38, 61, HOUSE_TYPE_MIND_GUILD, 52, 0 },
    { "selfbody", 25, 549, HOUSE_TYPE_BODY_GUILD, 53, 0 },
    { "selfall", 18, 256, HOUSE_TYPE_SELF_GUILD, 57, 0 },
    { "roompor1", 8, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "roompor2", 3, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "roompor3", 13, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "roompor4", 2, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "roommid1", 36, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "roommid2", 36, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "roommid3", 1, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "roommid4", 15, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "roomrch1", 9, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "roomrch2", 41, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "roomrch3", 30, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "roomrch4", 24, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "ArmRich", 22, 545, HOUSE_TYPE_ARMOR_SHOP, 37, 0 },
    { "Armmid", 36, 546, HOUSE_TYPE_ARMOR_SHOP, 36, 4 },
    { "Armpoor", 13, 547, HOUSE_TYPE_ARMOR_SHOP, 35, 4 },
    { "train1", 40, 532, HOUSE_TYPE_TRAINING_GROUND, 3, 4 },
    { "train2", 44, 532, HOUSE_TYPE_TRAINING_GROUND, 4, 4 },
    { "train3", 45, 532, HOUSE_TYPE_TRAINING_GROUND, 5, 4 },
    { "train4", 24, 532, HOUSE_TYPE_TRAINING_GROUND, 6, 4 },
    { "train5", 22, 532, HOUSE_TYPE_TRAINING_GROUND, 7, 4 },
    { "train6", 8, 532, HOUSE_TYPE_TRAINING_GROUND, 8, 4 },
    { "Pyramid", 53, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "hive", 54, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "d14", 52, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "d06", 24, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "d16", 49, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "d05", 13, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "d15", 46, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "d13", 25, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "d17", 25, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "d03", 30, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "d09", 51, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "d12", 25, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "t2", 25, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "t3", 47, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "d10", 49, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "d11", 13, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "d02", 20, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "d04", 49, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "d18", 49, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "d19", 20, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "d07", 51, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "d20", 49, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "d08", 19, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "CstlGood", 14, 0, HOUSE_TYPE_CASTLE, 9, 3 },
    { "d01", 49, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "cd1", 25, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "cd2", 49, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "cd3", 36, 0, HOUSE_TYPE_DUNGEON, 0, 0 },
    { "circus2", 55, 0, HOUSE_TYPE_CIRCUS, 0, 0 },
    { "statue", 55, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "archloop", 55, 0, HOUSE_TYPE_HOUSE, 0, 0 },
    { "noarchie", 55, 0, HOUSE_TYPE_HOUSE, 0, 0 }
} };

const HouseAnimDescr &houseRoom(int animationId) {
    return engine->resources()->isMm6() ? mm6AnimatedRooms[animationId] : pAnimatedRooms[animationId];
}

/**
 * @param count                         Number of people in the house.
 * @param index                         Number of the person, from 0.
 * @return                              Position of the person's portrait.
 */
static Pointi housePortraitPosition(int count, int index) {
    if (!engine->resources()->isMm6())
        return {pNPCPortraits_x[count - 1][index], pNPCPortraits_y[count - 1][index]};

    static constexpr int COLUMNS[6][6] = {{525}, {525, 525}, {525, 525, 525}, {525, 486, 564, 525}, {525, 486, 564, 486, 564}, {486, 564, 486, 564, 486, 564}};
    static constexpr int ROWS[6][6] = {{34}, {34, 129}, {34, 129, 224}, {34, 129, 129, 224}, {34, 129, 129, 224, 224}, {34, 34, 129, 129, 224, 224}};
    return {COLUMNS[count - 1][index], ROWS[count - 1][index]};
}

/**
 * @return                              Area of the button that ends a conversation or leaves the house.
 */
static Recti houseExitButtonRect() {
    return engine->resources()->isMm6() ? Recti(526, 313, 75, 33) : Recti(471, 445, 169, 35);
}

const IndexedArray<int, HOUSE_TYPE_WEAPON_SHOP, HOUSE_TYPE_DARK_GUILD> itemAmountInShop = {{
    {HOUSE_TYPE_WEAPON_SHOP,   6},
    {HOUSE_TYPE_ARMOR_SHOP,    8},
    {HOUSE_TYPE_MAGIC_SHOP,   12},
    {HOUSE_TYPE_ALCHEMY_SHOP, 12},
    {HOUSE_TYPE_FIRE_GUILD,   12},
    {HOUSE_TYPE_AIR_GUILD,    12},
    {HOUSE_TYPE_WATER_GUILD,  12},
    {HOUSE_TYPE_EARTH_GUILD,  12},
    {HOUSE_TYPE_SPIRIT_GUILD, 12},
    {HOUSE_TYPE_MIND_GUILD,   12},
    {HOUSE_TYPE_BODY_GUILD,   12},
    {HOUSE_TYPE_LIGHT_GUILD,  12},
    {HOUSE_TYPE_DARK_GUILD,   12}
}};

static constexpr IndexedArray<const char *, HOUSE_TYPE_WEAPON_SHOP, HOUSE_TYPE_MIRRORED_PATH_GUILD> shopBackgroundNames = {{
    {HOUSE_TYPE_WEAPON_SHOP,           "WEPNTABL"},
    {HOUSE_TYPE_ARMOR_SHOP,            "ARMORY"},
    {HOUSE_TYPE_MAGIC_SHOP,            "MAGSHELF"},
    {HOUSE_TYPE_ALCHEMY_SHOP,          "MAGSHELF"},
    {HOUSE_TYPE_FIRE_GUILD,            "MAGSHELF"},
    {HOUSE_TYPE_AIR_GUILD,             "MAGSHELF"},
    {HOUSE_TYPE_WATER_GUILD,           "MAGSHELF"},
    {HOUSE_TYPE_EARTH_GUILD,           "MAGSHELF"},
    {HOUSE_TYPE_SPIRIT_GUILD,          "MAGSHELF"},
    {HOUSE_TYPE_MIND_GUILD,            "MAGSHELF"},
    {HOUSE_TYPE_BODY_GUILD,            "MAGSHELF"},
    {HOUSE_TYPE_LIGHT_GUILD,           "MAGSHELF"},
    {HOUSE_TYPE_DARK_GUILD,            "MAGSHELF"},
    {HOUSE_TYPE_ELEMENTAL_GUILD,       "MAGSHELF"},
    {HOUSE_TYPE_SELF_GUILD,            "MAGSHELF"},
    {HOUSE_TYPE_MIRRORED_PATH_GUILD,   "MAGSHELF"}
}};

/**
 * @param house                         Which ending to show, `hive.evt` enters them like houses.
 * @return                              Always false, there is no house to enter.
 */
static bool finishGameMm6(HouseId house) {
    if (house == HOUSE_GOOD_ENDING_MM6 || house == HOUSE_BAD_ENDING_MM6)
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_ShowGameOverWindow, house == HOUSE_GOOD_ENDING_MM6, 0);
    return false;
}

static HouseId sceneNextHouseMm6 = HOUSE_INVALID; // The party gets there when the video ends.
static bool isTraitorLeavingMm6 = false;

void showNpcLeavingMm6() {
    if (!window_SpeakInHouse)
        return;
    if (window_SpeakInHouse->houseId() == HOUSE_COUNCIL_MM6) {
        isTraitorLeavingMm6 = true;
        sceneNextHouseMm6 = HOUSE_COUNCIL_MM6;
    } else if (window_SpeakInHouse->houseId() == HOUSE_LIBRARY_WITH_ARCHIBALD_MM6) {
        pMediaPlayer->finishHouseMovie();
        sceneNextHouseMm6 = HOUSE_LIBRARY_EMPTY_MM6;
    }
}

void updateHouseSceneMm6() {
    if (!window_SpeakInHouse || sceneNextHouseMm6 == HOUSE_INVALID || (!isTraitorLeavingMm6 && pMediaPlayer->IsMoviePlaying()))
        return;

    HouseId house = sceneNextHouseMm6;
    std::string text = current_npc_text;
    pMediaPlayer->Unload();
    pDialogueWindow = nullptr;
    window_SpeakInHouse = nullptr; // Clears the people of the house, so it has to go before the next one opens.
    if (enterHouse(house)) {
        createHouseUI(house);
        current_npc_text = text;
        pMediaPlayer->HouseMovieLoop();
    }
}

bool enterHouse(HouseId uHouseID) {
    engine->_statusBar->clearAll();
    engine->_messageQueue->clear();

    bool isMm6 = engine->resources()->isMm6();
    if (isMm6 && !houseTable.indices().contains(uHouseID))
        return finishGameMm6(uHouseID);

    if (uHouseID == HOUSE_THRONEROOM_WIN_GOOD || uHouseID == HOUSE_THRONEROOM_WIN_EVIL) {
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_ShowGameOverWindow, 0, 0);
        return false;
    }

    current_npc_text.clear();

    int openHours = houseTable[uHouseID].uOpenTime;
    int closeHours = houseTable[uHouseID].uCloseTime;
    Time currentTime = pParty->GetPlayingTime();
    Time currentTimeDays = Time::fromDays(currentTime.toDays());
    bool isOpened = false;
    Time openTime = currentTimeDays + Duration::fromHours(openHours);
    Time closeTime = currentTimeDays + Duration::fromHours(closeHours);

    if (closeHours > openHours) {
        // Store opens during the day.
        isOpened = (currentTime >= openTime) && (currentTime <= closeTime);
    } else {
        // Store opens at night.
        isOpened = (currentTime <= closeTime) || (currentTime >= openTime);
    }

    if (!isOpened) {
        CivilTime openCivilTime = openTime.toCivilTime();
        CivilTime closeCivilTime = closeTime.toCivilTime();

        engine->_statusBar->setEvent(LSTR_THIS_PLACE_IS_OPEN_FROM_DS_TO_DS,
                                     openCivilTime.hourAmPm,
                                     localization->amPm(openCivilTime.isPm),
                                     closeCivilTime.hourAmPm,
                                     localization->amPm(closeCivilTime.isPm));
        if (pParty->hasActiveCharacter())
            pParty->activeCharacter().playReaction(SPEECH_STORE_CLOSED);

        return false;
    }

    if (!isMm6 && isShop(uHouseID)) {
        if (!(pParty->PartyTimes.shopBanTimes[uHouseID]) || (pParty->PartyTimes.shopBanTimes[uHouseID] <= pParty->GetPlayingTime())) {
            pParty->PartyTimes.shopBanTimes[uHouseID] = Time();
        } else {
            engine->_statusBar->setEvent(LSTR_YOUVE_BEEN_BANNED_FROM_THIS_SHOP);
            return false;
        }
    }

    uCurrentHouse_Animation = houseTable[uHouseID].uAnimationID;
    if (isMm6 && houseRoom(uCurrentHouse_Animation).uBuildingType == HOUSE_TYPE_THRONE_ROOM && currentLocationInfo().reputation <= -1000) {
        uHouseID = static_cast<HouseId>(167); // Jail.
        uCurrentHouse_Animation = houseTable[uHouseID].uAnimationID;
        pParty->GetPlayingTime() += Duration::fromYears(1);
        pParty->last_regenerated = pParty->GetPlayingTime(); // No regeneration over the skipped year.
        ++pParty->uNumPrisonTerms;
        currentLocationInfo().reputation = 0;
        for (Character &player : pParty->pCharacters) {
            player.timeToRecovery = 0_ticks;
            player.giveAward(static_cast<AwardId>(83));
        }
    } else if (!isMm6 && houseRoom(uCurrentHouse_Animation).uBuildingType == HOUSE_TYPE_THRONE_ROOM && pParty->uFine) { // going to jail
        uHouseID = HOUSE_JAIL;
        uCurrentHouse_Animation = houseTable[uHouseID].uAnimationID;
        restAndHeal(Duration::fromYears(1));
        ++pParty->uNumPrisonTerms;
        pParty->uFine = 0;
        for (Character &player : pParty->pCharacters) {
            player.timeToRecovery = 0_ticks;
            player.uNumDivineInterventionCastsThisDay = 0;
            player.giveAward(AWARD_PRISON_TERMS);
        }
    }

    currentHouseNpc = -1;

    prepareHouse(uHouseID);

    if (houseNpcs.size() == 1)
        currentHouseNpc = 0;
    sceneNextHouseMm6 = HOUSE_INVALID;
    if (isMm6 && uHouseID == HOUSE_LIBRARY_WITH_STATUE_MM6 && (pParty->hasItem(ITEM_MM6_TANIRS_BELL) || pParty->pPickedItem.itemId == ITEM_MM6_TANIRS_BELL)) {
        pMediaPlayer->OpenHouseMovie("archie", false);
        sceneNextHouseMm6 = HOUSE_LIBRARY_WITH_ARCHIBALD_MM6;
    } else if (std::exchange(isTraitorLeavingMm6, false) && uHouseID == HOUSE_COUNCIL_MM6) {
        pMediaPlayer->OpenHouseMovie("Citytrtr", false);
        sceneNextHouseMm6 = HOUSE_COUNCIL_MM6;
    } else {
        pMediaPlayer->OpenHouseMovie(houseRoom(uCurrentHouse_Animation).video_name);
    }
    HouseType type = houseTable[uHouseID].uType;
    if (isMm6 ? isGuildMm6(uHouseID) : isMagicGuild(uHouseID)) {
        // TODO(pskelton): check this behaviour
        if (!pParty->hasActiveCharacter()) // avoid nzi
            pParty->setActiveToFirstCanAct();

        if (!isGuildMember(pParty->activeCharacter(), uHouseID)) {
            playHouseSound(uHouseID, HOUSE_SOUND_MAGIC_GUILD_MEMBERS_ONLY);
            return true;
        }
    } else if ((type == HOUSE_TYPE_STABLE || type == HOUSE_TYPE_BOAT) && !isTravelAvailable(uHouseID)) {
        return true;
    }
    playHouseSound(uHouseID, HOUSE_SOUND_GENERAL_GREETING);
    return true;
}

void prepareHouse(HouseId house) {
    houseNpcs.clear();

    // Default proprietor of non-simple houses
    int proprietorId = houseRoom(houseTable[house].uAnimationID).house_npc_id;
    if (proprietorId) {
        HouseNpcDesc desc;
        desc.type = HOUSE_PROPRIETOR;
        desc.label = localization->format(LSTR_CONVERSE_WITH_S, houseTable[house].pProprieterName);
        desc.icon = assets->getIcon(fmt::format("npc{:03}", proprietorId));

        houseNpcs.push_back(desc);
    }

    // NPCs of this house
    for (int i = 1; i < pNPCStats->uNumNewNPCs; ++i) {
        if (pNPCStats->pNPCData[i].house == house) {
            if (!(pNPCStats->pNPCData[i].flags & NPC_HIRED)) {
                HouseNpcDesc desc;
                desc.type = HOUSE_NPC;
                desc.label = localization->format(LSTR_CONVERSE_WITH_S, pNPCStats->pNPCData[i].name);
                desc.icon = assets->getIcon(fmt::format("npc{:03}", pNPCStats->pNPCData[i].portraitId));
                desc.npc = &pNPCStats->pNPCData[i];

                houseNpcs.push_back(desc);
                if (!engine->resources()->isMm6() && !(pNPCStats->pNPCData[i].flags & NPC_GREETED_SECOND)) {
                    if (pNPCStats->pNPCData[i].flags & NPC_GREETED_FIRST) {
                        pNPCStats->pNPCData[i].flags &= ~NPC_GREETED_FIRST;
                        pNPCStats->pNPCData[i].flags |= NPC_GREETED_SECOND;
                    } else {
                        pNPCStats->pNPCData[i].flags |= NPC_GREETED_FIRST;
                    }
                }
            }
        }
    }

    // Dungeon entry (not present in MM7)
    if (houseTable[house].uExitPicID) {
        int restriction = houseTable[house].exitRestriction;
        if (restriction <= 0 || pParty->_questBits[static_cast<QuestBit>(restriction)]) {
            MapId id = houseTable[house].uExitMapID;

            HouseNpcDesc desc;
            desc.type = HOUSE_TRANSITION;
            desc.label = localization->format(LSTR_ENTER_S, pMapTable->pInfos[id].name);
            desc.icon = assets->getIcon(engine->resources()->isMm6() ? transitionPictureMm6(houseTable[house].uExitPicID) : pHouse_ExitPictures[static_cast<int>(id)]);
            desc.targetMapID = id;

            houseNpcs.push_back(desc);
        }
    }
}

/**
 * TODO(Nik-RE-dev): untested until houses NPC can join the party
 *
 * @offset 0x4B40E6
 */
void NPCHireableDialogPrepare() {
    int v0 = 0;
    NPCData *v1 = houseNpcs[currentHouseNpc].npc;

    pDialogueWindow = std::make_unique<GUIWindow>(WINDOW_DIALOGUE, Pointi(0, 0), Sizei(render->GetRenderDimensions().w, 350));
    pBtn_ExitCancel = pDialogueWindow->CreateButton({471, 445}, {169, 35}, BUTTON_TYPE_NORMAL, 0,
        UIMSG_Escape, 0, INPUT_ACTION_INVALID, localization->str(LSTR_CANCEL), {ui_exit_cancel_button_background}
    );
    pDialogueWindow->CreateButton({0, 0}, {0, 0}, BUTTON_TYPE_NORMAL, 0, UIMSG_HouseScreenClick, 0);
    if (!pNPCStats->pProfessions[v1->profession].pBenefits.empty()) {
        pDialogueWindow->CreateButton("HouseNpcDialogue_ProfessionDetails", {480, 160}, {140, 30}, BUTTON_TYPE_NORMAL, 0,
            UIMSG_SelectHouseNPCDialogueOption, std::to_underlying(DIALOGUE_PROFESSION_DETAILS), INPUT_ACTION_INVALID, localization->str(LSTR_MORE_INFORMATION)
        );
        v0 = 1;
    }
    pDialogueWindow->CreateButton("HouseNpcDialogue_HireFire", {480, 30 * v0 + 160}, {140, 30}, BUTTON_TYPE_NORMAL, 0,
        UIMSG_SelectHouseNPCDialogueOption, std::to_underlying(DIALOGUE_HIRE_FIRE), INPUT_ACTION_INVALID, localization->str(LSTR_HIRE));
    pDialogueWindow->setKeyboardControlGroup(v0 + 1, false, 0, 2);
    window_SpeakInHouse->setCurrentDialogue(DIALOGUE_OTHER);
}

void selectHouseNPCDialogueOption(DialogueId topic) {
    NPCData *pCurrentNPCInfo = houseNpcs[currentHouseNpc].npc;

    if (engine->resources()->isMm6()) {
        selectMm6DialogueOption(topic, pCurrentNPCInfo);
        if (window_SpeakInHouse && pDialogueWindow) { // The script can take the party elsewhere.
            window_SpeakInHouse->setCurrentDialogue(isMm6OfferOpen() ? DIALOGUE_OTHER : DIALOGUE_MAIN);
            window_SpeakInHouse->reinitDialogueWindow();
            window_SpeakInHouse->initializeNPCDialogueButtons(mm6DialogueOptions(pCurrentNPCInfo, false));
        }
        return;
    }

    if (topic >= DIALOGUE_SCRIPTED_LINE_1 && topic <= DIALOGUE_SCRIPTED_LINE_6) {
        DialogueId newTopic = handleScriptedNPCTopicSelection(topic, pCurrentNPCInfo);

        if (newTopic != DIALOGUE_MAIN) {
            window_SpeakInHouse->setCurrentDialogue(DIALOGUE_OTHER);
            window_SpeakInHouse->reinitDialogueWindow();
            window_SpeakInHouse->initializeNPCDialogueButtons(listNPCDialogueOptions(newTopic));
        }
        BackToHouseMenu();
        return;
    }

    if (topic == DIALOGUE_13_hiring_related) {
        current_npc_text = BuildDialogueString(pNPCStats->pProfessions[pCurrentNPCInfo->profession].pJoinText,
                                               pParty->activeCharacterIndex(), pCurrentNPCInfo);
        NPCHireableDialogPrepare();
        dialogue_show_profession_details = false;
        BackToHouseMenu();
        return;
    }

    selectSpecialNPCTopicSelection(topic, pCurrentNPCInfo);

    if (topic != DIALOGUE_HIRE_FIRE) {
        if (topic == DIALOGUE_PROFESSION_DETAILS) {
            if (dialogue_show_profession_details) {
                current_npc_text = BuildDialogueString(pNPCStats->pProfessions[pCurrentNPCInfo->profession].pBenefits,
                                                       pParty->activeCharacterIndex(), pCurrentNPCInfo);
            } else {
                current_npc_text = BuildDialogueString(pNPCStats->pProfessions[pCurrentNPCInfo->profession].pJoinText,
                                                       pParty->activeCharacterIndex(), pCurrentNPCInfo);
            }
        }
        BackToHouseMenu();
        return;
    }

    if (!pCurrentNPCInfo->Hired()) {
        current_npc_text = BuildDialogueString(pNPCStats->pProfessions[pCurrentNPCInfo->profession].pJoinText,
                                               pParty->activeCharacterIndex(), pCurrentNPCInfo);
        BackToHouseMenu();
        return;
    }

    prepareHouse(window_SpeakInHouse->houseId());
    BackToHouseMenu();
}

void updateHouseNPCTopics(int npc) {
    int num_menu_buttons = 0;

    currentHouseNpc = npc;
    if (window_SpeakInHouse->currentDialogue() != DIALOGUE_OTHER) {
        for (HouseNpcDesc &desc : houseNpcs) {
            desc.button->Release();
            desc.button = nullptr;
        }
    }
    if (houseNpcs[npc].type == HOUSE_TRANSITION) {
        bool isMm6 = engine->resources()->isMm6();
        int buttonsY = isMm6 ? 313 : 445;
        // TODO(Nik-RE-dev): can use GUIWindow_Transition
        pDialogueWindow = std::make_unique<GUIWindow>(WINDOW_DIALOGUE, Pointi(0, 0), render->GetRenderDimensions());
        pBtn_ExitCancel = pDialogueWindow->CreateButton("House_ExitNo", {566, buttonsY}, {75, 33}, BUTTON_TYPE_NORMAL, 0, UIMSG_Escape, 0, INPUT_ACTION_TRANSITION_NO,
                                                       localization->str(LSTR_CANCEL), {ui_buttdesc2});
        pBtn_YES = pDialogueWindow->CreateButton("House_ExitYes", {486, buttonsY}, {75, 33}, BUTTON_TYPE_NORMAL, 0, UIMSG_HouseTransitionConfirmation, 1,
                                                INPUT_ACTION_TRANSITION_YES, houseNpcs[npc].label, {ui_buttyes2});
        pDialogueWindow->CreateButton(housePortraitPosition(1, 0), {63, 73}, BUTTON_TYPE_NORMAL, 0, UIMSG_HouseTransitionConfirmation, 1,
                                      INPUT_ACTION_INTERACT, houseNpcs[npc].label);
        pDialogueWindow->CreateButton({8, 8}, {460, 344}, BUTTON_TYPE_NORMAL, 0, UIMSG_HouseTransitionConfirmation, 1, INPUT_ACTION_TRANSITION_YES, houseNpcs[npc].label);
    } else {
        window_SpeakInHouse->setCurrentDialogue(DIALOGUE_MAIN);
        window_SpeakInHouse->reinitDialogueWindow();
        if (houseNpcs[npc].type == HOUSE_PROPRIETOR) {
            window_SpeakInHouse->initializeProprietorDialogue();
        } else {
            window_SpeakInHouse->initializeNPCDialogue(npc);
        }
    }
}

void selectProprietorDialogueOption(DialogueId option) {
    if (!pDialogueWindow || !pDialogueWindow->pNumPresenceButton)
        return;

    pParty->placeHeldItemInInventoryOrDrop();

    window_SpeakInHouse->houseDialogueOptionSelected(option);
    window_SpeakInHouse->reinitDialogueWindow();
    window_SpeakInHouse->initializeProprietorDialogue();
}

bool houseDialogueGoBack() {
    engine->_messageQueue->clear();
    current_npc_text.clear();
    pParty->placeHeldItemInInventoryOrDrop();

    if (currentHouseNpc == -1)
        return false;

    if (window_SpeakInHouse->currentDialogue() == DIALOGUE_OTHER) {
        updateHouseNPCTopics(currentHouseNpc);
        BackToHouseMenu();
        return true;
    }

    if (window_SpeakInHouse->currentDialogue() == DIALOGUE_NULL ||
        window_SpeakInHouse->currentDialogue() == DIALOGUE_MAIN) {
        currentHouseNpc = -1;
        window_SpeakInHouse->updateDialogueOnEscape();
        // we are in the middle of the update windows loop, so we need to delay closing the dialogue window until the end of the frame
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_CloseDialogueWindow, 0, 0);

        if (houseNpcs.size() == 1)
            return false;

        pBtn_ExitCancel = window_SpeakInHouse->vButtons.front();
        for (int i = 0; i < houseNpcs.size(); ++i) {
            Pointi pos = housePortraitPosition(houseNpcs.size(), i);
            houseNpcs[i].button = window_SpeakInHouse->CreateButton(fmt::format("House_Npc{}", i), pos, {63, 73}, BUTTON_TYPE_NORMAL, 0,
                                                                    UIMSG_ClickHouseNPCPortrait, i, INPUT_ACTION_INVALID, houseNpcs[i].label);
        }

        BackToHouseMenu();
        return true;
    }

    window_SpeakInHouse->updateDialogueOnEscape();
    window_SpeakInHouse->reinitDialogueWindow();
    window_SpeakInHouse->initializeProprietorDialogue();

    return true;
}

void houseDialogueGoBackToTop() {
    while (houseDialogueGoBack()) {}
}

void createHouseUI(HouseId houseId) {
    if (engine->resources()->isMm6()) {
        switch (houseTable[houseId].uType) {
          case HOUSE_TYPE_WEAPON_SHOP:
          case HOUSE_TYPE_ARMOR_SHOP:
          case HOUSE_TYPE_MAGIC_SHOP:
          case HOUSE_TYPE_GENERAL_STORE:
            window_SpeakInHouse = std::make_unique<GUIWindow_Mm6Shop>(houseId);
            break;
          case HOUSE_TYPE_TEMPLE:
            window_SpeakInHouse = std::make_unique<GUIWindow_Temple>(houseId);
            break;
          case HOUSE_TYPE_TRAINING_GROUND:
            window_SpeakInHouse = std::make_unique<GUIWindow_Training>(houseId);
            break;
          case HOUSE_TYPE_TAVERN:
            window_SpeakInHouse = std::make_unique<GUIWindow_Tavern>(houseId);
            break;
          case HOUSE_TYPE_BANK:
            window_SpeakInHouse = std::make_unique<GUIWindow_Bank>(houseId);
            break;
          case HOUSE_TYPE_STABLE:
          case HOUSE_TYPE_BOAT:
            window_SpeakInHouse = std::make_unique<GUIWindow_Transport>(houseId);
            break;
          case HOUSE_TYPE_FIRE_GUILD:
          case HOUSE_TYPE_AIR_GUILD:
          case HOUSE_TYPE_WATER_GUILD:
          case HOUSE_TYPE_EARTH_GUILD:
          case HOUSE_TYPE_SPIRIT_GUILD:
          case HOUSE_TYPE_MIND_GUILD:
          case HOUSE_TYPE_BODY_GUILD:
          case HOUSE_TYPE_LIGHT_GUILD:
          case HOUSE_TYPE_DARK_GUILD:
          case HOUSE_TYPE_ELEMENTAL_GUILD:
          case HOUSE_TYPE_SELF_GUILD:
          case HOUSE_TYPE_MERCENARY_GUILD:
          case HOUSE_TYPE_SHADOW_GUILD:
            window_SpeakInHouse = std::make_unique<GUIWindow_MagicGuild>(houseId);
            break;
          default:
            window_SpeakInHouse = std::make_unique<GUIWindow_House>(houseId);
            break;
        }
        if (houseNpcs.size() == 1)
            updateHouseNPCTopics(0);
        return;
    }

    switch (houseTable[houseId].uType) {
      case HOUSE_TYPE_FIRE_GUILD:
      case HOUSE_TYPE_AIR_GUILD:
      case HOUSE_TYPE_WATER_GUILD:
      case HOUSE_TYPE_EARTH_GUILD:
      case HOUSE_TYPE_SPIRIT_GUILD:
      case HOUSE_TYPE_MIND_GUILD:
      case HOUSE_TYPE_BODY_GUILD:
      case HOUSE_TYPE_LIGHT_GUILD:
      case HOUSE_TYPE_DARK_GUILD:
      case HOUSE_TYPE_ELEMENTAL_GUILD:
      case HOUSE_TYPE_SELF_GUILD:
      case HOUSE_TYPE_MIRRORED_PATH_GUILD:
        window_SpeakInHouse = std::make_unique<GUIWindow_MagicGuild>(houseId);
        break;
      case HOUSE_TYPE_BANK:
        window_SpeakInHouse = std::make_unique<GUIWindow_Bank>(houseId);
        break;
      case HOUSE_TYPE_TEMPLE:
        window_SpeakInHouse = std::make_unique<GUIWindow_Temple>(houseId);
        break;
      case HOUSE_TYPE_TAVERN:
        window_SpeakInHouse = std::make_unique<GUIWindow_Tavern>(houseId);
        break;
      case HOUSE_TYPE_TRAINING_GROUND:
        window_SpeakInHouse = std::make_unique<GUIWindow_Training>(houseId);
        break;
      case HOUSE_TYPE_STABLE:
      case HOUSE_TYPE_BOAT:
        window_SpeakInHouse = std::make_unique<GUIWindow_Transport>(houseId);
        break;
      case HOUSE_TYPE_TOWN_HALL:
        window_SpeakInHouse = std::make_unique<GUIWindow_TownHall>(houseId);
        break;
      case HOUSE_TYPE_JAIL:
        window_SpeakInHouse = std::make_unique<GUIWindow_Jail>(houseId);
        break;
      case HOUSE_TYPE_MERCENARY_GUILD:
        window_SpeakInHouse = std::make_unique<GUIWindow_MercenaryGuild>(houseId);
        break;
      case HOUSE_TYPE_WEAPON_SHOP:
        window_SpeakInHouse = std::make_unique<GUIWindow_WeaponShop>(houseId);
        break;
      case HOUSE_TYPE_ARMOR_SHOP:
        window_SpeakInHouse = std::make_unique<GUIWindow_ArmorShop>(houseId);
        break;
      case HOUSE_TYPE_MAGIC_SHOP:
        window_SpeakInHouse = std::make_unique<GUIWindow_MagicShop>(houseId);
        break;
      case HOUSE_TYPE_ALCHEMY_SHOP:
        window_SpeakInHouse = std::make_unique<GUIWindow_AlchemyShop>(houseId);
        break;
      default:
        window_SpeakInHouse = std::make_unique<GUIWindow_House>(houseId);
        break;
    }

    if (houseNpcs.size() == 1)
        updateHouseNPCTopics(0);
}

void BackToHouseMenu() {
    // Dead since #840, the crash this block caused in MM7 - id 165 is MM6's High Council but MM7's Master
    // Guild of Body in Erathia. It rebuilt house 165's window on a return to the menu with no movie playing.
    // Four things in it no longer compile, so MM6 will need more than flipping the #if.
#if 0
    if (window_SpeakInHouse && window_SpeakInHouse->houseId() == 165 &&
        !pMovie_Track) {
        GameOverNoSound = true;
        houseDialogueGoBack();
        window_SpeakInHouse->Release();
        pParty->uFlags &= 0xFFFFFFFD;
        if (enterHouse(HOUSE_BODY_GUILD_MASTER_ERATHIA)) {
            pAudioPlayer->playUISound(SOUND_Invalid);
            createHouseUI(HOUSE_BODY_GUILD_MASTER_ERATHIA);
        }
        GameOverNoSound = false;
    }
#endif
}

static SoundId houseSoundId(int roomSoundId, HouseSoundType type) {
    return SoundId(30000 + 100 * roomSoundId + std::to_underlying(type));
}

void playHouseSound(HouseId houseID, HouseSoundType type) {
    if (houseID != HOUSE_INVALID && houseRoom(houseTable[houseID].uAnimationID).uRoomSoundId) {
        int roomSoundId = houseRoom(houseTable[houseID].uAnimationID).uRoomSoundId;
        pAudioPlayer->playHouseSound(houseSoundId(roomSoundId, type), true);
    }
}

int64_t houseSoundLengthMs(HouseId houseId, HouseSoundType type) {
    int roomSoundId = houseRoom(houseTable[houseId].uAnimationID).uRoomSoundId;
    if (!roomSoundId)
        return 0;
    return static_cast<int64_t>(std::ceil(pAudioPlayer->getSoundLength(houseSoundId(roomSoundId, type)) * 1000));
}

void GUIWindow_House::houseNPCDialogue() {
    if (houseNpcs[currentHouseNpc].type == HOUSE_TRANSITION) {
        Recti house_window = this->frameRect;
        MapId id = houseNpcs[currentHouseNpc].targetMapID;
        house_window.x = 493;
        house_window.w = 126;
        DrawTitleText(assets->pFontCreate.get(), 0, 2, colorTable.White, pMapTable->pInfos[id].name, 3, house_window);
        house_window.x = SIDE_TEXT_BOX_POS_X;
        house_window.w = SIDE_TEXT_BOX_WIDTH;
        if (pTransitionStrings[std::to_underlying(id)].empty()) { // TODO(captainurist): this is a weird access into pTransitionStrings, investigate & add docs
            auto str = localization->format(LSTR_ENTER_S, pMapTable->pInfos[id].name);
            DrawTitleText(assets->pFontCreate.get(), 0, (212 - assets->pFontCreate->CalcTextHeight(str, house_window.w, 0)) / 2 + 101, colorTable.White, str, 3, house_window);
            return;
        }

        int vertMargin = (212 - assets->pFontCreate->CalcTextHeight(pTransitionStrings[std::to_underlying(id)], house_window.w, 0)) / 2 + 101;
        DrawTitleText(assets->pFontCreate.get(), 0, vertMargin, colorTable.White, pTransitionStrings[std::to_underlying(id)], 3, house_window);
        return;
    }

    NPCData *pNPC = houseNpcs[currentHouseNpc].npc;
    drawNpcHouseNameAndTitle(pNPC);
    drawNpcHouseGreetingMessage(pNPC);
    drawNpcHouseDialogueOptions(pNPC);
    drawNpcHouseDialogueResponse();
}

void GUIWindow_House::drawNpcHouseNameAndTitle(NPCData *npcData) {
    Recti window = this->frameRect;
    window.w -= 10;
    DrawTitleText(assets->pFontCreate.get(), SIDE_TEXT_BOX_POS_X, SIDE_TEXT_BOX_POS_Y, colorTable.EasternBlue, NameAndTitle(npcData), 3, window);
}

void GUIWindow_House::drawNpcHouseGreetingMessage(NPCData *npcData) {
    if (houseNpcs[0].type != HOUSE_PROPRIETOR) {
        if (current_npc_text.length() == 0 && _currentDialogue == DIALOGUE_MAIN) {
            if (npcData->greetingIndex) {
                std::string greetString;
                if (npcData->flags & NPC_GREETED_SECOND) {
                    greetString = pNPCStats->pNPCGreetings[npcData->greetingIndex].pGreeting2;
                } else {
                    greetString = pNPCStats->pNPCGreetings[npcData->greetingIndex].pGreeting1;
                }
                DrawDialoguePanel(greetString);
            }
        }
    }
}

void GUIWindow_House::drawNpcHouseDialogueOptions(NPCData* npcData) const {
    std::vector<std::string> optionsText;

    int buttonLimit = pDialogueWindow->pStartingPosActiveItem + pDialogueWindow->pNumPresenceButton;
    for (int i = pDialogueWindow->pStartingPosActiveItem; i < buttonLimit; ++i) {
        GUIButton *pButton = pDialogueWindow->GetControl(i);
        if (pButton) {
            DialogueId topic = (DialogueId)pButton->msg_param;
            std::string str = npcDialogueOptionString(topic, npcData);
            if (str.empty() && topic >= DIALOGUE_SCRIPTED_LINE_1 && topic <= DIALOGUE_SCRIPTED_LINE_6)
                pButton->msg_param = 0;
            optionsText.push_back(str);
        }
    }

    if (optionsText.size())
        drawOptions(optionsText, colorTable.Sunflower);
}

void GUIWindow_House::drawNpcHouseDialogueResponse() {
    DrawDialoguePanel(current_npc_text);
}

void GUIWindow_House::reinitDialogueWindow() {
    if (pDialogueWindow) {
        // reset dialogue window to default state, so it can be reused for different NPCs dialogues without creating new one
        pDialogueWindow->frameRect = { 0, 0, render->GetPresentDimensions().w, 345 };
        pDialogueWindow->sHint = "";
        pDialogueWindow->receives_keyboard_input = false;
        pDialogueWindow->DeleteButtons();
    } else {
        pDialogueWindow = std::make_unique<GUIWindow>(WINDOW_DIALOGUE, Pointi(0, 0), Sizei(render->GetPresentDimensions().w, 345));
    }

    Recti exitRect = houseExitButtonRect();
    pBtn_ExitCancel = pDialogueWindow->CreateButton(exitRect.topLeft(), exitRect.size(), BUTTON_TYPE_NORMAL, 0, UIMSG_Escape, 0, INPUT_ACTION_INVALID,
        localization->str(LSTR_END_CONVERSATION), {ui_exit_cancel_button_background});
    pDialogueWindow->CreateButton({8, 8}, {450, 320}, BUTTON_TYPE_NORMAL, 0, UIMSG_HouseScreenClick, 0, INPUT_ACTION_INVALID, "");
}

bool GUIWindow_House::checkIfPlayerCanInteract() {
    if (!pParty->hasActiveCharacter()) // to avoid access zeroeleement
        return false;

    // Do nothing if no current conversation exist
    if (!pDialogueWindow)
        return true;

    if (pParty->activeCharacter().CanAct()) {
        pDialogueWindow->pNumPresenceButton = _savedButtonsNum;
        return true;
    } else {
        pDialogueWindow->pNumPresenceButton = 0;
        Recti window = window_SpeakInHouse->frameRect;
        window.x = SIDE_TEXT_BOX_POS_X;
        window.w = SIDE_TEXT_BOX_WIDTH;

        std::string str = localization->format(LSTR_S_IS_IN_NO_CONDITION_TO_S, pParty->activeCharacter().name, localization->str(LSTR_DO_ANYTHING));
        DrawTitleText(assets->pFontArrus.get(), 0, (212 - assets->pFontArrus->CalcTextHeight(str, window.w, 0)) / 2 + 101, ui_house_player_cant_interact_color, str, 3, window);
        return false;
    }
}

// TODO(Nik-RE-dev): maybe need to unify selectColor for all dialogue
void GUIWindow_House::drawOptions(std::vector<std::string> &optionsText, Color selectColor, int topOptionShift, bool denseSpacing) {
    Recti window(SIDE_TEXT_BOX_POS_X, 0, SIDE_TEXT_BOX_WIDTH, render->GetRenderDimensions().h);

    assert(optionsText.size() == pDialogueWindow->pNumPresenceButton);

    int allTextHeight = 0;
    int activeOptions = 0;
    for (int i = 0; i < optionsText.size(); ++i) {
        if (!optionsText[i].empty()) {
            allTextHeight += assets->pFontArrus->CalcTextHeight(optionsText[i], window.w, 0);
            activeOptions++;
        }
    }

    int spacingPadding = engine->resources()->isMm6() ? 0 : 6;
    int spacing = 0;
    int offset = topOptionShift;
    if (!denseSpacing) {
        spacing = (SIDE_TEXT_BOX_BODY_TEXT_HEIGHT - topOptionShift - allTextHeight) / (activeOptions ? activeOptions : 1);
        if (spacing > SIDE_TEXT_BOX_MAX_SPACING)
            spacing = SIDE_TEXT_BOX_MAX_SPACING;
        offset += (SIDE_TEXT_BOX_BODY_TEXT_HEIGHT - topOptionShift - spacing * activeOptions - allTextHeight) / 2 - spacing / 2 + SIDE_TEXT_BOX_BODY_TEXT_OFFSET;
    }

    for (int i = 0; i < pDialogueWindow->pNumPresenceButton; ++i) {
        int buttonIndex = i + pDialogueWindow->pStartingPosActiveItem;
        GUIButton *button = pDialogueWindow->GetControl(buttonIndex);

        if (!optionsText[i].empty()) {
            Color textColor = (pDialogueWindow->pCurrentPosActiveItem == buttonIndex) ? selectColor : colorTable.White;
            int textHeight = assets->pFontArrus->CalcTextHeight(optionsText[i], window.w, 0);
            button->rect.x = window.x;
            button->rect.w = window.w;
            button->rect.y = spacing + offset;
            button->rect.h = textHeight + 6;
            button->label = optionsText[i];
            if (denseSpacing) {
                offset += assets->pFontArrus->GetHeight() - 3 + textHeight;
            } else {
                offset = button->rect.y + textHeight - 1 + spacingPadding;
            }
            DrawTitleText(assets->pFontArrus.get(), 0, button->rect.y, textColor, optionsText[i], 3, window);
        } else if (button) {
            button->rect.y = 0;
            button->rect.h = 0;
            button->label.clear();
        }
    }
}

/**
 * Draws the members of the Council of MM6 over the video, each with their vote.
 */
static void drawCouncilMm6() {
    struct Councillor {
        AwardId award; // For the quest that wins the vote.
        std::string_view picture;
        Pointi position;
    };
    static constexpr std::array<Councillor, 5> councillors = {{
        {static_cast<AwardId>(4), "npc539", {9, 176}},
        {static_cast<AwardId>(6), "npc540", {98, 184}},
        {static_cast<AwardId>(5), "npc541", {164, 177}},
        {static_cast<AwardId>(7), "npc542", {225, 183}},
        {static_cast<AwardId>(3), "npc543", {300, 168}}
    }};

    for (const auto &[award, picture, position] : councillors) {
        bool isWon = std::ranges::any_of(pParty->pCharacters, [&](const Character &character) { return bool(character._achievedAwardsBits[award]); });
        render->DrawQuad2D(assets->getIcon(fmt::format("{}{}", picture, isWon ? "u" : "d")), position);
    }
    if (!pParty->_questBits[QBIT_MM6_TRAITOR_EXPOSED])
        render->DrawQuad2D(assets->getIcon("npc544d"), {373, 183});
}

void GUIWindow_House::drawMm6House() {
    if (current_screen_type == SCREEN_SHOP_INVENTORY)
        return;

    if (houseId() == HOUSE_COUNCIL_MM6 && sceneNextHouseMm6 == HOUSE_INVALID && pMediaPlayer->IsMoviePlaying())
        drawCouncilMm6();

    render->DrawQuad2D(_dialogueBackground, {481, 0});

    if (currentHouseNpc != -1 && houseNpcs[currentHouseNpc].type == HOUSE_TRANSITION) {
        render->DrawQuad2D(assets->getIcon("buttyes1"), {486, 313});
        render->DrawQuad2D(ui_exit_cancel_button_background, {566, 313});
        render->DrawQuad2D(houseNpcs[currentHouseNpc].icon, housePortraitPosition(1, 0));
        houseNPCDialogue();
        return;
    }
    render->DrawQuad2D(ui_exit_cancel_button_background, houseExitButtonRect().topLeft());

    Recti window = this->frameRect;
    window.w -= 10;
    DrawTitleText(assets->pFontCreate.get(), 490, 2, colorTable.White, houseTable[houseId()].name, 3, window);

    int count = currentHouseNpc == -1 ? houseNpcs.size() : 1;
    for (int i = 0; i < count; ++i) {
        const HouseNpcDesc &npc = houseNpcs[currentHouseNpc == -1 ? i : currentHouseNpc];
        render->DrawQuad2D(npc.icon, housePortraitPosition(count, i));
        if (count >= 4)
            continue; // No space for names.

        std::string title = npc.type == HOUSE_NPC ? NameAndTitle(npc.npc) :
            npc.type == HOUSE_TRANSITION ? pMapTable->pInfos[npc.targetMapID].name :
            currentHouseNpc == -1 ? houseTable[houseId()].pProprieterTitle : NameAndTitle(houseTable[houseId()].pProprieterName, houseTable[houseId()].pProprieterTitle);
        DrawTitleText(assets->pFontCreate.get(), 483, 108 + 94 * i, colorTable.EasternBlue, title, 3, window);
    }

    if (currentHouseNpc == -1) {
        if (!current_npc_text.empty())
            DrawDialoguePanel(current_npc_text);
        return;
    }
    if (houseNpcs[currentHouseNpc].type == HOUSE_PROPRIETOR) {
        houseSpecificDialogue();
    } else if (checkIfPlayerCanInteract()) {
        drawMm6DialogueOptions(houseNpcs[currentHouseNpc].npc);
        DrawDialoguePanel(current_npc_text);
    }
}

void GUIWindow_House::houseDialogManager() {
    assert(window_SpeakInHouse != nullptr);

    if (engine->resources()->isMm6()) {
        drawMm6House();
        return;
    }

    Recti pWindow = this->frameRect;
    pWindow.w -= 18;
    render->DrawQuad2D(_dialogueBackground, {477, 0});
    render->DrawQuad2D(game_ui_right_panel_frame, {468, 0});

    if (currentHouseNpc == -1 || houseNpcs[currentHouseNpc].type != HOUSE_TRANSITION) {
        // Draw house title
        if (!houseTable[houseId()].name.empty()) {
            if (current_screen_type != SCREEN_SHOP_INVENTORY) {
                int yPos = 2 * assets->pFontCreate->GetHeight() - 6 - assets->pFontCreate->CalcTextHeight(houseTable[houseId()].name, 130, 0);
                if (yPos < 0)
                    yPos = 0;
                DrawTitleText(assets->pFontCreate.get(), 0x1EAu, yPos / 2 + 4, colorTable.White, houseTable[houseId()].name, 3, pWindow);
            }
        }
    }

    pWindow.w += 8;
    if (currentHouseNpc == -1) {
        // Either house have no residents or current screen is for selecting resident to begin dialogue
        render->DrawQuad2D(ui_exit_cancel_button_background, {471, 445});

        if (buildingType() == HOUSE_TYPE_JAIL) {
            houseSpecificDialogue();
            return;
        }
        DrawDialoguePanel(current_npc_text);

        for (int i = 0; i < houseNpcs.size(); ++i) {
            int portraitX = pNPCPortraits_x[houseNpcs.size() - 1][i];
            int portraitY = pNPCPortraits_y[houseNpcs.size() - 1][i];
            render->DrawQuad2D(game_ui_evtnpc, {portraitX - 4, portraitY - 4});
            render->DrawQuad2D(houseNpcs[i].icon, {portraitX, portraitY});
            if (houseNpcs.size() < 4) {
                std::string pTitleText = "";
                int yPos = 0;
                switch (houseNpcs[i].type) {
                  case HOUSE_TRANSITION:
                    pTitleText = pMapTable->pInfos[houseNpcs[i].targetMapID].name;
                    yPos = 94 * i + SIDE_TEXT_BOX_POS_Y;
                    break;
                  case HOUSE_PROPRIETOR:
                    pTitleText = houseTable[houseId()].pProprieterTitle;
                    yPos = SIDE_TEXT_BOX_POS_Y;
                    break;
                  case HOUSE_NPC:
                    pTitleText = houseNpcs[i].npc->name;
                    yPos = pNPCPortraits_y[houseNpcs.size() - 1][i] + houseNpcs[i].icon->height() + 2;
                    break;
                }
                DrawTitleText(assets->pFontCreate.get(), SIDE_TEXT_BOX_POS_X, yPos, colorTable.EasternBlue, pTitleText, 3, pWindow);
            }
        }
        return;
    }

    render->DrawQuad2D(game_ui_evtnpc, {pNPCPortraits_x[0][0] - 4, pNPCPortraits_y[0][0] - 4});
    render->DrawQuad2D(houseNpcs[currentHouseNpc].icon, {pNPCPortraits_x[0][0], pNPCPortraits_y[0][0]});
    if (current_screen_type == SCREEN_SHOP_INVENTORY) {
        CharacterUI_InventoryTab_Draw(&pParty->activeCharacter(), true);
        render->DrawQuad2D(ui_exit_cancel_button_background, {471, 445});
        return;
    }
    if (currentHouseNpc || houseNpcs[0].type != HOUSE_PROPRIETOR) {
        // Dialogue with NPC in house
        houseNPCDialogue();
    } else {
        std::string nameAndTitle = NameAndTitle(houseTable[houseId()].pProprieterName, houseTable[houseId()].pProprieterTitle);
        DrawTitleText(assets->pFontCreate.get(), SIDE_TEXT_BOX_POS_X, SIDE_TEXT_BOX_POS_Y, colorTable.EasternBlue, nameAndTitle, 3, pWindow);
        houseSpecificDialogue();
    }
    if (currentHouseNpc != -1 && houseNpcs[currentHouseNpc].type == HOUSE_TRANSITION) {
        render->DrawQuad2D(dialogue_ui_x_x_u, {556, 451});
        render->DrawQuad2D(dialogue_ui_x_ok_u, {476, 451});
    } else {
        render->DrawQuad2D(ui_exit_cancel_button_background, {471, 445});
    }
}

void GUIWindow_House::initializeProprietorDialogue() {
    if (!pDialogueWindow)
        return;

    std::vector<DialogueId> optionList = listDialogueOptions();

    for (int i = 0; i < optionList.size(); i++)
        pDialogueWindow->CreateButton(fmt::format("HouseDialogue_Option{}", i), {480, 146 + 30 * i}, {140, 30}, BUTTON_TYPE_NORMAL, 0,
                                      UIMSG_SelectProprietorDialogueOption, std::to_underlying(optionList[i]), INPUT_ACTION_INVALID, "");
    pDialogueWindow->setKeyboardControlGroup(optionList.size(), false, 0, 2);
    _savedButtonsNum = pDialogueWindow->pNumPresenceButton;
}

void GUIWindow_House::initializeNPCDialogue(int npc) {
    if (!pDialogueWindow)
        return;

    NPCData *npcData = houseNpcs[npc].npc;
    if (engine->resources()->isMm6()) {
        resetMm6Conversation();
        if (npcData->field_24 && !npcData->newsTopic)
            npcData->newsTopic = pNPCStats->randomNewsMm6(engine->_mm6MapId);
        initializeNPCDialogueButtons(mm6DialogueOptions(npcData, false));
        return;
    }
    initializeNPCDialogueButtons(prepareScriptedNPCDialogueTopics(npcData));
}

void GUIWindow_House::initializeNPCDialogueButtons(std::vector<DialogueId> optionList) {
    for (int i = 0; i < optionList.size(); i++)
        pDialogueWindow->CreateButton(fmt::format("HouseNpcDialogue_Option{}", i), {480, 160 + 30 * i}, {140, 30}, BUTTON_TYPE_NORMAL, 0,
                                      UIMSG_SelectHouseNPCDialogueOption, std::to_underlying(optionList[i]), INPUT_ACTION_INVALID, "");
    pDialogueWindow->setKeyboardControlGroup(optionList.size(), false, 0, 2);
    _savedButtonsNum = pDialogueWindow->pNumPresenceButton;
}

void GUIWindow_House::learnSkillsDialogue(Color selectColor) {
    if (!checkIfPlayerCanInteract())
        return;

    bool haveLearnableSkills = false;
    int optionsOffset = 18;
    std::vector<std::string> optionsText;
    int cost = PriceCalculator::skillLearningCostForPlayer(&pParty->activeCharacter(), houseTable[houseId()]);
    int buttonsLimit = pDialogueWindow->pStartingPosActiveItem + pDialogueWindow->pNumPresenceButton;
    for (int i = pDialogueWindow->pStartingPosActiveItem; i < buttonsLimit; i++) {
        Skill skill = GetLearningDialogueSkill((DialogueId)pDialogueWindow->GetControl(i)->msg_param);
        if (skillMaxMasteryPerClass[pParty->activeCharacter().classType][skill] != MASTERY_NONE &&
            !pParty->activeCharacter().pActiveSkills[skill]) {
            optionsText.push_back(localization->skillName(skill));
            haveLearnableSkills = true;
        } else {
            optionsText.push_back("");
        }
    }

    Recti dialogue = this->frameRect;
    dialogue.x = SIDE_TEXT_BOX_POS_X;
    dialogue.w = SIDE_TEXT_BOX_WIDTH;

    if (!haveLearnableSkills) {
        Character &player = pParty->activeCharacter();
        std::string str = localization->format(LSTR_SEEK_KNOWLEDGE_ELSEWHERE_S_THE_S, player.name, localization->className(player.classType));
        str = str + "\n \n" + localization->str(LSTR_I_CAN_OFFER_YOU_NOTHING_FURTHER);

        int text_height = assets->pFontArrus->CalcTextHeight(str, dialogue.w, 0);
        DrawTitleText(assets->pFontArrus.get(), 0, (SIDE_TEXT_BOX_BODY_TEXT_HEIGHT - text_height) / 2 + SIDE_TEXT_BOX_BODY_TEXT_OFFSET, colorTable.PaleCanary, str, 3, dialogue);
    } else {
        std::string skill_price_label = localization->format(LSTR_SKILL_COST_LU, cost);
        DrawTitleText(assets->pFontArrus.get(), 0, 146, colorTable.White, skill_price_label, 3, dialogue);
        if (engine->resources()->isMm6()) // The price takes two lines in Russian.
            optionsOffset = 146 + assets->pFontArrus->CalcTextHeight(skill_price_label, dialogue.w, 0) - SIDE_TEXT_BOX_BODY_TEXT_OFFSET;
    }

    drawOptions(optionsText, selectColor, optionsOffset);
}

void GUIWindow_House::learnSelectedSkill(Skill skill) {
    int pPrice = PriceCalculator::skillLearningCostForPlayer(&pParty->activeCharacter(), houseTable[houseId()]);
    if (skillMaxMasteryPerClass[pParty->activeCharacter().classType][skill] != MASTERY_NONE) {
        if (!pParty->activeCharacter().pActiveSkills[skill]) {
            if (pParty->GetGold() < pPrice) {
                engine->_statusBar->setEvent(LSTR_YOU_DONT_HAVE_ENOUGH_GOLD);
                if (buildingType() == HOUSE_TYPE_TRAINING_GROUND) {
                    playHouseSound(houseId(), HOUSE_SOUND_TRAINING_NOT_ENOUGH_GOLD);
                } else if (buildingType() == HOUSE_TYPE_TAVERN) {
                    playHouseSound(houseId(), HOUSE_SOUND_TAVERN_NOT_ENOUGH_GOLD);
                } else {
                    playHouseSound(houseId(), HOUSE_SOUND_GENERAL_NOT_ENOUGH_GOLD);
                }
            } else {
                pParty->TakeGold(pPrice);
                _transactionPerformed = true;
                pParty->activeCharacter().pActiveSkills[skill] = CombinedSkillValue::novice();
                pParty->activeCharacter().playReaction(SPEECH_SKILL_LEARNED);
            }
        }
    }
}

GUIWindow_House::GUIWindow_House(HouseId houseId) : GUIWindow(WINDOW_HOUSE_INTERIOR, {0, 0}, render->GetRenderDimensions()), _houseId(houseId) {
    gameTimer->setPaused(true); // pause timer so not attacked

    current_screen_type = SCREEN_HOUSE;
    Recti exitRect = houseExitButtonRect();
    pBtn_ExitCancel = CreateButton(exitRect.topLeft(), exitRect.size(), BUTTON_TYPE_NORMAL, 0, UIMSG_Escape, 0, INPUT_ACTION_INVALID,
                                   localization->str(LSTR_EXIT_BUILDING), {ui_exit_cancel_button_background});

    if (engine->resources()->isMm6()) {
        _dialogueBackground = assets->getIcon(fmt::format("evpan{:03}", houseRoom(houseTable[houseId].uAnimationID).field_4));
    } else {
        _dialogueBackground = dialogueBackground(pParty->alignment);
    }
    if (buildingType() >= HOUSE_TYPE_WEAPON_SHOP && buildingType() <= HOUSE_TYPE_MIRRORED_PATH_GUILD)
        _shopBackground = assets->getIcon(shopBackgroundNames[buildingType()]);

    for (int i = 0; i < houseNpcs.size(); ++i) {
        Pointi pos = housePortraitPosition(houseNpcs.size(), i);
        houseNpcs[i].button = CreateButton(fmt::format("House_Npc{}", i), pos, {63, 73}, BUTTON_TYPE_NORMAL, 0,
                                           UIMSG_ClickHouseNPCPortrait, i, INPUT_ACTION_INVALID, houseNpcs[i].label);
    }

    CreateCharacterButtons();
}

void GUIWindow_House::Update() {
    if (!window_SpeakInHouse)
        return;
    houseDialogManager();
    if (engine->resources()->isMm6() || !isShop(houseId()))
        return;
    if (pParty->PartyTimes.shopBanTimes[houseId()] <= pParty->GetPlayingTime()) {
        pParty->PartyTimes.shopBanTimes[houseId()] = Time();
        return;
    }
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0); // banned from shop so leaving
}

GUIWindow_House::~GUIWindow_House() {
    keyboardInputHandler->EndTextInput(this); // Banks and town halls ask for a gold amount.

    houseNpcs.clear();

    if (engine->config->settings.FlipOnExit.value()) {
        pParty->_viewYaw = (TrigLUT.uIntegerDoublePi - 1) & (TrigLUT.uIntegerPi + pParty->_viewYaw);
        pCamera3D->_viewYaw = pParty->_viewYaw;
    }
}

void GUIWindow_House::houseDialogueOptionSelected(DialogueId option) {
    _currentDialogue = option;
}

void GUIWindow_House::houseSpecificDialogue() {
    // Nothing
}

std::vector<DialogueId> GUIWindow_House::listDialogueOptions() {
    return {};
}

void GUIWindow_House::updateDialogueOnEscape() {
    if (_currentDialogue == DIALOGUE_MAIN) {
        _currentDialogue = DIALOGUE_NULL;
        return;
    }
    _currentDialogue = DIALOGUE_MAIN;
}

void GUIWindow_House::houseScreenClick() {
    // Nothing to do by default
}

void GUIWindow_House::playHouseGoodbyeSpeech() {
    // No speech by default
}
