#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <execution>
#include <ranges>

namespace types {

union RGB {
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpedantic"
    // Ignore anonymous struct issues
    struct {
        uint8_t r, g, b;
    };
#pragma GCC diagnostic pop
    std::array<uint8_t, 3> colours;

    // bool operator==(const RGB& other) const = default;
    bool operator==(const RGB& other) const {
        return (r == other.r) && (g == other.g) && (b == other.b);
    }
};

struct Style {
    RGB fg;
    RGB bg;
    bool bold{false};

    bool operator==(const Style& other) const = default;
};

// One terminal cell, printed as an upper half block so it shows two pixels stacked vertically:
// style.fg is the top pixel and style.bg the bottom one
struct Cell {
    Style style;

    bool operator==(const Cell& other) const = default;
};

// A light is used for positive lighting, think adding light sources on top of each other.
struct Light {
    // rgb is stored premultiplied by alpha
    Light(RGB rgb, uint8_t alpha) {
        rgb_premultiplied.r = rgb.r * double(alpha) / 255 + 0.5;
        rgb_premultiplied.g = rgb.g * double(alpha) / 255 + 0.5;
        rgb_premultiplied.b = rgb.b * double(alpha) / 255 + 0.5;
    }

    // default construct everything to 0
    Light() : rgb_premultiplied{}, alpha{} {}

    bool operator==(const Light& other) const = default;

    // blend another light together with this lilght
    // this is a process where order of addition doesn't matter
    void blend(Light other) {
        // Simple saturated addition
        for (size_t i{}; i < rgb_premultiplied.colours.size(); ++i) {
            rgb_premultiplied.colours[i] = static_cast<uint8_t>(std::min(
                255, int(rgb_premultiplied.colours[i]) + other.rgb_premultiplied.colours[i]));
        }
        alpha = static_cast<uint8_t>(std::min(255, int(alpha) + other.alpha));
    }

    // apply this light onto a cell
    void apply_on(Cell& cell) const {
        // Simple saturated addition
        for (size_t i{}; i < rgb_premultiplied.colours.size(); ++i) {
            cell.style.bg.colours[i] = static_cast<uint8_t>(
                std::min(255, int(rgb_premultiplied.colours[i]) + cell.style.bg.colours[i]));
            cell.style.fg.colours[i] = static_cast<uint8_t>(
                std::min(255, int(rgb_premultiplied.colours[i]) + cell.style.fg.colours[i]));
        }
    }

    // shouldn't really be called, lilght is only for blending or applying on cells
    RGB get_premultiplied_rgb() const { return rgb_premultiplied; }

   private:
    RGB rgb_premultiplied{};
    uint8_t alpha{};
};

// A tone shift is used to push a colour towards another one
// E.g. Make everything more dark or give a light orange shift
// Works not additively but through multiplication (lerp)
struct ToneShift {
    RGB tone{};  // The tone for moving towards
    // need to enforce that accumulated weight gets set to be same as shift strength at startup
    ToneShift(RGB tone, uint8_t shift_strength) :
            tone{tone},
            shift_strength{shift_strength},
            accumulated_weight{shift_strength},
            weighted_tone_sum{uint32_t(uint16_t(tone.r) * shift_strength),
                            uint32_t(uint16_t(tone.g) * shift_strength),
                            uint32_t(uint16_t(tone.b) * shift_strength)} {}

    bool operator==(const ToneShift& other) const = default;

    // get a copy of tone
    RGB get_tone() const { return tone; }
    uint8_t get_shift_strength() const { return shift_strength; }
    uint32_t get_accumulated_weight() const { return accumulated_weight; }

    // blend two tone shifts together
    void blend(ToneShift other) {
        if (other.shift_strength == 0) {
            return;  // not going to be shifting anything
        }

        for (size_t i{}; i < weighted_tone_sum.size(); ++i) {
            weighted_tone_sum[i] += other.weighted_tone_sum[i];
        }
        accumulated_weight += other.accumulated_weight;

        for (size_t i{}; i < tone.colours.size(); ++i) {
            tone.colours[i] = static_cast<uint8_t>((weighted_tone_sum[i] + accumulated_weight / 2) /
                                                   accumulated_weight);
        }

        shift_strength = int(shift_strength) + int(other.shift_strength) -
                        (int(shift_strength) * int(other.shift_strength) + 127) / 255;
    }

    void apply_on(Cell& cell) const {
        for (size_t i{}; i < tone.colours.size(); ++i) {
            int w = tone.colours[i];  // wanted colour

            // do lerp to get the new cell colour, from the old shifted towards the wanted. Add 127
            // so that outputs are rounded to closest int effectively not just up/down.
            int c_1 = cell.style.fg.colours[i];  // current foreground colour
            cell.style.fg.colours[i] =
                (c_1 * (255 - shift_strength) + w * shift_strength + 127) / 255;

            int c_2 = cell.style.bg.colours[i];  // current background colour
            cell.style.bg.colours[i] =
                (c_2 * (255 - shift_strength) + w * shift_strength + 127) / 255;
        }
    }

   private:
    uint8_t shift_strength{};  // 255 strength would set them as the same, 0 would do nothing
    uint32_t accumulated_weight{};
    std::array<uint32_t, 3> weighted_tone_sum{};
};

// Viewer of the screen
struct Camera {
    int x;
    int y;
};

struct GridLocation {
    size_t x;
    size_t y;

    bool operator==(const GridLocation& other) const = default;
};

}  // namespace types
