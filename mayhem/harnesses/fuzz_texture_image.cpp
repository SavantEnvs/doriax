// Fuzz TextureData::loadTextureFromMemory: the engine's image loader (stb_image PNG/JPEG/BMP/TGA/
// HDR/GIF/PSD/PNM decoding plus the channel/format conversion done by TextureData, and the
// nanosvg path when the bytes look like SVG).
#include "engine_init.h"
#include "texture/TextureData.h"

#include <cstdint>
#include <vector>

using namespace doriax;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    fuzzinit::initEngine();  // Log and file access go through the System instance
    if (size == 0) return -1;
    std::vector<unsigned char> buf(data, data + size);
    TextureData td;
    if (td.loadTextureFromMemory(buf.data(), (unsigned int)buf.size())) {
        (void)td.hasAlpha();
        (void)td.isTransparent();
    }
    return 0;
}
