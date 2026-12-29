#pragma once

#include <string>
#include <memory>
#include <optional>

#include "Engine/Graphics/Renderer/TextureRenderId.h"

#include "Library/Geometry/Size.h"
#include "Library/Image/Image.h"
#include "Library/Image/Palette.h"

class ImageLoader;

class GraphicsImage {
 public:
    static std::unique_ptr<GraphicsImage> Create(RgbaImage image);
    static std::unique_ptr<GraphicsImage> Create(int width, int height);
    static std::unique_ptr<GraphicsImage> Create(Sizei size);
    static std::unique_ptr<GraphicsImage> Create(std::unique_ptr<ImageLoader> loader);

    ~GraphicsImage();

    int width();
    int height();
    Sizei size();

    /**
     * @return                          Pixels of the image. HD images have a multiple of `size()`.
     */
    RgbaImage &rgba();

    /**
     * @return                          Number of rows above the first visible pixel, on the scale of `size()`.
     */
    int emptyTopRows();

    const std::string &name();

    [[nodiscard]] TextureRenderId renderId();
    void releaseRenderId();

 private:
    GraphicsImage();

 private:
    std::string _name;
    std::unique_ptr<ImageLoader> _loader;
    std::optional<Sizei> _size; // From the loader's loadSize(), or from the image if there is no loader.
    std::optional<RgbaImage> _rgba; // Empty image if the loader failed.
    std::optional<int> _emptyTopRows;
    TextureRenderId _renderId;
};
