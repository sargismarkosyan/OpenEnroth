#pragma once

#include "Utility/IndexedArray.h"

#include "Engine/Data/HouseData.h"

class Blob;

/**
 * @param houses                        Contents of `2devents.txt`.
 * @param isMm6                         Whether the table is in the MM6 format.
 */
void initializeHouses(const Blob &houses, bool isMm6 = false);

extern IndexedArray<HouseData, HOUSE_FIRST, HOUSE_LAST_MM6> houseTable;
