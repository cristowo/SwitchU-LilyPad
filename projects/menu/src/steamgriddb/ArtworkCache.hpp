#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace steamgriddb::artwork {

struct DecodedImage {
    std::vector<std::uint8_t> rgba;
    int width = 0;
    int height = 0;
};

// focusX/focusY: cover-crop anchor in [0,1] (0.5 = center). Values <0.5 bias
// toward the left/top of the source when the fill crop has leftover on that axis.
// zoom >= 1 multiplies the fill/fit scale (1 = normal).
DecodedImage decode(const std::string& source, int outputWidth, int outputHeight,
                    bool fill, float focusX = 0.5f, float focusY = 0.5f,
                    float zoom = 1.f);
bool prepare(const std::string& source, int outputWidth, int outputHeight, bool fill,
             float focusX = 0.5f, float focusY = 0.5f, float zoom = 1.f);
void remove(const std::string& source, int outputWidth, int outputHeight);

// That crop as HOME shows it, blurred and compressed for the GPU (CoverStore.hpp),
// beside it: where, and of which picture and blur it is. Stamp 0: no picture.
struct Baked {
    std::string path;
    std::uint64_t stamp = 0;
};
Baked bakedOf(const std::string& source, int outputWidth, int outputHeight, int blur, bool fill,
              float focusX, float focusY, float zoom);

// Scale to fit inside maxWidth×maxHeight (no letterbox). Cache key is
// source.fit{maxW}x{maxH}.rgba-cache; payload size is the tight output.
DecodedImage decodeFit(const std::string& source, int maxWidth, int maxHeight);
bool prepareFit(const std::string& source, int maxWidth, int maxHeight);
void removeFit(const std::string& source, int maxWidth, int maxHeight);

} // namespace steamgriddb::artwork
