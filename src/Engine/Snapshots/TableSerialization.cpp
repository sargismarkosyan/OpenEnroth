#include "TableSerialization.h"

#include <utility>
#include <vector>

#include "Engine/Engine.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Tables/PortraitFrameTable.h"
#include "Engine/Tables/IconFrameTable.h"
#include "Engine/Tables/OverlayTable.h"
#include "Engine/Tables/TextureFrameTable.h"
#include "Engine/Tables/TileTable.h"
#include "Engine/Tables/MonsterTable.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/Tables/DecorationTable.h"

#include "Media/Audio/SoundList.h"

#include "Library/Snapshots/SnapshotSerialization.h"

#include "Utility/Exception.h"
#include "Utility/Streams/BlobInputStream.h"

#include "EntitySnapshots.h"
#include "CompositeSnapshots.h"
#include "Engine/Data/TileEnumFunctions.h"
#include "Library/Logger/Logger.h"
#include "Library/Serialization/Serialization.h"

/**
 * Reads a table that has different record sizes in MM6 and MM7.
 *
 * @param src                           Table data, a record count followed by the records.
 * @param[out] dst                      Records, the ones from the table are appended.
 */
template<class RecordMm6, class RecordMm7, class T>
static void deserializeRecords(const Blob &src, std::vector<T> *dst) {
    static_assert(sizeof(RecordMm6) != sizeof(RecordMm7));

    uint32_t count = 0;
    BlobInputStream stream(src);
    deserialize(stream, &count);

    if (src.size() == sizeof(count) + count * sizeof(RecordMm6)) {
        deserialize(src, dst, tags::append, tags::each, tags::via<RecordMm6>);
    } else {
        deserialize(src, dst, tags::append, tags::each, tags::via<RecordMm7>);
    }
}

void deserialize(const Blob &src, PortraitFrameTable *dst) {
    dst->pFrames.clear();
    deserialize(src, &dst->pFrames, tags::append, tags::each, tags::via<PortraitFrameData_MM7>);

    assert(!dst->pFrames.empty());
}

void deserialize(const Blob &src, DecorationTable *dst) {
    dst->decorations.clear();
    deserializeRecords<DecorationData_MM6, DecorationData_MM7>(src, &dst->decorations);

    assert(!dst->decorations.empty());
}

void deserialize(const Blob &src, IconFrameTable *dst) {
    dst->_frames.clear();
    deserialize(src, &dst->_frames, tags::append, tags::each, tags::via<IconFrameData_MM7>);
    dst->_textures.resize(dst->_frames.size());

    assert(!dst->_frames.empty());
}

void deserialize(const Blob &src, MonsterTable *dst) {
    std::vector<MonsterData> monsters;

    deserializeRecords<MonsterData_MM6, MonsterData_MM7>(src, &monsters);

    if (monsters.size() != 173 && monsters.size() != 277)
        throw Exception("Invalid monster list size, expected {} for MM6 or {} for MM7, got {}", 173, 277, monsters.size());
    if (monsters.size() == 277)
        monsters.pop_back(); // Last one is unused.

    dst->monsters.fill(MonsterData());
    for (size_t i = 0; i < monsters.size(); i++)
        dst->monsters[static_cast<MonsterId>(i + 1)] = monsters[i]; // For MM6 these are MM6 ids, not the ones in MonsterId.
}

void deserialize(const Blob &src, ObjectTable *dst) {
    dst->pObjects.clear();
    deserializeRecords<ObjectData_MM6, ObjectData_MM7>(src, &dst->pObjects);

    assert(!dst->pObjects.empty());
}

void deserialize(const Blob &src, OverlayTable *dst) {
    dst->overlays.clear();
    deserialize(src, &dst->overlays, tags::append, tags::each, tags::via<OverlayData_MM7>);

    assert(!dst->overlays.empty());
}

void deserialize(const Blob &src, SpriteFrameTable *dst) {
    deserialize(src, dst, tags::via<SpriteFrameTable_MM7>);
}

void deserialize(const Blob &src, TextureFrameTable *dst) {
    deserialize(src, &dst->_frames, tags::append, tags::each, tags::via<TextureFrameData_MM7>);
    dst->_textures.resize(dst->_frames.size());

    assert(!dst->_frames.empty());
}

void deserialize(const Blob &src, SoundList *dst) {
    std::vector<SoundInfo> sounds;
    deserializeRecords<SoundInfo_MM6, SoundInfo_MM7>(src, &sounds);

    assert(!sounds.empty());

    // TODO(captainurist): do this as a data patch.
    for (SoundInfo &sound : sounds) {
        if (sound.name == "Human Town Hall") {
            sound.soundId = SOUND_HumanTownHall; // MM7 files it as 34302, but playHouseSound derives 31401 from its room sound id.
        } else if (sound.soundId == SoundId(12071) && !engine->resources()->isMm6()) {
            sound.soundId = SOUND_AcidBurstImpact; // Acid Burst's impact, playSpellSound looks it up as the cast sound 12060 + 1.
        } else if (sound.name == "Dwarf Weapon Shop 01") {
            sound.soundId = SOUND_DwarfWeaponShop01; // MM7 files the dwarf smith in room 82 over the Elf Magic Shop lines, room 85 is free.
        } else if (sound.name == "Dwarf Weapon Shop 02") {
            sound.soundId = SOUND_DwarfWeaponShop02;
        } else if (sound.name == "Dwarf Weapon Shop 03") {
            sound.soundId = SOUND_DwarfWeaponShop03;
        } else if (sound.name == "Dwarf Weapon Shop 04") {
            sound.soundId = SOUND_DwarfWeaponShop04;
        } else if (sound.name == "MaleC41a" && sound.soundId == SoundId(5382)) {
            sound.soundId = SoundId(5282); // MM6 files three voice lines over those of others, see speechSound for the ids.
        } else if (sound.name == "GirlB28b" && sound.soundId == SoundId(5556)) {
            sound.soundId = SoundId(5957);
        } else if (sound.name == "GirlC16b" && sound.soundId == SoundId(6032)) {
            sound.soundId = SoundId(6033);
        }
    }

    for (const SoundInfo &sound : sounds) {
        if (dst->_mapSounds.contains(sound.soundId))
            MM_WARNING("Sound id {} is used by both '{}' and '{}'", std::to_underlying(sound.soundId), dst->_mapSounds[sound.soundId].name, sound.name);
        dst->_mapSounds[sound.soundId] = sound;
    }
}

void deserialize(const Blob &src, TileTable *dst) {
    deserialize(src, &dst->_tiles, tags::append, tags::each, tags::via<TileData_MM7>);

    // Fill in the tileId map.
    for (size_t i = 0; i < dst->_tiles.size(); i++) {
        const TileData &tileData = dst->_tiles[i];
        if (tileData.tileset == TILESET_INVALID || tileData.variant == TILE_VARIANT_INVALID || tileData.textureName.empty())
            continue;

        std::pair key(tileData.tileset, tileData.variant);

        if (dst->_idByTilesetVariant.contains(key))
            continue; // Just skip duplicates. Yes, MM7 data contains duplicates.

        dst->_idByTilesetVariant[key] = i;
    }

    assert(!dst->_tiles.empty());
}
