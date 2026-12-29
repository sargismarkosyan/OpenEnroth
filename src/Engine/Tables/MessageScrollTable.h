#pragma once

#include <string>
#include <unordered_map>

#include "Engine/Objects/ItemEnums.h"

class Blob;

/**
 * @offset 0x4764C2
 */
void initializeMessageScrolls(const Blob &scrolls);

extern std::unordered_map<ItemId, std::string> pMessageScrolls;
