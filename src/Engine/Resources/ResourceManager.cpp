#include "ResourceManager.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdlib>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "Engine/Data/ResourceMask.h"

#include "Library/Image/ImageFunctions.h"
#include "Library/Image/Pcx.h"
#include "Library/Image/Png.h"
#include "Library/Json/Json.h"
#include "Library/LodFormats/LodFont.h"
#include "Library/LodFormats/LodFormats.h"
#include "Library/LodFormats/LodImage.h"
#include "Library/LodFormats/LodSprite.h"
#include "Library/Logger/Logger.h"
#include "Library/FileSystem/Interface/FileSystem.h"

#include "Utility/Math/Float.h"
#include "Utility/String/Ascii.h"
#include "Utility/String/Format.h"
#include "Utility/Lambda.h"
#include "Utility/MapAccess.h"

#include "EngineFileSystem.h"
#include "TileGenerator.h"

/**
 * Rebuilds the colors of an MM6 add-on icon that was stored without a palette. Each palette index gets the median color
 * of the same pixels in the original icon, and pixels that are nearly the same in both icons are taken from the original.
 *
 * @param raw                           LOD entry of the add-on icon.
 * @param original                      Icon from the main LOD, in another language.
 * @return                              Icon with colors, or an empty image if the entry isn't such an icon.
 */
static RgbaImage recolorFromOriginal(const Blob &raw, const RgbaImage &original) {
    constexpr size_t headerSize = 48;
    constexpr int maxDifference = 30;
    if (raw.size() != headerSize + original.pixels().size())
        return {};
    const uint8_t *indices = static_cast<const uint8_t *>(raw.data()) + headerSize;

    std::array<std::array<std::vector<uint8_t>, 3>, 256> channels;
    for (size_t i = 0; i < original.pixels().size(); i++) {
        Color color = original.pixels()[i];
        channels[indices[i]][0].push_back(color.r);
        channels[indices[i]][1].push_back(color.g);
        channels[indices[i]][2].push_back(color.b);
    }

    std::array<Color, 256> palette;
    for (size_t i = 0; i < palette.size(); i++) {
        if (channels[i][0].empty())
            continue;
        for (std::vector<uint8_t> &values : channels[i])
            std::ranges::nth_element(values, values.begin() + values.size() / 2);
        size_t middle = channels[i][0].size() / 2;
        palette[i] = Color(channels[i][0][middle], channels[i][1][middle], channels[i][2][middle]);
    }

    RgbaImage result = RgbaImage::uninitialized(original.width(), original.height());
    for (size_t i = 0; i < original.pixels().size(); i++) {
        Color a = original.pixels()[i];
        Color b = palette[indices[i]];
        bool isSame = std::max({std::abs(a.r - b.r), std::abs(a.g - b.g), std::abs(a.b - b.b)}) <= maxDifference;
        result.pixels()[i] = isSame ? a : b;
    }
    return result;
}

static Palette maskedPalette(const LodImage &image, const ResourceMask &mask, bool isMm6 = false) {
    Palette result = image.palette;
    switch (mask.mode) {
    default:
        assert(false);
        [[fallthrough]];
    case MASK_DEFAULT:
        if (image.zeroIsTransparent) {
            result.colors[0] = Color();
        } else if (isMm6 && result.colors[0].r == 0 && result.colors[0].g >= 250 && result.colors[0].b >= 240) {
            // MM6 icons often use cyan, from (0, 255, 246) to (0, 255, 255), at palette index 0 without setting flag 0x200.
            result.colors[0] = Color();
        }
        break;
    case MASK_NONE:
        break;
    case MASK_ZERO:
        result.colors[0] = Color();
        break;
    case MASK_COLOR:
        for (Color &color : result.colors)
            if (color == mask.color)
                color = Color();
        break;
    }
    return result;
}

// TODO(captainurist): move the edge blending and the PCX color keying into Library/Image. Sprites and generated
//                     tiles will need them too.
static Color processTransparentPixel(const GrayscaleImage &image, const Palette &palette, size_t x, size_t y) {
    size_t count = 0;
    size_t r = 0, g = 0, b = 0;

    auto processPixel = [&](size_t x, size_t y) {
        uint8_t pal = image[y][x];
        if (palette.colors[pal].a != 0) {
            count++;
            r += palette.colors[pal].r;
            g += palette.colors[pal].g;
            b += palette.colors[pal].b;
        }
    };

    bool canDecX = x > 0;
    bool canIncX = x < image.width() - 1;
    bool canDecY = y > 0;
    bool canIncY = y < image.height() - 1;

    if (canDecX && canDecY)
        processPixel(x - 1, y - 1);
    if (canDecX)
        processPixel(x - 1, y);
    if (canDecX && canIncY)
        processPixel(x - 1, y + 1);
    if (canDecY)
        processPixel(x, y - 1);
    if (canIncY)
        processPixel(x, y + 1);
    if (canIncX && canDecY)
        processPixel(x + 1, y - 1);
    if (canIncX)
        processPixel(x + 1, y);
    if (canIncX && canIncY)
        processPixel(x + 1, y + 1);

    if (count != 0) {
        r /= count;
        g /= count;
        b /= count;
    }

    return Color(static_cast<uint8_t>(r), static_cast<uint8_t>(g), static_cast<uint8_t>(b), 0);
}

/**
 * @param name                          Lowercase bitmap name.
 * @return                              Name of the same bitmap in MM6 data. MM6 has a single water bitmap, where MM7
 *                                      has one per animation frame.
 */
static std::string mm6BitmapName(std::string name) {
    if (name.starts_with("hdwtr"))
        return "wtrtyl";
    if (name.starts_with("hwtrdr"))
        return name.substr(1);
    return name;
}

/**
 * @param kind                          Name of the LOD that the add-ons extend, without the extension.
 * @param isMm6                         Whether the opened data is MM6 data. Only MM6 has add-ons.
 * @return                              The `*.<kind>.lod` files in `data`, the ones with the highest priority first.
 */
static std::vector<std::unique_ptr<LodReader>> openAddOns(std::string_view kind, bool isMm6) {
    std::vector<std::unique_ptr<LodReader>> result;
    if (!isMm6 || !dfs->exists("data"))
        return result;

    std::vector<std::string> names;
    for (const DirectoryEntry &entry : dfs->ls("data")) {
        std::string name = ascii::toLower(entry.name);
        if (entry.type == FILE_REGULAR && name.ends_with(fmt::format(".{}.lod", kind)) && !name.starts_with("hd."))
            names.push_back(entry.name);
    }

    // GrayFace loads add-on LODs in alphabetical order, and later ones override earlier ones.
    std::ranges::sort(names, [](std::string_view a, std::string_view b) {
        return ascii::noCaseCompare(a, b) > 0;
    });
    for (const std::string &name : names) {
        auto reader = std::make_unique<LodReader>();
        try {
            reader->open(dfs->read(fmt::format("data/{}", name)));
            result.push_back(std::move(reader));
            MM_INFO("Loaded MM6 {} add-on LOD 'data/{}'.", kind, name);
        } catch (const std::exception &e) {
            MM_WARNING("Failed to open MM6 {} add-on LOD 'data/{}': {}", kind, name, e.what());
        }
    }
    return result;
}

ResourceManager::ResourceManager() : _tileGenerator(std::make_unique<TileGenerator>(this)) {}
ResourceManager::~ResourceManager() = default;

void ResourceManager::open(float saturation, float lightness, bool useHdTextures) {
    _saturation = saturation;
    _lightness = lightness;
    _isMm6 = !dfs->exists("data/events.lod");
    _eventsLodReader.open(dfs->read(_isMm6 ? "data/icons.lod" : "data/events.lod"));
    _iconsLodReader.open(dfs->read("data/icons.lod"));
    _iconsPatchReaders = openAddOns("icons", _isMm6);
    _bitmapsPatchReaders = openAddOns("bitmaps", _isMm6);
    _spritesPatchReaders = openAddOns("sprites", _isMm6);
    _hdBitmapsLodReader.close();
    _hdSpritesLodReader.close();
    if (_isMm6 && useHdTextures && dfs->exists("data/hd.bitmaps.lod") && dfs->exists("data/hd.sprites.lod")) {
        _hdBitmapsLodReader.open(dfs->read("data/hd.bitmaps.lod"));
        _hdSpritesLodReader.open(dfs->read("data/hd.sprites.lod"));
        MM_INFO("Loaded MM6 HD textures.");
    }
    _bitmapsLodReader.open(dfs->read("data/bitmaps.lod"));
    _spritesLodReader.open(dfs->read("data/sprites.lod"));
    from_json(Json::parse(dfs->read("data/resource_mask_table.json").str()), _masks);
    // TODO(captainurist):
    //  on exception:
    //      Error(localization->str(LSTR_MIGHT_AND_MAGIC_VII_IS_HAVING_TROUBLE), localization->str(LSTR_REINSTALL_NECESSARY));
    // but we can't use localization object here cause it's not yet initialized.
}

const LodReader *ResourceManager::findIconLod(std::string_view name) const {
    for (const auto &patch : _iconsPatchReaders) {
        if (patch->exists(name))
            return patch.get();
    }
    return _iconsLodReader.exists(name) ? &_iconsLodReader : nullptr;
}

const LodReader *ResourceManager::findEventsLod(std::string_view name) const {
    if (_isMm6) {
        for (const auto &patch : _iconsPatchReaders) {
            if (patch->exists(name))
                return patch.get();
        }
    }
    return _eventsLodReader.exists(name) ? &_eventsLodReader : nullptr;
}

const LodReader &ResourceManager::findBitmapsLod(std::string_view name) const {
    for (const auto &patch : _bitmapsPatchReaders)
        if (patch->exists(name))
            return *patch;
    return _bitmapsLodReader;
}

const LodReader &ResourceManager::findSpritesLod(std::string_view name) const {
    for (const auto &patch : _spritesPatchReaders)
        if (patch->exists(name))
            return *patch;
    return _spritesLodReader;
}

bool ResourceManager::hasEventsFile(std::string_view filename) const {
    return findEventsLod(filename) != nullptr;
}

Blob ResourceManager::eventsData(std::string_view filename) {
    const LodReader *reader = findEventsLod(filename);
    if (!reader)
        reader = &_eventsLodReader; // Let LodReader::read throw its standard error.
    return lod::decodeMaybeCompressed(reader->read(filename));
}

Blob ResourceManager::eventsText(std::string_view filename) {
    Blob result = eventsData(filename);
    return result.subBlob(0, result.str().find('\x1A')); // The Czech fan translation ends some of its text tables with a 0x1A.
}

RgbaImage ResourceManager::icon(std::string_view filename) {
    std::string name = ascii::toLower(filename);
    ResourceMask mask = valueOr(_masks.icons, name);

    auto tryDecode = [&](const LodReader &reader) -> RgbaImage {
        if (!reader.exists(name))
            return {};
        if (name.ends_with(".pcx")) {
            RgbaImage result = pcx::decode(lod::decodeMaybeCompressed(reader.read(name)));
            if (mask.mode == MASK_COLOR)
                for (Color &pixel : result.pixels())
                    if (pixel == mask.color)
                        pixel = Color();
            return result;
        }
        Blob raw = reader.read(name);
        // Some MM6 localization add-on LODs (e.g. 03 rus ui.icons.lod) intentionally disable English hover
        // overlays by storing a 1x1 header without a palette. Respect them as 1x1 transparent instead of
        // falling back to the English base icons.lod.
        if (raw.size() >= 28) {
            const uint8_t *bytes = static_cast<const uint8_t *>(raw.data());
            uint16_t w = bytes[24] | (bytes[25] << 8);
            uint16_t h = bytes[26] | (bytes[27] << 8);
            if (w == 1 && h == 1)
                return RgbaImage::solid(Color(), 1, 1);
        }
        LodImage image = lod::decodeImage(raw);
        return makeRgbaImage(image.image, maskedPalette(image, mask, _isMm6));
    };

    for (const auto &patch : _iconsPatchReaders) {
        if (!patch->exists(name))
            continue;
        if (name == "options" && _isMm6)
            if (RgbaImage result = recolorFromOriginal(patch->read(name), tryDecode(_iconsLodReader)))
                return result;
        try {
            return tryDecode(*patch);
        } catch (const std::exception &e) {
            MM_WARNING("Skipping undecodable icon '{}' in add-on LOD: {}", name, e.what());
        }
    }

    if (!_iconsLodReader.exists(name)) {
        MM_ERROR("Trying to load non-existent LOD entry '{}'.", _iconsLodReader.displayPath(name));
        return {};
    }
    return tryDecode(_iconsLodReader);
}

Sizei ResourceManager::iconSize(std::string_view filename) {
    std::string name = ascii::toLower(filename);
    auto trySize = [&](const LodReader &reader) -> Sizei {
        if (name.ends_with(".pcx"))
            return pcx::decodeSize(lod::decodeMaybeCompressed(reader.read(name)));
        Blob raw = reader.read(name);
        if (raw.size() >= 28) {
            const uint8_t *bytes = static_cast<const uint8_t *>(raw.data());
            uint16_t w = bytes[24] | (bytes[25] << 8);
            uint16_t h = bytes[26] | (bytes[27] << 8);
            if (w == 1 && h == 1)
                return {1, 1};
        }
        return lod::decodeImageSize(raw);
    };

    for (const auto &patch : _iconsPatchReaders) {
        if (!patch->exists(name))
            continue;
        try {
            return trySize(*patch);
        } catch (const std::exception &) {
            // Fall through to lower-priority LOD.
        }
    }

    if (!_iconsLodReader.exists(name)) {
        MM_ERROR("Trying to load non-existent LOD entry '{}'.", _iconsLodReader.displayPath(name));
        return {};
    }
    return trySize(_iconsLodReader);
}

RgbaImage ResourceManager::bitmap(std::string_view filename) {
    std::string name = ascii::toLower(filename);
    bool isHd = _hdBitmapsLodReader.isOpen() && _hdBitmapsLodReader.exists(mm6BitmapName(name));
    LodImage image = isHd ? lod::decodeImage(_hdBitmapsLodReader.read(mm6BitmapName(name))) : rawBitmap(name);
    if (!image.image)
        return {};

    if (bitmapScale() > 1 && !isHd) { // Keep the promised size for bitmaps that come from other add-ons.
        GrayscaleImage scaled = GrayscaleImage::uninitialized(image.image.width() * bitmapScale(), image.image.height() * bitmapScale());
        for (size_t y = 0; y < scaled.height(); y++)
            for (size_t x = 0; x < scaled.width(); x++)
                scaled[y][x] = image.image[y / bitmapScale()][x / bitmapScale()];
        image.image = std::move(scaled);
    }

    Palette palette = maskedPalette(image, valueOr(_masks.bitmaps, name));
    desaturate(palette.colors);
    if (std::ranges::all_of(palette.colors, _1 != 0, &Color::a))
        return makeRgbaImage(image.image, palette);

    // Bitmaps are drawn with bilinear filtering, so transparent pixels take the color of their opaque neighbors
    // to keep the filter from bleeding the mask color into the edges.
    RgbaImage result = RgbaImage::uninitialized(image.image.width(), image.image.height());
    for (size_t y = 0; y < image.image.height(); y++) {
        for (size_t x = 0; x < image.image.width(); x++) {
            uint8_t pal = image.image[y][x];
            if (palette.colors[pal].a == 0) {
                result[y][x] = processTransparentPixel(image.image, palette, x, y);
            } else {
                result[y][x] = palette.colors[pal];
            }
        }
    }
    return result;
}

Sizei ResourceManager::bitmapSize(std::string_view filename) {
    std::string name = ascii::toLower(filename);
    if (_isMm6)
        name = mm6BitmapName(std::move(name));
    const LodReader &reader = findBitmapsLod(name);
    if (!reader.exists(name)) {
        MM_ERROR("Trying to load non-existent LOD entry '{}'.", reader.displayPath(name));
        return {};
    }
    return lod::decodeImageSize(reader.read(name));
}

RgbaImage ResourceManager::generated(std::string_view filename) {
    _tileGenerator->ensureTile(filename);
    RgbaImage result = png::decode(ufs->read(filename));
    desaturate(result.pixels());
    return result;
}

Sizei ResourceManager::generatedSize() const {
    return _tileGenerator->tileSize();
}

void ResourceManager::addGeneratedTiles(TileTable *table) {
    _tileGenerator->fillTable(table);
}

LodImage ResourceManager::rawIcon(std::string_view filename) {
    std::string name = ascii::toLower(filename);
    for (const auto &patch : _iconsPatchReaders) {
        if (!patch->exists(name))
            continue;
        try {
            return lod::decodeImage(patch->read(name));
        } catch (const std::exception &) {
            // Fall through to lower-priority LOD.
        }
    }
    if (!_iconsLodReader.exists(name)) {
        MM_ERROR("Trying to load non-existent LOD entry '{}'.", _iconsLodReader.displayPath(name));
        return {};
    }
    return lod::decodeImage(_iconsLodReader.read(name));
}

LodImage ResourceManager::rawBitmap(std::string_view filename) {
    std::string name = ascii::toLower(filename);
    if (_isMm6)
        name = mm6BitmapName(std::move(name));
    const LodReader &reader = findBitmapsLod(name);
    if (!reader.exists(name)) {
        MM_ERROR("Trying to load non-existent LOD entry '{}'.", reader.displayPath(name));
        return {};
    }
    return lod::decodeImage(reader.read(name));
}

LodFont ResourceManager::font(std::string_view filename) {
    const LodReader *reader = findIconLod(filename);
    if (!reader)
        reader = &_iconsLodReader;
    return lod::decodeFont(lod::decodeMaybeCompressed(reader->read(filename)));
}

Palette ResourceManager::palette(int paletteId) {
    std::string name = fmt::format("pal{:03}", paletteId);
    const LodReader &reader = findBitmapsLod(name);
    if (!reader.exists(name))
        return Palette::grayscale();

    Palette result = lod::decodePalette(reader.read(name));
    desaturate(result.colors);
    return result;
}

bool ResourceManager::hasSprite(std::string_view filename) const {
    std::string name = ascii::toLower(filename);
    return findSpritesLod(name).exists(name);
}

RgbaImage ResourceManager::sprite(std::string_view filename) {
    std::string name = ascii::toLower(filename);
    const LodReader &reader = findSpritesLod(name);
    if (!reader.exists(name)) {
        MM_ERROR("Trying to load non-existent LOD entry '{}'.", reader.displayPath(name));
        return {};
    }

    bool isHd = _hdSpritesLodReader.isOpen() && _hdSpritesLodReader.exists(name);
    LodSprite sprite = lod::decodeSprite((isHd ? _hdSpritesLodReader : reader).read(name));
    RgbaImage result = RgbaImage::uninitialized(sprite.image.width(), sprite.image.height());
    auto srcPixels = sprite.image.pixels();
    auto dstPixels = result.pixels();
    for (size_t i = 0, size = srcPixels.size(); i < size; i++)
        dstPixels[i] = Color(srcPixels[i], 0, 0, srcPixels[i] == 0 ? 0 : 255);
    return result;
}

Sizei ResourceManager::spriteSize(std::string_view filename) {
    std::string name = ascii::toLower(filename);
    const LodReader &reader = findSpritesLod(name);
    if (!reader.exists(name)) {
        MM_ERROR("Trying to load non-existent LOD entry '{}'.", reader.displayPath(name));
        return {};
    }
    return lod::decodeSpriteSize(reader.read(name));
}

void ResourceManager::desaturate(std::span<Color> colors) const {
    if (fuzzyEquals(_saturation, 1.0f) && fuzzyEquals(_lightness, 1.0f))
        return;

    for (Color &color : colors)
        color = color.toHsvColorf().adjusted(0, _saturation, _lightness).toColor();
}
