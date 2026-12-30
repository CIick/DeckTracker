#include "picture.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <numbers>
#include <stdexcept>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_TGA
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#include <stb_image.h>

using Colour = std::array<std::uint8_t, 4>;

static std::array<Colour, 4> palette(const std::uint8_t *block, bool may_be_clear)
{
    std::uint16_t ends[2];
    std::memcpy(ends, block, 4);
    std::array<Colour, 4> colours{};
    for (int i = 0; i < 2; ++i)
    {
        const int red = ends[i] >> 11, green = ends[i] >> 5 & 63, blue = ends[i] & 31;
        colours[i] = {static_cast<std::uint8_t>(red << 3 | red >> 2), static_cast<std::uint8_t>(green << 2 | green >> 4),
                      static_cast<std::uint8_t>(blue << 3 | blue >> 2), 255};
    }
    const bool four = !may_be_clear || ends[0] > ends[1];
    for (int band = 0; band < 3; ++band)
    {
        const int a = colours[0][band], b = colours[1][band];
        colours[2][band] = static_cast<std::uint8_t>(four ? (2 * a + b) / 3 : (a + b) / 2);
        colours[3][band] = static_cast<std::uint8_t>(four ? (a + 2 * b) / 3 : 0);
    }
    colours[2][3] = 255;
    colours[3][3] = four ? 255 : 0;
    return colours;
}

// The three ways of packing 4x4 pixels that the game uses
static Picture read_dds(std::string_view file)
{
    constexpr std::size_t header = 128;
    if (file.size() < header)
        throw std::runtime_error("a picture is damaged");
    const auto *bytes = reinterpret_cast<const std::uint8_t *>(file.data());
    std::uint32_t height, width;
    std::memcpy(&height, bytes + 12, 4);
    std::memcpy(&width, bytes + 16, 4);
    const std::string_view kind = file.substr(84, 4);
    const int version = kind == "DXT1" ? 1 : kind == "DXT3" ? 3 : kind == "DXT5" ? 5 : 0;
    const std::size_t block_size = version == 1 ? 8 : 16;
    if (!version || !width || !height || width > 8192 || height > 8192 ||
        file.size() < header + block_size * ((width + 3) / 4) * ((height + 3) / 4))
        throw std::runtime_error("a picture of an unknown kind");

    Picture result(static_cast<int>(width), static_cast<int>(height));
    const std::uint8_t *block = bytes + header;
    for (int top = 0; top < result.height; top += 4)
        for (int left = 0; left < result.width; left += 4, block += block_size)
        {
            const std::uint8_t *colour = version == 1 ? block : block + 8;
            const auto colours = palette(colour, version == 1);
            std::uint32_t choice;
            std::memcpy(&choice, colour + 4, 4);
            std::uint64_t cover = 0;
            std::array<std::uint8_t, 8> covers{};
            if (version == 3)
                std::memcpy(&cover, block, 8);
            else if (version == 5)
            {
                std::memcpy(&cover, block + 2, 6);
                const int a = block[0], b = block[1];
                covers = {block[0], block[1]};
                for (int i = 1; i <= 6; ++i)
                    covers[i + 1] = static_cast<std::uint8_t>(a > b    ? ((7 - i) * a + i * b) / 7
                                                              : i <= 4 ? ((5 - i) * a + i * b) / 5
                                                                       : (i == 6 ? 255 : 0));
            }
            for (int i = 0; i < 16; ++i)
            {
                const int x = left + i % 4, y = top + i / 4;
                if (x >= result.width || y >= result.height)
                    continue;
                Colour pixel = colours[choice >> 2 * i & 3];
                if (version == 3)
                    pixel[3] = static_cast<std::uint8_t>((cover >> 4 * i & 15) * 17);
                else if (version == 5)
                    pixel[3] = covers[cover >> 3 * i & 7];
                std::memcpy(result.at(x, y), pixel.data(), 4);
            }
        }
    return result;
}

Picture read_picture(std::string_view file)
{
    if (file.starts_with("DDS "))
        return read_dds(file);
    int width, height, bands;
    stbi_uc *pixels = stbi_load_from_memory(reinterpret_cast<const stbi_uc *>(file.data()), static_cast<int>(file.size()),
                                            &width, &height, &bands, 4);
    if (!pixels)
        throw std::runtime_error("a picture of an unknown kind");
    Picture result(width, height);
    std::memcpy(result.pixels.data(), pixels, result.pixels.size());
    stbi_image_free(pixels);
    return result;
}

Picture Picture::crop(int left, int top, int right, int bottom) const
{
    left = std::clamp(left, 0, width), right = std::clamp(right, left, width);
    top = std::clamp(top, 0, height), bottom = std::clamp(bottom, top, height);
    if (left == right || top == bottom)
        throw std::runtime_error("a picture is smaller than expected");
    Picture result(right - left, bottom - top);
    for (int y = 0; y < result.height; ++y)
        std::memcpy(result.at(0, y), at(left, top + y), std::size_t{4} * result.width);
    return result;
}

Picture Picture::crop_to_content() const
{
    int left = width, top = height, right = 0, bottom = 0;
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            if (at(x, y)[3])
            {
                left = std::min(left, x), right = std::max(right, x + 1);
                top = std::min(top, y), bottom = std::max(bottom, y + 1);
            }
    return crop(left, top, right, bottom);
}

// One direction of a resize: how much each old pixel counts towards each new one.
struct Share
{
    int first;
    std::vector<double> weights;
};

static std::vector<Share> shares(int before, int after)
{
    const auto lanczos = [](double x) {
        const auto sinc = [](double v) { return v == 0 ? 1.0 : std::sin(v * std::numbers::pi) / (v * std::numbers::pi); };
        return x > -3 && x < 3 ? sinc(x) * sinc(x / 3) : 0.0;
    };
    const double scale = static_cast<double>(before) / after, wide = std::max(scale, 1.0), reach = 3 * wide;
    std::vector<Share> result(after);
    for (int i = 0; i < after; ++i)
    {
        const double centre = (i + 0.5) * scale;
        const int first = std::max(0, static_cast<int>(centre - reach + 0.5));
        const int last = std::min(before, static_cast<int>(centre + reach + 0.5));
        double sum = 0;
        result[i].first = first;
        for (int j = first; j < last; ++j)
        {
            result[i].weights.push_back(lanczos((j + 0.5 - centre) / wide));
            sum += result[i].weights.back();
        }
        for (double &weight : result[i].weights)
            weight /= sum;
    }
    return result;
}

static std::uint8_t to_byte(double value) { return static_cast<std::uint8_t>(std::clamp(value + 0.5, 0.0, 255.0)); }

Picture Picture::resize(int new_width, int new_height) const
{
    // Colours count by their cover, so that see-through pixels do not bleed into the edges.
    Picture from = *this;
    for (std::size_t i = 0; i < from.pixels.size(); i += 4)
        for (int band = 0; band < 3; ++band)
            from.pixels[i + band] = static_cast<std::uint8_t>((from.pixels[i + band] * from.pixels[i + 3] + 127) / 255);

    Picture across(new_width, height), result(new_width, new_height);
    const auto columns = shares(width, new_width), rows = shares(height, new_height);
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < new_width; ++x)
            for (int band = 0; band < 4; ++band)
            {
                double sum = 0;
                for (std::size_t i = 0; i < columns[x].weights.size(); ++i)
                    sum += columns[x].weights[i] * from.at(columns[x].first + static_cast<int>(i), y)[band];
                across.at(x, y)[band] = to_byte(sum);
            }
    for (int y = 0; y < new_height; ++y)
        for (int x = 0; x < new_width; ++x)
        {
            std::uint8_t *pixel = result.at(x, y);
            for (int band = 0; band < 4; ++band)
            {
                double sum = 0;
                for (std::size_t i = 0; i < rows[y].weights.size(); ++i)
                    sum += rows[y].weights[i] * across.at(x, rows[y].first + static_cast<int>(i))[band];
                pixel[band] = to_byte(sum);
            }
            if (pixel[3])
                for (int band = 0; band < 3; ++band)
                    pixel[band] = static_cast<std::uint8_t>(std::min(255, pixel[band] * 255 / pixel[3]));
        }
    return result;
}

Picture Picture::shrink_to_fit(int side) const
{
    if (width <= side && height <= side)
        return *this;
    const double scale = static_cast<double>(side) / std::max(width, height);
    return resize(std::max(1, static_cast<int>(std::lround(width * scale))), std::max(1, static_cast<int>(std::lround(height * scale))));
}

void Picture::draw(const Picture &other, int left, int top)
{
    for (int y = 0; y < other.height; ++y)
        for (int x = 0; x < other.width; ++x)
        {
            const std::uint8_t *over = other.at(x, y);
            std::uint8_t *under = at(left + x, top + y);
            const double cover = over[3] / 255.0, below = under[3] / 255.0 * (1 - cover), both = cover + below;
            if (over[3] == 0)
                continue;
            for (int band = 0; band < 3; ++band)
                under[band] = to_byte((over[band] * cover + under[band] * below) / both);
            under[3] = to_byte(both * 255);
        }
}
