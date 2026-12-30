#pragma once
#include <cstdint>
#include <string_view>
#include <vector>

// A picture in memory: four bytes a pixel, red, green, blue and cover.
struct Picture
{
    int width = 0, height = 0;
    std::vector<std::uint8_t> pixels;

    Picture() = default;
    Picture(int width, int height) : width(width), height(height), pixels(std::size_t{4} * width * height) {}

    std::uint8_t *at(int x, int y) { return &pixels[std::size_t{4} * (y * width + x)]; }
    const std::uint8_t *at(int x, int y) const { return &pixels[std::size_t{4} * (y * width + x)]; }

    Picture crop(int left, int top, int right, int bottom) const;
    Picture crop_to_content() const;          // cuts away see-through edges
    Picture resize(int width, int height) const; // smooth, by the Lanczos filter
    Picture shrink_to_fit(int side) const;    // keeps the shape, and never grows
    void draw(const Picture &other, int left, int top); // over this one
};

// From a DDS, PNG, TGA or JPEG file; throws std::runtime_error.
Picture read_picture(std::string_view file);
