#include "AutonoteTable.h"

#include <array>
#include <map>
#include <optional>
#include <string>

#include "Library/Serialization/Serialization.h"

#include "Utility/MapAccess.h"
#include "Utility/Memory/Blob.h"
#include "Utility/String/Ascii.h"
#include "Utility/String/Split.h"
#include "Utility/String/Transformations.h"

// Expanded from 196 to 300 to accommodate empty entries in autonote.txt.
std::array<AutonoteData, 300> pAutonoteTxt;

/**
 * @param index                         Index of an MM6 note.
 * @return                              Its type, or nothing if the notes book never shows it. MM6 has the types in code.
 */
static std::optional<AutonoteType> mm6AutonoteType(int index) {
    if (index >= 54 && index <= 78)
        return AUTONOTE_POTION_RECIPE;
    if (index >= 79 && index <= 93)
        return AUTONOTE_OBELISK;
    if (index >= 108 && index <= 116)
        return AUTONOTE_SEER;
    if (index >= 97)
        return AUTONOTE_MISC;
    if ((index >= 4 && index <= 8) || index == 10 || index == 15 || index == 16)
        return std::nullopt;
    return AUTONOTE_STAT_HINT;
}

void initializeAutonotes(const Blob &autonotes, bool isMm6) {
    // autonote.txt table structure: index | text (localized) | type (not localized).
    static const std::map<std::string, AutonoteType, ascii::NoCaseLess> autonoteTypeMap = {
        {"potion", AUTONOTE_POTION_RECIPE},
        {"stat", AUTONOTE_STAT_HINT},
        {"seer", AUTONOTE_SEER},
        {"obelisk", AUTONOTE_OBELISK},
        {"teacher", AUTONOTE_TEACHER},
        {"misc", AUTONOTE_MISC}
    };

    for (std::string_view line : split(autonotes.str()).by("\r\n").drop(1).skip("")) {
        std::array<std::string_view, 3> tokens = split(line).by('\t'); // Truncated lines with just the index exist, tail defaults to "".
        int i = fromString<int>(tokens[0]);
        // TODO(captainurist): We have "0" in autonote texts, and it gets shown. Find out what it was supposed to be.
        pAutonoteTxt[i].pText = tokens[1] == "0" ? "" : unquote(tokens[1]);
        pAutonoteTxt[i].eType = valueOr(autonoteTypeMap, tokens[2], AUTONOTE_MISC);
        if (isMm6) {
            if (std::optional<AutonoteType> type = mm6AutonoteType(i)) {
                pAutonoteTxt[i].eType = *type;
            } else {
                pAutonoteTxt[i].pText.clear();
            }
        }
    }
}
