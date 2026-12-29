#pragma once

#include <string_view>

#include "Engine/Data/MapData.h"
#include "Engine/MapEnums.h"

#include "Utility/IndexedArray.h"

class Blob;
struct MonsterTable;

struct MapTable {
    /**
     * @param mapStats                  Contents of `mapstats.txt`.
     * @param monsterTable              Table to look up the monsters of map encounters in.
     * @param isMm6                     Whether it's the MM6 table, which has other columns.
     */
    void Initialize(const Blob &mapStats, const MonsterTable &monsterTable, bool isMm6 = false);
    MapId GetMapInfo(std::string_view fileName);
    IndexedArray<MapData, MAP_FIRST, MAP_LAST> pInfos;
};

extern MapTable *pMapTable;
