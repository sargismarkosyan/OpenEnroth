#include "AwardTable.h"

#include <algorithm>
#include <array>
#include <string>
#include <utility>

#include "Library/Serialization/Serialization.h"

#include "Utility/Memory/Blob.h"
#include "Utility/String/Split.h"
#include "Utility/String/Transformations.h"

IndexedArray<AwardData, AWARD_FIRST, AWARD_LAST> pAwards;

/**
 * @param award                         Award of MM6.
 * @return                              Priority, which is also the color. MM6 has them in code.
 */
static int mm6AwardPriority(int award) {
    static constexpr std::array<int, 5> firstAwards = {8, 32, 37, 64, 81}; // Of priorities 1 to 5.
    return std::ranges::count_if(firstAwards, [&] (int first) { return award >= first; });
}

void initializeAwards(const Blob &awards, bool isMm6) {
    // awards.txt table structure: index | text (localized) | priority, or notes in MM6.
    for (std::string_view line : split(awards.str()).by("\r\n").drop(1).skip("")) {
        std::array<std::string_view, 3> chunks = split(line).by('\t');
        if (chunks[isMm6 ? 1 : 2].empty())
            continue; // Truncated lines with just the index exist in the file.

        AwardId awardId = static_cast<AwardId>(fromString<int>(chunks[0]));
        pAwards[awardId].pText = unquote(chunks[1]);
        pAwards[awardId].uPriority = isMm6 ? mm6AwardPriority(std::to_underlying(awardId)) : fromString<int>(chunks[2]);
    }
}
