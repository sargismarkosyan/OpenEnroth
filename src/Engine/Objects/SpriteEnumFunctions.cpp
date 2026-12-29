#include "SpriteEnumFunctions.h"

#include <utility>

#include "Engine/Engine.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Spells/SpellEnumFunctions.h"
#include "Engine/Spells/Spells.h"

SpriteId spriteForMm6Object(int id) {
    static constexpr SpriteId projectiles[] = {
        SPRITE_PROJECTILE_ARROW, SPRITE_PROJECTILE_FLAMING_ARROW, SPRITE_PROJECTILE_FIRE_BOLT, SPRITE_PROJECTILE_AIR_BOLT,
        SPRITE_PROJECTILE_WATER_BOLT, SPRITE_PROJECTILE_BODY_BOLT, SPRITE_PROJECTILE_SPIRIT_BOLT, SPRITE_PROJECTILE_MIND_BOLT,
        SPRITE_PROJECTILE_EARTH_BOLT, SPRITE_PROJECTILE_BLASTER
    };

    if (id >= 500 && id < 600)
        return static_cast<SpriteId>(std::to_underlying(projectiles[(id - 500) / 10]) + id % 10);
    if (id < 1000 || id >= 10000)
        return static_cast<SpriteId>(id);
    if (id == 1110)
        return SPRITE_SPELL_FIRE_INCINERATE_IMPACT;

    SpellId spell = static_cast<SpellId>((id / 1000 - 1) * 11 + id % 1000 / 10 + 1);
    SpellId mm7Spell = mm7SpellForMm6(spell);
    if (mm7Spell == SPELL_NONE)
        return static_cast<SpriteId>(id + 5);

    int school = std::to_underlying(magicSchoolForSpell(mm7Spell));
    return static_cast<SpriteId>((school + 1) * 1000 + spellIndexInMagicSchool(mm7Spell) * 10 + id % 10);
}

SpriteId spriteForSpell(SpellId spell, int step) {
    if (!engine->resources()->isMm6() || !isRegularSpell(spell))
        return static_cast<SpriteId>(std::to_underlying(SpellSpriteMapping[spell]) + step);

    if (spell == SPELL_MM6_INCINERATE && step == 1)
        step = 10;
    if (spell == SPELL_MM6_PRISMATIC_LIGHT)
        spell = SPELL_MM6_HOUR_OF_POWER; // Has the only explosion in this school that no other spell uses.

    int school = std::to_underlying(magicSchoolForSpell(spell));
    return spriteForMm6Object((school + 1) * 1000 + spellIndexInMagicSchool(spell) * 10 + step);
}
