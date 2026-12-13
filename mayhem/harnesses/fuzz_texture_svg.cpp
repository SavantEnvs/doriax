// Fuzz TextureData::loadTextureFromFile on a .svg file: the extension routes it to the nanosvg
// parser and rasterizer (TextureData::loadSvgTexture), whatever the content looks like.
#include "engine_init.h"

#include "texture/TextureData.h"

using namespace doriax;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    fuzzinit::initEngine();
    static const std::string path = fuzzinit::scratchPath(".svg");
    if (!fuzzinit::writeFile(path, data, size)) return 0;
    TextureData td;
    td.loadTextureFromFile(path.c_str());
    return 0;
}
