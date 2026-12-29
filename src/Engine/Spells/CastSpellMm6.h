#pragma once

#include <optional>

#include "Engine/LocalizationEnums.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/CharacterEnums.h"
#include "Engine/Pid.h"

#include "Core/Time/Duration.h"

#include "CastSpellInfo.h"

struct SpellCastMm6 {
    CastSpellInfo *info = nullptr;
    int level = 0;
    Mastery mastery = MASTERY_NONE;
    Pid target; // Monster the spell is aimed at, or an empty pid.
    AIDirection direction; // Direction to the target, or where the party looks.
    Duration recovery; // Some spells change it.
    int mana = 0; // Mana the spell costs. Spells that open a window set it to 0, the window takes the mana.
    bool spendsManaOnFailure = false; // Set when the cast itself worked, but its effect didn't.
};

/**
 * Casts one of MM6's regular spells.
 *
 * @param cast                          Spell to cast.
 * @return                              What to tell the player if the spell failed, `std::nullopt` if it worked.
 */
std::optional<LstrId> castSpellMm6(SpellCastMm6 *cast);

/**
 * Casts a spell for a map script, for example from a trap.
 *
 * @param spell                         MM6 id of the spell. Spells that scripts can't cast do nothing.
 * @param mastery                       Mastery of the spell.
 * @param level                         Skill level of the spell.
 * @param from                          Where the spell starts.
 * @param to                            Where it flies, or a zero vector for the party.
 */
void castScriptSpellMm6(SpellId spell, Mastery mastery, int level, Vec3f from, Vec3f to);

/**
 * @param spell                         MM6 id of a regular spell.
 * @param mastery                       Mastery of the caster.
 * @param aimsItself                    Whether the spell finds its own monster, as it does with wands and the quick
 *                                      spell key.
 * @return                              Flags for the target that the player has to pick, empty if there's none.
 */
SpellCastFlags spellTargetFlagsMm6(SpellId spell, Mastery mastery, bool aimsItself);
