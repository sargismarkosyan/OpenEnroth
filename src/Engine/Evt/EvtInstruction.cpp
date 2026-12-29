#include "EvtInstruction.h"

#include <algorithm>
#include <bit>
#include <functional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include "Engine/Evt/EvtEnumFunctions.h"
#include "Engine/Evt/EvtEnums.h"
#include "Engine/Evt/EvtInstructionFields.h"
#include "Engine/Tables/HouseTable.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/Engine.h"

#include "Library/Binary/BinaryExceptions.h"
#include "Library/Binary/BinarySerialization.h"
#include "Library/Serialization/EnumSerialization.h"
#include "Library/Serialization/Serialization.h"

#include "Utility/Streams/InputStream.h"
#include "Utility/Streams/MemoryInputStream.h"
#include "Utility/Exception.h"
#include "Utility/Lambda.h"

namespace {

// TODO(captainurist): tag this as MMExtension's names once serialization functions are told apart by tags.
MM_DEFINE_ENUM_SERIALIZATION_FUNCTIONS(FaceAttribute, CASE_SENSITIVE, {
    {FACE_IsPortal,         "IsPortal"},
    {FACE_IsSecret,         "IsSecret"},
    {FACE_FlowDown,         "ScrollDown"},
    {FACE_TexAlignDown,     "AlignTop"}, // TODO(captainurist): the two names disagree, find out which one is right.
    {FACE_IsFluid,          "IsWater"},
    {FACE_FlowUp,           "ScrollUp"},
    {FACE_FlowLeft,         "ScrollLeft"},
    {FACE_XY_PLANE,         "ProjectToXY"},
    {FACE_XZ_PLANE,         "ProjectToXZ"},
    {FACE_YZ_PLANE,         "ProjectToYZ"},
    {FACE_FlowRight,        "ScrollRight"},
    {FACE_TexAlignLeft,     "AlignLeft"},
    {FACE_IsInvisible,      "Invisible"},
    {FACE_ANIMATED,         "AnimatedTFT"},
    {FACE_TexAlignRight,    "AlignRight"},
    {FACE_TexAlignBottom,   "AlignBottom"},
    {FACE_TexMoveByDoor,    "MoveByDoor"},
    {FACE_EVENT_IS_HINT,    "IsEventJustHint"},
    {FACE_INDOOR_CARPET,    "AlternativeSound"},
    {FACE_INDOOR_SKY,       "IsSky"},
    {FACE_FlipNormalU,      "FlipU"},
    {FACE_FlipNormalV,      "FlipV"},
    {FACE_CLICKABLE,        "TriggerByClick"},
    {FACE_PRESSURE_PLATE,   "TriggerByStep"},
    {FACE_TriggerByMonster, "TriggerByMonster"},
    {FACE_TriggerByObject,  "TriggerByObject"},
    {FACE_ETHEREAL,         "Untouchable"},
    {FACE_IsLava,           "IsLava"},
    {FACE_IsPicked,         "HasData"} // TODO(captainurist): the two names disagree, find out which one is right.
})

// TODO(captainurist): tag this as MMExtension's names once serialization functions are told apart by tags.
MM_DEFINE_ENUM_SERIALIZATION_FUNCTIONS(ActorAttribute, CASE_SENSITIVE, {
    {ACTOR_FULL_AI_STATE, "Active"},
    {ACTOR_NEARBY,        "ShowOnMap"},
    {ACTOR_UNKNOW11,      "Invisible"}, // TODO(captainurist): rename to ACTOR_INVISIBLE.
    {ACTOR_FLEEING,       "NoFlee"}, // TODO(captainurist): the two names disagree, find out which one is right.
    {ACTOR_AGGRESSOR,     "Hostile"},
    {ACTOR_UNKNOW7,       "OnAlertMap"}, // TODO(captainurist): rename to ACTOR_ON_ALERT_MAP.
    {ACTOR_HAS_ITEM,      "TreasureGenerated"},
    {ACTOR_HOSTILE,       "ShowAsHostile"}
})

// TODO(captainurist): tag this as MMExtension's names once serialization functions are told apart by tags.
MM_DEFINE_ENUM_SERIALIZATION_FUNCTIONS(ChestFlag, CASE_SENSITIVE, {
    {CHEST_TRAPPED,      "Trapped"},
    {CHEST_ITEMS_PLACED, "ItemsPlaced"},
    {CHEST_OPENED,       "Identified"} // TODO(captainurist): the two names disagree, find out which one is right.
})

// TODO(captainurist): tag this as MMExtension's names once serialization functions are told apart by tags.
MM_DEFINE_ENUM_SERIALIZATION_FUNCTIONS(Mastery, CASE_SENSITIVE, {
    {MASTERY_NOVICE,      "Novice"},
    {MASTERY_EXPERT,      "Expert"},
    {MASTERY_MASTER,      "Master"},
    {MASTERY_GRANDMASTER, "GM"}
})

} // namespace

/**
 * @tparam T                            Type of a member of an instruction.
 * @return                              Name of the table of constants that MMExtension keeps the flags of type `T`
 *                                      in, as in `const.FacetBits.Untouchable`. Null if scripts have no names for `T`.
 */
template<class T>
static constexpr const char *luaConstTable() {
    if constexpr (std::is_same_v<T, FaceAttribute>) {
        return "FacetBits";
    } else if constexpr (std::is_same_v<T, ActorAttribute>) {
        return "MonsterBits";
    } else if constexpr (std::is_same_v<T, ChestFlag>) {
        return "ChestBits";
    } else {
        return nullptr;
    }
}

/**
 * @param text                          Text to quote.
 * @return                              The text as a Lua string.
 */
static std::string luaString(std::string_view text) {
    std::string result = "\"";
    for (char c : text) {
        if (c == '"' || c == '\\') {
            result += '\\';
            result += c;
        } else if (c == '\n') {
            result += "\\n";
        } else if (c == '\r') {
            result += "\\r";
        } else if (static_cast<unsigned char>(c) < 0x20) {
            result += fmt::format("\\{:03}", static_cast<int>(c));
        } else {
            result += c;
        }
    }
    result += '"';
    return result;
}

/**
 * @param value                         Flags that scripts have names for.
 * @return                              The flags as a script writes them, e.g. `const.FacetBits.Untouchable`. Several
 *                                      flags are a sum, and the flags without a name are one hex number at its end.
 */
template<class T>
static std::string luaFlags(T value) {
    auto bits = std::to_underlying(value);
    std::string result;
    for (auto bit = std::bit_floor(bits); bit != 0; bit >>= 1) { // From the highest flag down, like MMExtension's decompiler.
        std::string name;
        if ((bits & bit) && trySerialize(static_cast<T>(bit), &name)) {
            result += fmt::format("{}const.{}.{}", result.empty() ? "" : " + ", luaConstTable<T>(), name);
            bits &= ~bit;
        }
    }
    if (bits != 0)
        result += fmt::format("{}0x{:X}", result.empty() ? "" : " + ", bits);
    return result.empty() ? "0" : result;
}

/**
 * @param value                         Member of an instruction.
 * @return                              The member as a script writes it.
 */
template<class T>
static std::string toLua(const T &value) {
    if constexpr (std::is_same_v<T, std::string>) {
        return luaString(value);
    } else if constexpr (std::is_same_v<T, bool>) {
        return value ? "true" : "false";
    } else if constexpr (std::is_same_v<T, EvtVariable>) {
        // A script passes a variable by name, as a string: `evt.Cmp("QBits", 240)`. So the name is in quotes.
        std::string name;
        return trySerialize(value, &name) ? luaString(name) : fmt::format("{}", std::to_underlying(value));
    } else if constexpr (std::is_same_v<T, EvtTargetCharacter>) {
        // A script passes a single player as a number and the others by name, as a string: `evt.ForPlayer(0)`,
        // `evt.ForPlayer("All")`. So only a name is in quotes.
        std::string name;
        if (!trySerialize(value, &name))
            return fmt::format("{}", std::to_underlying(value));
        return isSingleCharacter(value) ? name : luaString(name);
    } else if constexpr (std::is_same_v<T, Mastery>) {
        // A script takes a mastery and a flag from MMExtension's constants: `const.Master`,
        // `const.FacetBits.Untouchable`. These name Lua values, so they have no quotes.
        Mastery mastery = value == MASTERY_NONE ? MASTERY_NOVICE : value; // A skill check takes novice for any mastery.
        std::string name;
        return trySerialize(mastery, &name) ? fmt::format("const.{}", name) : fmt::format("{}", std::to_underlying(value));
    } else if constexpr (luaConstTable<T>() != nullptr) {
        return luaFlags(value);
    } else if constexpr (std::is_enum_v<T>) {
        return fmt::format("{}", std::to_underlying(value));
    } else {
        static_assert(std::is_arithmetic_v<T>);
        return fmt::format("{}", value);
    }
}

/**
 * @param ir                            Instruction to look at.
 * @param source                        Evt file the instruction comes from, which picks the table its texts come from.
 * @return                              The text or the house that the instruction refers to by number, if it does and
 *                                      there is one.
 */
static std::string referencedText(const EvtInstruction &ir, EvtSource source) {
    switch (ir.opcode) {
    case EVENT_SpeakInHouse:
        return houseTable.indices().contains(ir.data.house_id) ? houseTable[ir.data.house_id].name : std::string();
    case EVENT_StatusText:
    case EVENT_ShowMessage:
        if (source == EVT_SOURCE_GLOBAL) // Then it's a topic text, from 1.
            return ir.data.text_id >= 1 && ir.data.text_id <= pNPCTopics.size() ? pNPCTopics[ir.data.text_id - 1].pText : std::string();
        [[fallthrough]];
    case EVENT_MouseOver:
    case EVENT_LocationName:
        return levelString(ir.data.text_id);
    case EVENT_InputString:
        return levelString(ir.data.question_descr.text_id);
    default:
        return {};
    }
}

std::string EvtInstruction::toString(EvtSource source) const {
    std::string name;
    if (!trySerialize(opcode, &name))
        name = fmt::format("Cmd{:02X}", std::to_underlying(opcode)); // What MMExtension calls a command that it has no name for.

    std::string fields;
    bool isKnown = visitEvtFields(*this, [&]<class Member>(auto, const char *fieldName, const Member *member, auto &&) {
        if constexpr (!std::is_void_v<Member>)
            fields += fmt::format("{}{} = {}", fields.empty() ? "" : ", ", fieldName, toLua(*member));
    });
    if (!isKnown)
        return fmt::format("{}: UNPROCESSED/{}", step, name);

    std::string result = fmt::format("{}: evt.{}{{{}}}", step, name, fields);
    if (std::string text = referencedText(*this, source); !text.empty())
        result += fmt::format("  -- {}", luaString(text));
    return result;
}

EvtInstruction EvtInstruction::parse(InputStream &stream) {
    EvtInstruction ir = {}; // A zeroed member may be unset or may be a real 0, the two are not distinguishable here.

    uint8_t step = 0;
    uint8_t opcode = 0;
    deserialize(stream, &step);
    deserialize(stream, &opcode);
    ir.step = step;
    ir.opcode = static_cast<EvtOpcode>(opcode);

    // TODO(captainurist): verify enum ranges here.
    bool isKnown = visitEvtFields(ir, [&]<class Wire, class Member>(std::type_identity<Wire>, const char *name, Member *member, auto &&convert) {
        if constexpr (std::is_same_v<Wire, std::string>) {
            deserialize(stream, member, tags::nullTerminated);
            return;
        }

        Wire stored = {};
        deserialize(stream, &stored);

        if constexpr (std::is_enum_v<Member>)
            if (!std::in_range<std::underlying_type_t<Member>>(stored)) // The cast below would cut the value down to the enum's size.
                throw Exception("Value '{}' is out of range for evt field '{}'", stored, name);

        if constexpr (!std::is_void_v<Member>)
            *member = static_cast<Member>(convert(stored));
    });
    if (!isKnown)
        throw Exception("Unknown evt type: {}", std::to_underlying(ir.opcode));

    if (ir.opcode == EVENT_RandomGoTo) {
        auto &jumps = ir.data.random_goto_descr;
        jumps.random_goto_len = std::ranges::count_if(jumps.random_goto, _1 > 0);
        if (jumps.random_goto_len == 0)
            throw Exception("RandomGoTo event has 0 targets");
    }

    if (stream.position() != stream.size())
        throwBinarySerializationLeftoverDataError(stream.position(), stream.size() - stream.position(), typeid(EvtInstruction).name());

    return ir;
}

/**
 * @param variable                      Number of a variable in MM6's scripts.
 * @return                              The same variable in MM7's numbering.
 */
static EvtVariable variableFromMm6(uint8_t variable) {
    switch (variable) {
    case 0x31: return VAR_BodyResistance; // Poison.
    case 0x32: return VAR_MagicResistance;
    case 0x33: return VAR_FireResistanceBonus;
    case 0x34: return VAR_AirResistanceBonus; // Electricity.
    case 0x35: return VAR_WaterResistanceBonus; // Cold.
    case 0x36: return VAR_BodyResistanceBonus; // Poison.
    case 0x37: return VAR_MagicResistanceBonus;
    case 0x56: return VAR_LearningSkill;
    case 0xD7: return VAR_ReputationInCurrentLocation;
    default: break;
    }

    if (variable < 0x31)
        return static_cast<EvtVariable>(variable);
    if (variable < 0x56)
        return static_cast<EvtVariable>(variable - 0x38 + std::to_underlying(VAR_StaffSkill));
    return static_cast<EvtVariable>(variable - 0x57 + std::to_underlying(VAR_Cursed));
}

/**
 * @param classType                     Number of a class in MM6.
 * @return                              The same class in MM7's numbering.
 */
static Class classFromMm6(uint8_t classType) {
    static constexpr std::array<Class, 6> classes = {CLASS_KNIGHT, CLASS_CLERIC, CLASS_SORCERER, CLASS_PALADIN, CLASS_ARCHER, CLASS_DRUID};
    if (classType / 3 >= classes.size())
        throw Exception("Invalid MM6 class {}", classType);
    return static_cast<Class>(std::to_underlying(classes[classType / 3]) + classType % 3); // Each class has two promotions.
}

/**
 * @param damageType                    Number of a damage type in MM6.
 * @return                              The same type in MM7's numbering.
 */
static DamageType damageTypeFromMm6(uint8_t damageType) {
    static constexpr std::array<DamageType, 7> types = {
        DAMAGE_PHYSICAL, DAMAGE_MAGIC, DAMAGE_FIRE, DAMAGE_AIR, DAMAGE_WATER, DAMAGE_BODY, DAMAGE_ENERGY};
    if (damageType >= types.size())
        throw Exception("Invalid MM6 damage type {}", damageType);
    return types[damageType];
}

/**
 * @param step                          Step of a command that can't be run.
 * @return                              A command that does nothing, so that the event goes on.
 */
static EvtInstruction invalidStep(uint8_t step) {
    EvtInstruction result(EVENT_Invalid);
    result.step = step;
    return result;
}

EvtInstruction EvtInstruction::parseMm6(InputStream &stream) {
    std::string record = stream.readAll();
    if (record.size() < 2)
        throw Exception("Invalid MM6 evt record size: expected at least 2, got {}", record.size());

    switch (static_cast<EvtOpcode>(record[1])) {
    case EVENT_Compare:
    case EVENT_Add:
    case EVENT_Subtract:
    case EVENT_Set: {
        if (record.size() < 3)
            throw Exception("MM6 evt record has no variable");
        int variable = std::to_underlying(variableFromMm6(record[2])); // One byte in MM6, two in MM7.
        record[2] = static_cast<char>(variable & 0xFF);
        record.insert(3, 1, static_cast<char>(variable >> 8));
        if (variable == std::to_underlying(VAR_Class) && record.size() > 4)
            record[4] = static_cast<char>(classFromMm6(record[4]));
        break;
    }
    case EVENT_ShowMovie: // MM6 has no such command, its number sets the texture of a model's face.
        record[1] = static_cast<char>(EVENT_SetModelTexture);
        break;
    case EVENT_ToggleActorFlag: // Same here.
        record[1] = static_cast<char>(EVENT_SetModelFacesBit);
        break;
    case EVENT_Exit:
    case EVENT_PlaySound:
    case EVENT_MouseOver:
    case EVENT_LocationName:
    case EVENT_MoveToMap:
    case EVENT_SetSnow:
    case EVENT_SetTexture:
    case EVENT_SetSprite:
    case EVENT_ChangeDoorState:
    case EVENT_SetFacesBit:
    case EVENT_RandomGoTo:
    case EVENT_StatusText:
    case EVENT_OnTimer:
    case EVENT_ToggleIndoorLight:
    case EVENT_ForPartyMember:
    case EVENT_Jmp:
    case EVENT_OnMapReload:
    case EVENT_OnLongTimer:
    case EVENT_OpenChest:
    case EVENT_InputString:
    case EVENT_ShowMessage:
    case EVENT_PressAnyKey:
        break;
    case EVENT_ShowFace:
    case EVENT_ReceiveDamage:
    case EVENT_SpeakInHouse:
    case EVENT_SummonMonsters:
    case EVENT_SpeakNPC:
    case EVENT_SummonItem:
    case EVENT_SetNPCTopic:
    case EVENT_MoveNPC:
    case EVENT_GiveItem:
    case EVENT_ChangeEvent:
    case EVENT_CastSpell:
        if (record.size() <= 3) // Some of the unused maps have commands without parameters.
            return invalidStep(record[0]);
        if (static_cast<EvtOpcode>(record[1]) == EVENT_ReceiveDamage)
            record[3] = static_cast<char>(damageTypeFromMm6(record[3]));
        if (static_cast<EvtOpcode>(record[1]) == EVENT_SummonMonsters)
            record.append(8, '\0'); // No group and no name in MM6.
        break;
    default:
        return invalidStep(record[0]);
    }

    MemoryInputStream recordStream(record.data(), record.size());
    EvtInstruction result = parse(recordStream);
    if (result.opcode == EVENT_MoveToMap) { // TODO(sargism): Ask before entering or leaving, like MM6 does.
        result.data.move_map_descr.house_id = HOUSE_INVALID;
        result.data.move_map_descr.exit_pic_id = 0;
    }
    return result;
}
