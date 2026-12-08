#pragma once
// Small image codec used by the GUI and 3D modules (no external libraries).
//   load: PNG, JPEG (baseline), BMP, TGA, PPM/PGM        write: PNG
#include <cstdint>
#include <string>
#include <vector>

namespace cxi_image {

struct Image {
    int w = 0, h = 0;
    std::vector<uint32_t> px;   // 0xAARRGGBB, not premultiplied
};

// Returns false and sets `err` when the file cannot be decoded.
bool load(const std::string& path, Image& out, std::string& err);
bool decode(const std::vector<uint8_t>& data, Image& out, std::string& err);
bool writePng(const std::string& path, const uint32_t* argb, int w, int h);

}  // namespace cxi_image
