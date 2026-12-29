#pragma once

#include <cassert>
#include <utility>

#include "Engine/Spells/SpellEnums.h"

#include "SpriteEnums.h"

inline SpriteId impactSprite(SpriteId projectile) {
    assert(std::to_underlying(projectile) % 5 == 0);
    return static_cast<SpriteId>(std::to_underlying(projectile) + 1);
}

/**
 * @param id                            Id of an object in MM6's `dobjlist.bin`.
 * @return                              Our id for the same object. Projectiles of spells that only MM6 has get ids that
 *                                      end with 5, and with 6 for the impact.
 */
SpriteId spriteForMm6Object(int id);

/**
 * @param spell                         Id of a spell in the current game, regular or not.
 * @param step                          0 for the spell in flight, 1 for its impact.
 * @return                              Sprite for the spell, might be missing in the object table.
 */
SpriteId spriteForSpell(SpellId spell, int step = 0);

/**
 * @param sprite                        Sprite id to check.
 * @return                              Whether `sprite` is a sprite for a monster projectile attack. Note that monsters
 *                                      can also attack with spells, and this function only checks for non-spell
 *                                      projectile attacks.
 * @see spriteForMonsterProjectile
 */
inline bool isMonsterProjectileSprite(SpriteId sprite) {
    switch (sprite) {
    case SPRITE_PROJECTILE_ARROW:
    case SPRITE_PROJECTILE_FLAMING_ARROW:
    case SPRITE_PROJECTILE_FIRE_BOLT:
    case SPRITE_PROJECTILE_AIR_BOLT:
    case SPRITE_PROJECTILE_WATER_BOLT:
    case SPRITE_PROJECTILE_EARTH_BOLT:
    case SPRITE_PROJECTILE_SPIRIT_BOLT:
    case SPRITE_PROJECTILE_MIND_BOLT:
    case SPRITE_PROJECTILE_BODY_BOLT:
    case SPRITE_PROJECTILE_LIGHT_BOLT:
    case SPRITE_PROJECTILE_DARK_BOLT:
    case SPRITE_PROJECTILE_BLASTER:
        return true;
    default:
        return false;
    }
}
