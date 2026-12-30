#pragma once

#include <memory>
#include <span>
#include <string_view>
#include <vector>

#include "Engine/Tables/ResourceMaskTable.h"

#include "Utility/Memory/Blob.h"

#include "Library/Geometry/Size.h"
#include "Library/Image/Image.h"
#include "Library/Image/Palette.h"
#include "Library/Lod/LodReader.h"
#include "Library/LodFormats/LodFont.h"
#include "Library/LodFormats/LodImage.h"

class TileGenerator;
class TileTable;

/**
 * This class provides access to everything in `/data` folder.
 */
class ResourceManager {
 public:
    ResourceManager();
    ~ResourceManager();

    /**
     * Opens the LODs in `data` and loads the mask table.
     *
     * @param saturation                Saturation multiplier for the bitmaps and palettes this class returns.
     * @param lightness                 Lightness multiplier for the bitmaps and palettes this class returns.
     * @param useHdTextures             Whether to use the double-size images of GrayFace's MM6 patch if they are there.
     */
    void open(float saturation = 1.0f, float lightness = 1.0f, bool useHdTextures = false);

    /**
     * @return                          How many times wider and taller than `bitmapSize()` the images that `bitmap()`
     *                                  returns are.
     */
    [[nodiscard]] int bitmapScale() const {
        return _hdBitmapsLodReader.isOpen() ? 2 : 1;
    }

    /**
     * @return                          Whether the opened data is MM6 data. MM6 has no `events.lod`, its tables are in
     *                                  `icons.lod`.
     */
    [[nodiscard]] bool isMm6() const {
        return _isMm6;
    }

    /**
     * @return                          Whether an entry with the given name exists in `events.lod` (or the MM6
     *                                  `icons.lod` stack).
     */
    [[nodiscard]] bool hasEventsFile(std::string_view filename) const;

    Blob eventsData(std::string_view filename);

    /**
     * @param filename                  Name of a text file in `events.lod`.
     * @return                          The file's contents up to the first DOS end-of-file byte (0x1A), or all of it
     *                                  if there is none.
     */
    Blob eventsText(std::string_view filename);

    /**
     * @param filename                  Name of an image in `icons.lod`, case-insensitive.
     * @return                          The icon, or an empty image if there is no such icon.
     */
    RgbaImage icon(std::string_view filename);

    /**
     * @param filename                  Name of an image in `icons.lod`, case-insensitive.
     * @return                          The icon's size, read without decoding it, or an empty size if there is no
     *                                  such icon.
     */
    Sizei iconSize(std::string_view filename);

    /**
     * @param filename                  Name of an image in `bitmaps.lod`, case-insensitive.
     * @return                          The desaturated bitmap, `bitmapScale()` times larger than `bitmapSize()`, or an
     *                                  empty image if there is no such bitmap.
     */
    RgbaImage bitmap(std::string_view filename);

    /**
     * @param filename                  Name of an image in `bitmaps.lod`, case-insensitive.
     * @return                          The bitmap's size, read without decoding it, or an empty size if there is no
     *                                  such bitmap.
     */
    Sizei bitmapSize(std::string_view filename);

    /**
     * @param filename                  Name of a generated transition tile, as `addGeneratedTiles()` put it into the
     *                                  tile table. The tile is generated on first use.
     * @return                          The desaturated tile.
     */
    RgbaImage generated(std::string_view filename);

    /**
     * @return                          Size of the generated transition tiles, known without generating them.
     */
    Sizei generatedSize() const;

    // TODO(captainurist): maybe return the generated tile data and let the caller add it to the table?
    /**
     * Adds the generated transition tiles to the tile table. Their images are only generated once `generated()` asks
     * for them.
     *
     * @param table                     Tile table to add the generated tiles to.
     */
    void addGeneratedTiles(TileTable *table);

    /**
     * @param filename                  Name of an image in `icons.lod`, case-insensitive.
     * @return                          The icon as stored in the LOD, unmasked, or an empty image if there is no
     *                                  such icon.
     */
    LodImage rawIcon(std::string_view filename);

    /**
     * @param filename                  Name of an image in `bitmaps.lod`, case-insensitive.
     * @return                          The bitmap as stored in the LOD, unmasked, not desaturated and of the size that
     *                                  `bitmapSize()` returns, or an empty image if there is no such bitmap.
     */
    LodImage rawBitmap(std::string_view filename);

    /**
     * @param filename                  Name of a font in `icons.lod`, case-insensitive.
     * @return                          The font.
     * @throws Exception                If there is no such font.
     */
    LodFont font(std::string_view filename);

    /**
     * @param paletteId                 Palette id, the `NNN` in the `palNNN` image in `bitmaps.lod`.
     * @return                          The palette adjusted per `open()`, or a grayscale one if `bitmaps.lod` has no
     *                                  such palette.
     *                                  Most ids are unused, so a missing palette isn't logged.
     */
    Palette palette(int paletteId);

    /**
     * @param filename                  Name of a sprite in `sprites.lod`, case-insensitive.
     * @return                          Whether there is such a sprite.
     */
    [[nodiscard]] bool hasSprite(std::string_view filename) const;

    /**
     * @param filename                  Name of a sprite in `sprites.lod`, case-insensitive.
     * @return                          The sprite with its palette indices in the red channel, or an empty image if
     *                                  there is no such sprite. Can be twice as large as `spriteSize()`.
     */
    RgbaImage sprite(std::string_view filename);

    /**
     * @param filename                  Name of a sprite in `sprites.lod`, case-insensitive.
     * @return                          The sprite's size, read without decoding it, or an empty size if there is no
     *                                  such sprite.
     */
    Sizei spriteSize(std::string_view filename);

 private:
    void desaturate(std::span<Color> colors) const;
    const LodReader *findIconLod(std::string_view name) const;
    const LodReader *findEventsLod(std::string_view name) const;
    const LodReader &findBitmapsLod(std::string_view name) const;
    const LodReader &findSpritesLod(std::string_view name) const;

 private:
    LodReader _eventsLodReader;
    LodReader _iconsLodReader;
    std::vector<std::unique_ptr<LodReader>> _iconsPatchReaders; // Loaded in descending priority (highest NN *.icons.lod first).
    LodReader _bitmapsLodReader;
    std::vector<std::unique_ptr<LodReader>> _bitmapsPatchReaders;
    LodReader _hdBitmapsLodReader; // Has all bitmaps in double size, but no palettes.
    LodReader _spritesLodReader;
    std::vector<std::unique_ptr<LodReader>> _spritesPatchReaders;
    LodReader _hdSpritesLodReader; // Has most sprites in double size.
    ResourceMaskTable _masks;
    bool _isMm6 = false;
    float _saturation = 1.0f;
    float _lightness = 1.0f;
    std::unique_ptr<TileGenerator> _tileGenerator;
};
