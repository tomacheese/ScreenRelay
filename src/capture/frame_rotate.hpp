#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

/** Pure BGRA frame rotation, free of Windows types so it can be unit tested anywhere. */
namespace frame_rotate {

/** @brief True when the rotation swaps width and height. */
inline bool swaps_dimensions(int clockwise_degrees) {
    return clockwise_degrees == 90 || clockwise_degrees == 270;
}

/**
 * @brief Rotates a 32-bit-per-pixel image clockwise.
 *
 * @param src             Source pixels (@p w x @p h)
 * @param src_stride      Source row pitch in bytes (at least w * 4)
 * @param w               Source width in pixels
 * @param h               Source height in pixels
 * @param clockwise_degrees 0, 90, 180 or 270
 * @param dst             Destination, tightly packed: rotated width * 4 bytes per row,
 *                        so w * h * 4 bytes in total; must not overlap @p src
 * @return false when @p clockwise_degrees is not one of the supported values
 */
inline bool rotate_clockwise(const uint8_t* src, std::size_t src_stride, int w, int h,
                             int clockwise_degrees, uint8_t* dst) {
    const std::size_t uw = static_cast<std::size_t>(w);
    const std::size_t uh = static_cast<std::size_t>(h);
    auto px = [&](std::size_t x, std::size_t y) { return src + y * src_stride + x * 4; };

    switch (clockwise_degrees) {
    case 0:
        for (std::size_t y = 0; y < uh; ++y)
            std::memcpy(dst + y * uw * 4, px(0, y), uw * 4);
        return true;
    case 90:  // source (x, y) lands at (h - 1 - y, x); output is h wide and w tall
        for (std::size_t y = 0; y < uh; ++y)
            for (std::size_t x = 0; x < uw; ++x)
                std::memcpy(dst + (x * uh + (uh - 1 - y)) * 4, px(x, y), 4);
        return true;
    case 180:  // source (x, y) lands at (w - 1 - x, h - 1 - y)
        for (std::size_t y = 0; y < uh; ++y)
            for (std::size_t x = 0; x < uw; ++x)
                std::memcpy(dst + ((uh - 1 - y) * uw + (uw - 1 - x)) * 4, px(x, y), 4);
        return true;
    case 270:  // source (x, y) lands at (y, w - 1 - x); output is h wide and w tall
        for (std::size_t y = 0; y < uh; ++y)
            for (std::size_t x = 0; x < uw; ++x)
                std::memcpy(dst + ((uw - 1 - x) * uh + y) * 4, px(x, y), 4);
        return true;
    default:
        return false;
    }
}

}  // namespace frame_rotate
