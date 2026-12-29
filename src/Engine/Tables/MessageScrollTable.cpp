#include "MessageScrollTable.h"

#include <array>
#include <string>
#include <unordered_map>

#include "Library/Serialization/Serialization.h"

#include "Utility/Memory/Blob.h"
#include "Utility/String/Split.h"
#include "Utility/String/Transformations.h"

std::unordered_map<ItemId, std::string> pMessageScrolls;

void initializeMessageScrolls(const Blob &scrolls) {
    // scroll.txt table structure: item index | message text (localized) | scroll title (localized, not used) | (empty).
    for (std::string_view line : split(scrolls.str()).by("\r\n").drop(1).skip("")) {
        std::array<std::string_view, 2> tokens = split(line).by('\t');
        if (tokens[0].empty())
            continue; // Skip tab-only trailing lines.

        ItemId i = static_cast<ItemId>(fromString<int>(tokens[0]));
        pMessageScrolls[i] = unquote(tokens[1]);
    }
}
