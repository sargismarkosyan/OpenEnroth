#include "CastSpellMm6.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

#include "Engine/Engine.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/Camera.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/Localization.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Objects/ItemEnumFunctions.h"
#include "Engine/Objects/MonsterEnumFunctions.h"
#include "Engine/Objects/SpriteEnumFunctions.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Random/Random.h"
#include "Engine/SpellFxRenderer.h"
#include "Engine/Spells/SpellEnumFunctions.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/Timer.h"

#include "GUI/GUIMessageQueue.h"
#include "GUI/UI/UIStatusBar.h"

#include "Media/Audio/AudioPlayer.h"

#include "Utility/Math/TrigLut.h"
#include "Utility/String/Ascii.h"
#include "Utility/String/Format.h"

static SpellFxRenderer *spellFxRenderer = EngineIocContainer::ResolveSpellFxRenderer();

static constexpr int MASS_SPELL_DEPTH = 4096;

/**
 * @param mastery                       Mastery of the caster.
 * @param normal                        Value for the normal level.
 * @param expert                        Value for experts.
 * @param master                        Value for masters.
 * @return                              The value that fits `mastery`.
 */
template<class T>
static T pick(Mastery mastery, T normal, T expert, T master) {
    return mastery <= MASTERY_NOVICE ? normal : mastery == MASTERY_EXPERT ? expert : master;
}

static SpriteObject makeSprite(const SpellCastMm6 &cast, SpriteId spriteId) {
    SpriteObject result;
    result.spriteId = spriteId;
    result.uObjectDescID = pObjectTable->ObjectIDByItemID(spriteId);
    result.containing_item.Reset();
    result.uSpellID = cast.info->uSpellID;
    result.spell_level = cast.level;
    result.spell_skill = cast.mastery;
    result.spell_caster_pid = Pid(OBJECT_Character, cast.info->casterCharacterIndex);
    return result;
}

/**
 * Shoots the spell from the caster's place in the party.
 *
 * @param cast                          Spell to cast.
 * @param count                         Number of projectiles, more than one spread over 60 degrees.
 */
static void shoot(const SpellCastMm6 &cast, int count = 1) {
    int spread = TrigLUT.uIntegerPi / 3;
    for (int i = 0; i < count; i++) {
        SpriteObject sprite = makeSprite(cast, spriteForSpell(cast.info->uSpellID));
        sprite.vPosition = pParty->pos + Vec3f(0, 0, pParty->height / 3);
        sprite.uSectorID = pIndoor->GetSector(sprite.vPosition);
        sprite.spell_target_pid = cast.target;
        sprite.field_60_distance_related_prolly_lod = cast.direction.uDistance;
        sprite.uFacing = cast.direction.uYawAngle;
        if (cast.info->uSpellID == SPELL_MM6_LIGHTNING_BOLT)
            sprite.uAttributes |= SPRITE_SKIP_A_FRAME;
        if (pParty->bTurnBasedModeOn)
            sprite.uAttributes |= SPRITE_HALT_TURN_BASED;
        if (cast.info->uSpellID == SPELL_MM6_SPARKS)
            sprite.timeSinceCreated = Duration::randomRealtimeMilliseconds(grng, 500);

        int yaw = cast.direction.uYawAngle + (count > 1 ? spread * i / (count - 1) - spread / 2 : 0);
        int pitch = cast.direction.uPitchAngle;
        if (cast.info->uSpellID == SPELL_MM6_DEATH_BLOSSOM)
            pitch = TrigLUT.uIntegerHalfPi / 2;
        sprite.Create(yaw, pitch, pObjectTable->pObjects[sprite.uObjectDescID].uSpeed, cast.info->casterCharacterIndex + 1);
    }
}

/**
 * Drops objects of the spell from the sky around the target.
 *
 * @param cast                          Spell to cast.
 * @param count                         Number of objects.
 */
static void rain(const SpellCastMm6 &cast, int count) {
    Vec3f center = pParty->pos + Vec3f(2048 * pCamera3D->_yawRotationCosine, 2048 * pCamera3D->_yawRotationSine, 0);
    if (cast.target.type() == OBJECT_Actor)
        center = pActors[cast.target.id()].pos;

    int x = 0, y = 0;
    for (int i = 0; i < count; i++) {
        int height = grng->random(1000);
        int pitch = TrigLUT.atan2(std::sqrt(x * x + y * y), height - 2500);
        int yaw = TrigLUT.atan2(x, y);

        SpriteObject sprite = makeSprite(cast, spriteForSpell(cast.info->uSpellID));
        sprite.vPosition = center + Vec3f(0, 0, height + 2500);
        sprite.spell_target_pid = cast.target;
        sprite.uFacing = yaw;
        if (pParty->bTurnBasedModeOn)
            sprite.uAttributes |= SPRITE_HALT_TURN_BASED;
        sprite.Create(yaw, pitch, pObjectTable->pObjects[sprite.uObjectDescID].uSpeed, 0);

        x = grng->random(1024) - 512;
        y = grng->random(1024) - 512;
    }
}

static std::vector<Actor *> visibleActors() {
    return engine->vis->getActorsInViewport(MASS_SPELL_DEPTH);
}

/**
 * Shows the impact of the spell on a monster.
 *
 * @param cast                          Spell to cast.
 * @param actor                         Monster that the spell reaches.
 * @return                              Pid of the created sprite.
 */
static Pid strike(const SpellCastMm6 &cast, const Actor &actor) {
    SpriteObject sprite = makeSprite(cast, spriteForSpell(cast.info->uSpellID, 1));
    sprite.vPosition = actor.pos + Vec3f(0, 0, actor.height * 0.8);
    sprite.uSectorID = pIndoor->GetSector(sprite.vPosition);
    sprite.spell_target_pid = Pid(OBJECT_Actor, actor.id);
    return Pid(OBJECT_Sprite, sprite.Create(0, 0, 0, 0));
}

static void damageAll(const SpellCastMm6 &cast, const std::vector<Actor *> &actors) {
    for (Actor *actor : actors)
        Actor::DamageMonsterFromParty(strike(cast, *actor), actor->id, Vec3f());
}

static void buffParty(const SpellCastMm6 &cast, PartyBuff buff, Duration duration, int power) {
    pParty->pPartyBuffs[buff].Apply(pParty->GetPlayingTime() + duration, cast.mastery, power, 0, cast.info->casterCharacterIndex);
}

/**
 * @param cast                          Spell to cast.
 * @param wholePartyFrom                Mastery from which the spell reaches everyone.
 * @return                              Characters that the spell reaches.
 */
static std::vector<Character *> targetCharacters(const SpellCastMm6 &cast, Mastery wholePartyFrom) {
    std::vector<Character *> result;
    for (int i = 0; i < pParty->pCharacters.size(); i++)
        if (cast.mastery >= wholePartyFrom || i == cast.info->targetCharacterIndex)
            result.push_back(&pParty->pCharacters[i]);
    return result;
}

static void showOn(const SpellCastMm6 &cast, const std::vector<Character *> &characters) {
    for (Character *character : characters)
        spellFxRenderer->SetPlayerBuffAnim(cast.info->uSpellID, character->characterIndex());
}

static void buffCharacters(const SpellCastMm6 &cast, const std::vector<Character *> &characters, std::initializer_list<CharacterBuff> buffs, Duration duration, int power) {
    for (Character *character : characters)
        for (CharacterBuff buff : buffs)
            character->pCharacterBuffs[buff].Apply(pParty->GetPlayingTime() + duration, cast.mastery, power, 0, 0);
    showOn(cast, characters);
}

static void buffAllStats(const SpellCastMm6 &cast, Duration duration, int power) {
    buffCharacters(cast, targetCharacters(cast, MASTERY_NOVICE),
                   {CHARACTER_BUFF_ACCURACY, CHARACTER_BUFF_ENDURANCE, CHARACTER_BUFF_INTELLIGENCE, CHARACTER_BUFF_LUCK,
                    CHARACTER_BUFF_STRENGTH, CHARACTER_BUFF_PERSONALITY, CHARACTER_BUFF_SPEED}, duration, power);
}

/**
 * Cures conditions that didn't last too long.
 *
 * @param cast                          Spell to cast.
 * @param character                     Character to cure.
 * @param conditions                    Conditions to cure.
 * @param limit                         Conditions that last longer stay.
 * @return                              Whether the character had one of the conditions, even if it stays.
 */
static bool cure(const SpellCastMm6 &cast, Character *character, std::initializer_list<Condition> conditions, Duration limit) {
    bool result = false;
    for (Condition condition : conditions) {
        result |= character->conditions.has(condition);
        character->DiscardConditionIfLastsLongerThan(condition, pParty->GetPlayingTime() - limit);
    }
    showOn(cast, {character});
    return result;
}

static std::optional<LstrId> enchantItem(SpellCastMm6 *cast) {
    cast->spendsManaOnFailure = true;

    Item *item = pParty->pCharacters[cast->info->targetCharacterIndex].inventory.entry(cast->info->targetInventoryIndex).get();
    ItemType type = item->type();
    if (item->itemId > ITEM_MM6_LAST_ENCHANTABLE || item->specialEnchantment != ITEM_ENCHANTMENT_NULL || item->standardEnchantment || item->IsBroken())
        return LSTR_SPELL_FAILED;
    if (!isPassiveEquipment(type) && (cast->mastery < MASTERY_MASTER || !isWeapon(type)))
        return LSTR_SPELL_FAILED;

    bool isCheap = item->GetValue() < (isWeapon(type) ? 250 : 450);
    if (isCheap || grng->random(100) >= 10 * cast->level) {
        item->SetBroken();
        return isCheap ? LSTR_ITEM_IS_NOT_OF_HIGH_ENOUGH_QUALITY : LSTR_SPELL_FAILED;
    }

    if (!isWeapon(type) && (cast->mastery < MASTERY_EXPERT || grng->random(100) < 80)) {
        int roll = grng->random(pItemTable->standardEnchantmentChanceSumByItemType[type]);
        for (Attribute attribute : allEnchantableAttributes()) {
            roll -= pItemTable->standardEnchantments[attribute].chanceByItemType[type];
            if (roll < 0) {
                item->standardEnchantment = attribute;
                break;
            }
        }
        ItemTreasureLevel strength = cast->mastery < MASTERY_EXPERT ? ITEM_TREASURE_LEVEL_3 : ITEM_TREASURE_LEVEL_4;
        item->standardEnchantmentStrength = grng->randomSample(pItemTable->standardEnchantmentRangeByTreasureLevel[strength]);
    } else {
        auto chance = [type](ItemEnchantment enchantment) {
            const SpecialEnchantmentData &data = pItemTable->specialEnchantments[enchantment];
            return data.enchantmentLevel <= 1 ? data.chanceByItemType[type] : 0;
        };
        int sum = 0;
        for (ItemEnchantment enchantment : pItemTable->specialEnchantments.indices())
            sum += chance(enchantment);
        int roll = grng->random(sum);
        for (ItemEnchantment enchantment : pItemTable->specialEnchantments.indices()) {
            roll -= chance(enchantment);
            if (roll < 0) {
                item->specialEnchantment = enchantment;
                break;
            }
        }
    }

    item->flags |= ITEM_AURA_EFFECT_BLUE;
    ItemEnchantmentTimer = Duration::fromRealtimeSeconds(2);
    return std::nullopt;
}

static std::optional<LstrId> turnIntoGold(SpellCastMm6 *cast) {
    cast->spendsManaOnFailure = true;

    Character &character = pParty->pCharacters[cast->info->targetCharacterIndex];
    InventoryEntry item = character.inventory.entry(cast->info->targetInventoryIndex);
    if (item->itemId >= ITEM_MM6_ARTIFACT_MORDRED || item->IsBroken())
        return LSTR_SPELL_FAILED;
    if (grng->random(100) >= 10 * cast->level) {
        item->SetBroken();
        return LSTR_SPELL_FAILED;
    }

    pParty->partyFindsGold(item->GetValue() * pick(cast->mastery, 40, 60, 80) / 100, GOLD_RECEIVE_NOSHARE_SILENT);
    character.inventory.take(item);
    return std::nullopt;
}

static std::optional<LstrId> reachWithTelekinesis(const SpellCastMm6 &cast) {
    if (!cast.info->targetPid)
        return LSTR_SPELL_FAILED;

    int id = cast.info->targetPid.id();
    int event = 0;
    switch (cast.info->targetPid.type()) {
        case OBJECT_Sprite: {
            Item &item = pSpriteObjects[id].containing_item;
            if (item.isGold()) {
                pParty->partyFindsGold(item.goldAmount, GOLD_RECEIVE_SHARE);
            } else {
                engine->_statusBar->setEvent(LSTR_YOU_FOUND_AN_ITEM_S, pItemTable->items[item.itemId].unidentifiedName);
                if (!pParty->addItemToParty(&item))
                    pParty->setHoldingItem(item);
            }
            SpriteObject::Remove(id);
            return std::nullopt;
        }
        case OBJECT_Actor:
            pActors[id].LootActor();
            return std::nullopt;
        case OBJECT_Decoration:
            event = pLevelDecorations[id].uEventID;
            break;
        case OBJECT_Face:
            event = uCurrentlyLoadedLevelType == LEVEL_INDOOR ? pIndoor->faces[id].eventId : pOutdoor->face(cast.info->targetPid).eventId;
            break;
        default:
            break;
    }
    if (!event)
        return LSTR_SPELL_FAILED;

    OpenedTelekinesis = true;
    runEvent(EvtContext(EVT_SOURCE_MAP, event, cast.info->targetPid));
    return std::nullopt;
}

static std::optional<LstrId> reanimate(const SpellCastMm6 &cast) {
    Actor *corpse = nullptr;
    for (Actor &actor : pActors) {
        if (actor.aiState != Dead || (actor.pos - pParty->pos).length() > MASS_SPELL_DEPTH)
            continue;
        if (!corpse || (actor.pos - pParty->pos).length() < (corpse->pos - pParty->pos).length())
            corpse = &actor;
    }
    if (!corpse)
        return LSTR_NO_VALID_TARGET_EXISTS;

    strike(cast, *corpse);
    if (corpse->monsterInfo.hp <= cast.level * pick(cast.mastery, 10, 20, 30))
        Actor::resurrect(corpse->id);
    return std::nullopt;
}

static std::optional<LstrId> intervene(SpellCastMm6 *cast) {
    Character &caster = pParty->pCharacters[cast->info->casterCharacterIndex];
    if (caster.uNumDivineInterventionCastsThisDay >= pick(cast->mastery, 1, 2, 3))
        return LSTR_SPELL_FAILED;
    if (pParty->uCurrentHour != 5 && pParty->uCurrentHour != 20)
        return LSTR_SPELL_FAILED;

    for (Character &character : pParty->pCharacters) {
        character.conditions.resetAll();
        character.health = character.GetMaxHealth();
        character.mana = std::max(character.mana, character.GetMaxMana()); // The caster still has to pay for the spell.
    }
    spellFxRenderer->SetPartyBuffAnim(cast->info->uSpellID);
    caster.sAgeModifier = std::min(caster.sAgeModifier + 10, 120);
    caster.uNumDivineInterventionCastsThisDay++;
    cast->recovery = cast->recovery - Duration::fromTicks(5 * cast->level);
    return std::nullopt;
}

static std::optional<LstrId> startArmageddon(const SpellCastMm6 &cast) {
    if (uCurrentlyLoadedLevelType == LEVEL_INDOOR)
        return LSTR_CANT_CAST_ARMAGEDDON_INDOORS;

    Character &caster = pParty->pCharacters[cast.info->casterCharacterIndex];
    if (caster.uNumArmageddonCasts >= pick(cast.mastery, 1, 2, 3) || pParty->armageddon_timer)
        return LSTR_SPELL_FAILED;

    pParty->armageddon_timer = 256_ticks;
    pParty->armageddonDamage = cast.level;
    pParty->armageddonForceCount = 60;
    caster.uNumArmageddonCasts++;
    for (int i = 0; i < 50; i++) {
        float x = grng->randomInSegment(-2048, 2047);
        float y = grng->randomInSegment(-2048, 2047);
        Vec3f pos = pParty->pos + Vec3f(x, y, 0);
        pos.z = pOutdoor->pTerrain.heightByPos(pos) + 16;
        SpriteObject::dropItemAt(SPRITE_SPELL_EARTH_ROCK_BLAST, pos, grng->random(500) + 500);
    }
    return std::nullopt;
}

static std::optional<LstrId> openTownPortal(SpellCastMm6 *cast) {
    if (cast->mastery < MASTERY_EXPERT && uCurrentlyLoadedLevelType == LEVEL_INDOOR)
        return LSTR_SPELL_FAILED;
    if (grng->random(100) >= 10 * cast->level) {
        cast->spendsManaOnFailure = true;
        return LSTR_SPELL_FAILED;
    }
    if (cast->mastery < MASTERY_MASTER) {
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_OnCastTownPortal, -1, 0);
        return std::nullopt;
    }
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_OnCastTownPortal, cast->info->casterCharacterIndex, cast->mana);
    cast->mana = 0;
    return std::nullopt;
}

static std::optional<LstrId> openBeacons(SpellCastMm6 *cast) {
    const std::string &map = pMapTable->pInfos[engine->_mm6MapId].fileName;
    if (ascii::noCaseEquals(map, "hive.blv") || ascii::noCaseEquals(map, "zarena.blv"))
        return LSTR_SPELL_FAILED;
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_OnCastLloydsBeacon, cast->info->casterCharacterIndex,
                                                  cast->mana << 16 | std::to_underlying(cast->mastery) << 8 | cast->level);
    cast->mana = 0;
    cast->recovery = 0_ticks;
    return std::nullopt;
}

std::optional<LstrId> castSpellMm6(SpellCastMm6 *cast) {
    SpellId spell = cast->info->uSpellID;
    int level = cast->level;
    Mastery mastery = cast->mastery;
    bool isIndoor = uCurrentlyLoadedLevelType == LEVEL_INDOOR;
    int targetCharacter = std::max(cast->info->targetCharacterIndex, 0);
    Character *target = &pParty->pCharacters[targetCharacter];
    Actor *targetActor = cast->target.type() == OBJECT_Actor ? &pActors[cast->target.id()] : nullptr;

    Duration protectionTime = Duration::fromHours(level);
    Duration boostTime = Duration::fromMinutes(64 + level * pick(mastery, 5, 5, 15));
    Duration travelTime = pick(mastery, Duration::fromMinutes(5), Duration::fromMinutes(10), Duration::fromHours(1)) * level;
    Duration cureTime = pick(mastery, Duration::fromMinutes(3), Duration::fromHours(1), Duration::fromDays(1)) * level;
    Duration longCureTime = pick(mastery, Duration::fromMinutes(3), Duration::fromHours(3), Duration::fromDays(3)) * level;
    int statBonus = 10 + level * pick(mastery, 2, 3, 3);

    switch (spell) {
        case SPELL_MM6_FLAME_ARROW:
        case SPELL_MM6_FIRE_BOLT:
        case SPELL_MM6_FIREBALL:
        case SPELL_MM6_INCINERATE:
        case SPELL_MM6_STATIC_CHARGE:
        case SPELL_MM6_LIGHTNING_BOLT:
        case SPELL_MM6_IMPLOSION:
        case SPELL_MM6_COLD_BEAM:
        case SPELL_MM6_ICE_BOLT:
        case SPELL_MM6_ACID_BURST:
        case SPELL_MM6_ICE_BLAST:
        case SPELL_MM6_STUN:
        case SPELL_MM6_MAGIC_ARROW:
        case SPELL_MM6_DEADLY_SWARM:
        case SPELL_MM6_BLADES:
        case SPELL_MM6_ROCK_BLAST:
        case SPELL_MM6_TURN_TO_STONE:
        case SPELL_MM6_MASS_DISTORTION:
        case SPELL_MM6_SPIRIT_ARROW:
        case SPELL_MM6_MIND_BLAST:
        case SPELL_MM6_CHARM:
        case SPELL_MM6_FEEBLEMIND:
        case SPELL_MM6_PSYCHIC_SHOCK:
        case SPELL_MM6_HARM:
        case SPELL_MM6_FLYING_FIST:
        case SPELL_MM6_SLOW:
        case SPELL_MM6_DESTROY_UNDEAD:
        case SPELL_MM6_PARALYZE:
        case SPELL_MM6_TOXIC_CLOUD:
        case SPELL_MM6_SHRINKING_RAY:
        case SPELL_MM6_FINGER_OF_DEATH:
        case SPELL_MM6_DRAGON_BREATH:
        case SPELL_MM6_DARK_CONTAINMENT:
            shoot(*cast);
            break;

        case SPELL_MM6_FIRE_BLAST:
        case SPELL_MM6_SPARKS:
        case SPELL_MM6_SHRAPMETAL:
            shoot(*cast, pick(mastery, 3, 5, 7));
            break;

        case SPELL_MM6_POISON_SPRAY:
            shoot(*cast, pick(mastery, 1, 3, 5));
            break;

        case SPELL_MM6_DEATH_BLOSSOM:
            if (isIndoor)
                return LSTR_SPELL_FAILED;
            shoot(*cast);
            break;

        case SPELL_MM6_SUN_RAY:
            if (isIndoor || pParty->uCurrentHour < 5 || pParty->uCurrentHour > 20)
                return LSTR_SPELL_FAILED;
            shoot(*cast);
            break;

        case SPELL_MM6_METEOR_SHOWER:
        case SPELL_MM6_STARBURST:
            if (isIndoor)
                return spell == SPELL_MM6_STARBURST ? LSTR_CANT_CAST_STARBURST_INDOORS : LSTR_CANT_CAST_METEOR_SHOWER_INDOORS;
            rain(*cast, pick(mastery, 8, 12, 16));
            break;

        case SPELL_MM6_RING_OF_FIRE: {
            std::vector<Actor *> actors;
            for (Actor &actor : pActors)
                if (actor.CanBeDamaged() && (actor.pos - pParty->pos).length() < pick(mastery, 512, 1024, 1024))
                    actors.push_back(&actor);
            damageAll(*cast, actors);
            break;
        }

        case SPELL_MM6_INFERNO:
            if (!isIndoor)
                return LSTR_CANT_CAST_INFERNO_OUTDOORS;
            damageAll(*cast, visibleActors());
            break;

        case SPELL_MM6_PRISMATIC_LIGHT:
            if (!isIndoor)
                return LSTR_CANT_CAST_PRISMATIC_LIGHT_OUTDOORS;
            damageAll(*cast, visibleActors());
            break;

        case SPELL_MM6_MOON_RAY: {
            if (isIndoor)
                return LSTR_MM6_CANT_CAST_MOON_RAY_INDOORS;
            if (pParty->uCurrentHour >= 5 && pParty->uCurrentHour < 21)
                return LSTR_SPELL_FAILED;
            damageAll(*cast, visibleActors());
            int healing = level * grng->randomInSegment(1, 4);
            for (Character &character : pParty->pCharacters)
                character.Heal(healing);
            spellFxRenderer->SetPartyBuffAnim(spell);
            break;
        }

        case SPELL_MM6_TORCH_LIGHT:
            buffParty(*cast, PARTY_BUFF_TORCHLIGHT, protectionTime, pick(mastery, 2, 3, 4));
            break;

        case SPELL_MM6_WIZARD_EYE:
            buffParty(*cast, PARTY_BUFF_WIZARD_EYE, protectionTime, std::to_underlying(mastery));
            break;

        case SPELL_MM6_PROTECTION_FROM_FIRE:
        case SPELL_MM6_PROTECTION_FROM_ELECTRICITY:
        case SPELL_MM6_PROTECTION_FROM_COLD:
        case SPELL_MM6_PROTECTION_FROM_MAGIC:
        case SPELL_MM6_PROTECTION_FROM_POISON: {
            PartyBuff buff = spell == SPELL_MM6_PROTECTION_FROM_FIRE ? PARTY_BUFF_RESIST_FIRE :
                             spell == SPELL_MM6_PROTECTION_FROM_ELECTRICITY ? PARTY_BUFF_RESIST_AIR :
                             spell == SPELL_MM6_PROTECTION_FROM_COLD ? PARTY_BUFF_RESIST_WATER :
                             spell == SPELL_MM6_PROTECTION_FROM_MAGIC ? PARTY_BUFF_RESIST_MIND : PARTY_BUFF_RESIST_BODY;
            buffParty(*cast, buff, protectionTime, level * pick(mastery, 1, 2, 3));
            spellFxRenderer->SetPartyBuffAnim(spell);
            break;
        }

        case SPELL_MM6_DAY_OF_PROTECTION: {
            Duration duration = Duration::fromHours(5 * level + 20);
            for (PartyBuff buff : {PARTY_BUFF_RESIST_FIRE, PARTY_BUFF_RESIST_AIR, PARTY_BUFF_RESIST_WATER, PARTY_BUFF_RESIST_MIND, PARTY_BUFF_RESIST_BODY})
                buffParty(*cast, buff, duration, level * pick(mastery, 2, 3, 4));
            buffParty(*cast, PARTY_BUFF_FEATHER_FALL, duration, 1);
            buffParty(*cast, PARTY_BUFF_WIZARD_EYE, duration, std::to_underlying(mastery));
            spellFxRenderer->SetPartyBuffAnim(spell);
            break;
        }

        case SPELL_MM6_HASTE: {
            std::vector<Character *> characters = targetCharacters(*cast, MASTERY_EXPERT);
            std::erase_if(characters, [](Character *character) { return character->conditions.has(CONDITION_WEAK); });
            buffCharacters(*cast, characters, {CHARACTER_BUFF_HASTE}, Duration::fromMinutes(64 + level * pick(mastery, 1, 1, 3)), 1);
            break;
        }

        case SPELL_MM6_SHIELD:
            buffCharacters(*cast, targetCharacters(*cast, MASTERY_EXPERT), {CHARACTER_BUFF_SHIELD}, boostTime, 1);
            break;
        case SPELL_MM6_STONE_SKIN:
            buffCharacters(*cast, targetCharacters(*cast, MASTERY_EXPERT), {CHARACTER_BUFF_STONESKIN}, boostTime, level + 5);
            break;
        case SPELL_MM6_BLESS:
            buffCharacters(*cast, targetCharacters(*cast, MASTERY_EXPERT), {CHARACTER_BUFF_BLESS}, boostTime, level + 5);
            break;
        case SPELL_MM6_HEROISM:
            buffCharacters(*cast, targetCharacters(*cast, MASTERY_EXPERT), {CHARACTER_BUFF_HEROISM}, boostTime, level + 5);
            break;

        case SPELL_MM6_LUCKY_DAY:
            buffCharacters(*cast, targetCharacters(*cast, MASTERY_MASTER), {CHARACTER_BUFF_LUCK}, protectionTime, statBonus);
            break;
        case SPELL_MM6_MEDITATION:
            buffCharacters(*cast, targetCharacters(*cast, MASTERY_MASTER), {CHARACTER_BUFF_INTELLIGENCE, CHARACTER_BUFF_PERSONALITY}, protectionTime, statBonus);
            break;
        case SPELL_MM6_PRECISION:
            buffCharacters(*cast, targetCharacters(*cast, MASTERY_MASTER), {CHARACTER_BUFF_ACCURACY}, protectionTime, statBonus);
            break;
        case SPELL_MM6_SPEED:
            buffCharacters(*cast, targetCharacters(*cast, MASTERY_MASTER), {CHARACTER_BUFF_SPEED}, protectionTime, statBonus);
            break;
        case SPELL_MM6_POWER:
            buffCharacters(*cast, targetCharacters(*cast, MASTERY_MASTER), {CHARACTER_BUFF_STRENGTH, CHARACTER_BUFF_ENDURANCE}, protectionTime, statBonus);
            break;

        case SPELL_MM6_DAY_OF_THE_GODS:
            buffAllStats(*cast, Duration::fromHours(level * pick(mastery, 2, 3, 4)), 10 + level * pick(mastery, 2, 3, 4));
            break;

        case SPELL_MM6_HOUR_OF_POWER: {
            int lightLevel = level * pick(mastery, 2, 3, 12);
            Duration duration = Duration::fromMinutes(64 + 5 * lightLevel);
            std::vector<Character *> characters = targetCharacters(*cast, MASTERY_NOVICE);
            buffCharacters(*cast, characters, {CHARACTER_BUFF_BLESS, CHARACTER_BUFF_HEROISM, CHARACTER_BUFF_STONESKIN}, duration, level + 5);
            buffCharacters(*cast, characters, {CHARACTER_BUFF_SHIELD}, duration, 1);
            std::erase_if(characters, [](Character *character) { return character->conditions.has(CONDITION_WEAK); });
            buffCharacters(*cast, characters, {CHARACTER_BUFF_HASTE}, Duration::fromMinutes(64 + lightLevel), 1);
            break;
        }

        case SPELL_MM6_FEATHER_FALL:
            buffParty(*cast, PARTY_BUFF_FEATHER_FALL, travelTime, 1);
            spellFxRenderer->SetPartyBuffAnim(spell);
            break;
        case SPELL_MM6_WATER_WALK:
            buffParty(*cast, PARTY_BUFF_WATER_WALK, travelTime, 1);
            spellFxRenderer->SetPartyBuffAnim(spell);
            break;
        case SPELL_MM6_FLY:
            if (isIndoor)
                return LSTR_CAN_NOT_CAST_FLY_INDOORS;
            buffParty(*cast, PARTY_BUFF_FLY, travelTime, 1);
            spellFxRenderer->SetPartyBuffAnim(spell);
            break;
        case SPELL_MM6_JUMP:
            if (pParty->isAirborne())
                return LSTR_CANT_CAST_JUMP_WHILE_AIRBORNE;
            pParty->uFlags |= PARTY_FLAG_JUMPING;
            pParty->velocity.z = 1000;
            pParty->pos.z += 5;
            break;
        case SPELL_MM6_TOWN_PORTAL:
            return openTownPortal(cast);
        case SPELL_MM6_LLOYDS_BEACON:
            return openBeacons(cast);

        case SPELL_MM6_GUARDIAN_ANGEL:
            buffParty(*cast, PARTY_BUFF_MM6_GUARDIAN_ANGEL, protectionTime, 1);
            spellFxRenderer->SetPartyBuffAnim(spell);
            break;

        case SPELL_MM6_AWAKEN:
            for (Character *character : targetCharacters(*cast, MASTERY_NOVICE))
                if (cure(*cast, character, {CONDITION_SLEEP}, longCureTime) && !character->conditions.has(CONDITION_SLEEP))
                    character->playReaction(SPEECH_AWAKEN);
            break;
        case SPELL_MM6_STONE_TO_FLESH:
            cure(*cast, target, {CONDITION_PETRIFIED}, cureTime);
            break;
        case SPELL_MM6_REMOVE_CURSE:
            cure(*cast, target, {CONDITION_CURSED}, cureTime);
            break;
        case SPELL_MM6_REMOVE_FEAR:
            cure(*cast, target, {CONDITION_FEAR}, longCureTime);
            break;
        case SPELL_MM6_CURE_PARALYSIS:
            cure(*cast, target, {CONDITION_PARALYZED}, longCureTime);
            break;
        case SPELL_MM6_CURE_INSANITY:
            if (cure(*cast, target, {CONDITION_INSANE}, longCureTime))
                target->SetCondition(CONDITION_WEAK, 0);
            break;
        case SPELL_MM6_CURE_WEAKNESS:
            cure(*cast, target, {CONDITION_WEAK}, longCureTime);
            break;
        case SPELL_MM6_CURE_POISON:
            cure(*cast, target, {CONDITION_POISON_WEAK, CONDITION_POISON_MEDIUM, CONDITION_POISON_SEVERE}, longCureTime);
            break;
        case SPELL_MM6_CURE_DISEASE:
            cure(*cast, target, {CONDITION_DISEASE_WEAK, CONDITION_DISEASE_MEDIUM, CONDITION_DISEASE_SEVERE}, longCureTime);
            break;

        case SPELL_MM6_RAISE_DEAD:
        case SPELL_MM6_RESURRECTION: {
            bool had = spell == SPELL_MM6_RAISE_DEAD ? cure(*cast, target, {CONDITION_DEAD, CONDITION_UNCONSCIOUS}, cureTime) :
                                                       cure(*cast, target, {CONDITION_ERADICATED, CONDITION_DEAD, CONDITION_UNCONSCIOUS}, longCureTime);
            if (had && !target->IsDead() && !target->IsEradicated()) {
                target->health = std::max(target->health, 1);
                target->SetCondition(CONDITION_WEAK, 0);
            }
            break;
        }

        case SPELL_MM6_HEALING_TOUCH:
            target->Heal(grng->randomInSegment(3, 7) + pick(mastery, 0, 2, 4));
            showOn(*cast, {target});
            break;
        case SPELL_MM6_FIRST_AID:
            target->Heal(pick(mastery, 5, 7, 10));
            cast->recovery -= Duration::fromTicks(level);
            showOn(*cast, {target});
            break;
        case SPELL_MM6_CURE_WOUNDS:
            target->Heal(5 + 2 * level);
            showOn(*cast, {target});
            break;
        case SPELL_MM6_POWER_CURE:
            for (Character &character : pParty->pCharacters)
                character.Heal(10 + 2 * level);
            spellFxRenderer->SetPartyBuffAnim(spell);
            break;

        case SPELL_MM6_SHARED_LIFE: {
            std::vector<Character *> alive;
            int health = level * pick(mastery, 1, 2, 3);
            for (Character &character : pParty->pCharacters) {
                if (character.conditions.hasNone({CONDITION_DEAD, CONDITION_PETRIFIED, CONDITION_ERADICATED})) {
                    alive.push_back(&character);
                    health += character.health;
                }
            }
            if (alive.empty())
                return LSTR_SPELL_FAILED;
            for (Character *character : alive) {
                character->health = std::min<int>(health / static_cast<int>(alive.size()), character->GetMaxHealth());
                if (character->health > 0)
                    character->conditions.reset(CONDITION_UNCONSCIOUS);
            }
            showOn(*cast, alive);
            break;
        }

        case SPELL_MM6_TURN_UNDEAD:
        case SPELL_MM6_MASS_FEAR:
        case SPELL_MM6_MASS_CURSE:
            for (Actor *actor : visibleActors()) {
                bool isUndead = supertypeForMonsterId(actor->monsterInfo.id) == MONSTER_SUPERTYPE_UNDEAD;
                if (spell != SPELL_MM6_MASS_CURSE && isUndead != (spell == SPELL_MM6_TURN_UNDEAD))
                    continue;
                strike(*cast, *actor);
                if (spell != SPELL_MM6_TURN_UNDEAD && !actor->DoesDmgTypeDoDamage(pSpellStats->pInfos[spell].damageType))
                    continue;
                int minutes = spell == SPELL_MM6_TURN_UNDEAD ? 3 + 3 * level : level * (spell == SPELL_MM6_MASS_CURSE ? pick(mastery, 2, 3, 4) : 3);
                actor->buffs[spell == SPELL_MM6_MASS_CURSE ? ACTOR_BUFF_MM6_CURSED : ACTOR_BUFF_AFRAID]
                    .Apply(pParty->GetPlayingTime() + Duration::fromMinutes(minutes), mastery, 0, 0, 0);
            }
            break;

        case SPELL_MM6_DISPEL_MAGIC:
            for (Actor *actor : visibleActors()) {
                strike(*cast, *actor);
                if (actor->DoesDmgTypeDoDamage(DAMAGE_MIND))
                    for (SpellBuff &buff : actor->buffs)
                        buff.Reset();
            }
            cast->recovery -= Duration::fromTicks(level);
            break;

        case SPELL_MM6_CREATE_FOOD: {
            int food = 1 + level * pick(mastery, 1, 2, 3) / 10;
            if (food <= pParty->GetFood()) {
                cast->spendsManaOnFailure = true;
                return LSTR_SPELL_FAILED;
            }
            pParty->SetFood(food);
            break;
        }

        case SPELL_MM6_ENCHANT_ITEM:
            return enchantItem(cast);
        case SPELL_MM6_GOLDEN_TOUCH:
            return turnIntoGold(cast);
        case SPELL_MM6_TELEKINESIS:
            return reachWithTelekinesis(*cast);
        case SPELL_MM6_REANIMATE:
            return reanimate(*cast);
        case SPELL_MM6_DIVINE_INTERVENTION:
            return intervene(cast);
        case SPELL_MM6_ARMAGEDDON:
            return startArmageddon(*cast);

        default:
            assert(false);
            return LSTR_SPELL_FAILED;
    }
    return std::nullopt;
}

void castScriptSpellMm6(SpellId spell, Mastery mastery, int level, Vec3f from, Vec3f to) {
    if (spell == SPELL_MM6_FLAME_ARROW || spell == SPELL_MM6_MAGIC_ARROW || spell == SPELL_MM6_SPIRIT_ARROW)
        spell = SPELL_MM6_COLD_BEAM; // Scripts have one kind of arrow.

    CastSpellInfo info;
    info.uSpellID = spell;
    info.casterCharacterIndex = 0;
    SpellCastMm6 cast;
    cast.info = &info;
    cast.level = level;
    cast.mastery = mastery;

    int count = 1;
    switch (spell) {
        case SPELL_MM6_FIRE_BOLT:
        case SPELL_MM6_FIREBALL:
        case SPELL_MM6_INCINERATE:
        case SPELL_MM6_STATIC_CHARGE:
        case SPELL_MM6_LIGHTNING_BOLT:
        case SPELL_MM6_IMPLOSION:
        case SPELL_MM6_COLD_BEAM:
        case SPELL_MM6_ICE_BOLT:
        case SPELL_MM6_ACID_BURST:
        case SPELL_MM6_ICE_BLAST:
        case SPELL_MM6_STUN:
        case SPELL_MM6_DEADLY_SWARM:
        case SPELL_MM6_BLADES:
        case SPELL_MM6_ROCK_BLAST:
        case SPELL_MM6_MASS_DISTORTION:
        case SPELL_MM6_MIND_BLAST:
        case SPELL_MM6_PSYCHIC_SHOCK:
        case SPELL_MM6_HARM:
        case SPELL_MM6_FLYING_FIST:
        case SPELL_MM6_DESTROY_UNDEAD:
        case SPELL_MM6_SUN_RAY:
        case SPELL_MM6_TOXIC_CLOUD:
        case SPELL_MM6_DRAGON_BREATH:
            break;
        case SPELL_MM6_SPARKS:
        case SPELL_MM6_SHRAPMETAL:
            count = pick(mastery, 3, 5, 7);
            break;
        case SPELL_MM6_POISON_SPRAY:
            count = pick(mastery, 1, 3, 5);
            break;
        case SPELL_MM6_DAY_OF_THE_GODS:
            buffAllStats(cast, Duration::fromHours(level), level * pick(mastery, 2, 3, 4));
            return;
        case SPELL_MM6_MASS_CURSE:
            if ((pParty->pos - from).length() <= MASS_SPELL_DEPTH)
                for (Character &character : pParty->pCharacters)
                    character.SetCondition(CONDITION_CURSED, 1);
            return;
        case SPELL_MM6_BLESS:
            castSpellMm6(&cast);
            return;
        default:
            return;
    }

    Vec3f direction = (to == Vec3f() ? pParty->pos + Vec3f(0, 0, pParty->eyeLevel) : to) - from;
    int yaw = TrigLUT.atan2(direction.x, direction.y);
    int pitch = TrigLUT.atan2(std::hypot(direction.x, direction.y), direction.z);
    int spread = count > 1 ? TrigLUT.uIntegerPi / 3 : 0;
    Pid sound;
    for (int i = 0; i < count; i++) {
        SpriteObject sprite = makeSprite(cast, spriteForSpell(spell));
        sprite.vPosition = from;
        sprite.uSectorID = pIndoor->GetSector(from);
        sprite.uAttributes = SPRITE_IGNORE_RANGE;
        sprite.field_60_distance_related_prolly_lod = std::max(1.0f, direction.length());
        sprite.spell_caster_pid = Pid(OBJECT_Sprite, 1000); // Nobody in particular.
        sprite.uFacing = yaw + (count > 1 ? spread * i / (count - 1) - spread / 2 : 0);
        sound = Pid(OBJECT_Sprite, sprite.Create(sprite.uFacing, pitch, pObjectTable->pObjects[sprite.uObjectDescID].uSpeed, 0));
    }
    pAudioPlayer->playSpellSound(spell, false, SOUND_MODE_PID, sound);
}

SpellCastFlags spellTargetFlagsMm6(SpellId spell, Mastery mastery, bool aimsItself) {
    switch (spell) {
        case SPELL_MM6_HASTE:
        case SPELL_MM6_SHIELD:
        case SPELL_MM6_STONE_SKIN:
        case SPELL_MM6_BLESS:
        case SPELL_MM6_HEROISM:
            return mastery < MASTERY_EXPERT ? ON_CAST_TargetedCharacter : SpellCastFlags();

        case SPELL_MM6_LUCKY_DAY:
        case SPELL_MM6_MEDITATION:
        case SPELL_MM6_PRECISION:
        case SPELL_MM6_SPEED:
        case SPELL_MM6_POWER:
            return mastery < MASTERY_MASTER ? ON_CAST_TargetedCharacter : SpellCastFlags();

        case SPELL_MM6_STONE_TO_FLESH:
        case SPELL_MM6_HEALING_TOUCH:
        case SPELL_MM6_REMOVE_CURSE:
        case SPELL_MM6_RAISE_DEAD:
        case SPELL_MM6_RESURRECTION:
        case SPELL_MM6_REMOVE_FEAR:
        case SPELL_MM6_CURE_PARALYSIS:
        case SPELL_MM6_CURE_INSANITY:
        case SPELL_MM6_CURE_WEAKNESS:
        case SPELL_MM6_FIRST_AID:
        case SPELL_MM6_CURE_WOUNDS:
        case SPELL_MM6_CURE_POISON:
        case SPELL_MM6_CURE_DISEASE:
            return ON_CAST_TargetedCharacter;

        case SPELL_MM6_ENCHANT_ITEM:
        case SPELL_MM6_GOLDEN_TOUCH:
            return ON_CAST_TargetedEnchantment;

        case SPELL_MM6_TELEKINESIS:
            return ON_CAST_TargetedTelekinesis;

        case SPELL_MM6_FLAME_ARROW:
        case SPELL_MM6_FIRE_BOLT:
        case SPELL_MM6_FIREBALL:
        case SPELL_MM6_INCINERATE:
        case SPELL_MM6_STATIC_CHARGE:
        case SPELL_MM6_SPARKS:
        case SPELL_MM6_LIGHTNING_BOLT:
        case SPELL_MM6_IMPLOSION:
        case SPELL_MM6_COLD_BEAM:
        case SPELL_MM6_POISON_SPRAY:
        case SPELL_MM6_ICE_BOLT:
        case SPELL_MM6_ACID_BURST:
        case SPELL_MM6_ICE_BLAST:
        case SPELL_MM6_STUN:
        case SPELL_MM6_MAGIC_ARROW:
        case SPELL_MM6_DEADLY_SWARM:
        case SPELL_MM6_BLADES:
        case SPELL_MM6_ROCK_BLAST:
        case SPELL_MM6_TURN_TO_STONE:
        case SPELL_MM6_MASS_DISTORTION:
        case SPELL_MM6_SPIRIT_ARROW:
        case SPELL_MM6_MIND_BLAST:
        case SPELL_MM6_CHARM:
        case SPELL_MM6_FEEBLEMIND:
        case SPELL_MM6_PSYCHIC_SHOCK:
        case SPELL_MM6_HARM:
        case SPELL_MM6_FLYING_FIST:
        case SPELL_MM6_SLOW:
        case SPELL_MM6_DESTROY_UNDEAD:
        case SPELL_MM6_PARALYZE:
        case SPELL_MM6_SUN_RAY:
        case SPELL_MM6_TOXIC_CLOUD:
        case SPELL_MM6_SHRAPMETAL:
        case SPELL_MM6_SHRINKING_RAY:
        case SPELL_MM6_FINGER_OF_DEATH:
        case SPELL_MM6_DRAGON_BREATH:
        case SPELL_MM6_DARK_CONTAINMENT:
            return aimsItself ? SpellCastFlags() : ON_CAST_TargetedActor;

        default:
            return SpellCastFlags();
    }
}
