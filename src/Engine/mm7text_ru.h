#pragma once

#include <string>
#include <string_view>

#include "Engine/Objects/CharacterEnums.h"

/**
 * Reimplementation of `_sprintfex` from `mm7text.dll` that shipped with the Russian (Buka) localization of MM7.
 * Expands the `^`-tokens that Buka format strings pick Russian word forms with:
 * - `^I[<number>]` prints the number and remembers it for `^L`.
 * - `^L[a;b;c]` / `^L<n>[a;b;c]` picks a plural form by the n-th remembered number: `5 д^L[ень;ня;ней]` => `5 дней`.
 * - `^P<c>[<name>]` prints a name and remembers its gender for `^R`. `<c>` is a grammatical case letter
 *   (`IRDVTP`), only honored for a few special names and for what `loadDeclensions` knows.
 * - `^R[m;f;n]` picks an ending by the last `^P` gender: `^Pi[Анна] учитель^R[;ница;]` => `Анна учительница`.
 * Malformed tokens are copied through verbatim.
 *
 * @param str                           Formatted string, Windows-1251 encoded like all Buka in-game strings.
 * @param gender                        Gender for `^R` until there is a `^P`, as an index of its forms.
 * @return                              String with all valid `^`-tokens expanded, Windows-1251 encoded.
 */
[[nodiscard]] std::string sprintfex(std::string_view str, int gender = 0);

/**
 * Loads how names are declined, `sprintfex` uses it from then on.
 *
 * @param table                         Contents of `mm6text.cas` from the Russian release of MM6, or an empty string to
 *                                      forget them.
 */
void loadDeclensions(std::string_view table);

/**
 * Some monsters of MM6 have a name of their own, and the Russian release has these names in English in its maps.
 *
 * @param name                          Name from a map of MM6.
 * @return                              Its name in the Russian release, Windows-1251 encoded. `name` if there is none, or
 *                                      if no declensions are loaded.
 */
[[nodiscard]] std::string russianMonsterName(std::string_view name);

/**
 * @param condition                     Condition of a character in MM6.
 * @return                              What it does and what helps against it in Russian, Windows-1251 encoded. An empty
 *                                      string if no declensions are loaded.
 */
[[nodiscard]] std::string russianConditionDescription(Condition condition);
