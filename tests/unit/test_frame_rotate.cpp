#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
#include "capture/frame_rotate.hpp"
#include "test_utils.hpp"

// 3x2 image, one byte per pixel channel set to the pixel's label so layouts are readable:
//   A B C
//   D E F
// The source rows are padded to 16 bytes; padding is 0xEE and must never reach the output.
static std::vector<uint8_t> make_source(std::size_t stride) {
    const char labels[2][3] = {{'A', 'B', 'C'}, {'D', 'E', 'F'}};
    std::vector<uint8_t> src(stride * 2, 0xEE);
    for (int y = 0; y < 2; ++y)
        for (int x = 0; x < 3; ++x)
            for (int c = 0; c < 4; ++c)
                src[y * stride + x * 4 + c] = static_cast<uint8_t>(labels[y][x]);
    return src;
}

static std::string rotate_to_labels(int degrees) {
    const std::size_t stride = 16;
    auto src = make_source(stride);
    std::vector<uint8_t> dst(3 * 2 * 4, 0);
    VERIFY(frame_rotate::rotate_clockwise(src.data(), stride, 3, 2, degrees, dst.data()));
    std::string out;
    for (std::size_t i = 0; i < dst.size(); i += 4) {
        // All four channels of a pixel must carry the same label.
        VERIFY(dst[i] == dst[i + 1] && dst[i] == dst[i + 2] && dst[i] == dst[i + 3]);
        out.push_back(static_cast<char>(dst[i]));
    }
    return out;
}

/**
 * @brief Tests frame_rotate.
 * @return 0 on success (a failing VERIFY exits with status 1)
 */
int run_frame_rotate_tests() {
    printf("=== Frame Rotate Tests ===\n");

    // Output rows are listed top to bottom.
    VERIFY(rotate_to_labels(0)   == "ABCDEF");
    VERIFY(rotate_to_labels(90)  == "DAEBFC");  // 2 wide, 3 tall
    VERIFY(rotate_to_labels(180) == "FEDCBA");
    VERIFY(rotate_to_labels(270) == "CFBEAD");  // 2 wide, 3 tall
    printf("[PASS] rotate_clockwise lays out 0/90/180/270 exactly\n");

    {
        uint8_t src[4] = {};
        uint8_t dst[4] = {};
        VERIFY(!frame_rotate::rotate_clockwise(src, 4, 1, 1, 45, dst));
        printf("[PASS] rotate_clockwise rejects unsupported angles\n");
    }

    VERIFY(!frame_rotate::swaps_dimensions(0));
    VERIFY(frame_rotate::swaps_dimensions(90));
    VERIFY(!frame_rotate::swaps_dimensions(180));
    VERIFY(frame_rotate::swaps_dimensions(270));
    printf("[PASS] swaps_dimensions is true only for 90 and 270\n");
    return 0;
}
