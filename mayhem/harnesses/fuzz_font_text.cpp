// Fuzz the engine's font path: STBText::load on a font file (stb_truetype table parsing plus the
// harfbuzz face/font setup), then STBText::createText laying out a fixed mixed-script string
// (SheenBidi runs, harfbuzz shaping, stb_truetype glyph rasterizing into the atlas), set up the
// way UISystem::createText does for a Text component. The input is only the font file; the
// built-in Roboto/Noto faces still close the fallback chain, as in the engine.
#include "engine_init.h"

#include "buffer/InterleavedBuffer.h"
#include "util/STBText.h"

#include <vector>

using namespace doriax;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    fuzzinit::initEngine();
    // stb_truetype's API takes no length (stbtt_GetFontOffsetForIndex / stbtt_InitFont): the caller
    // hands it a buffer holding at least the 12-byte sfnt table directory header, whose tag and
    // numTables stbtt__find_table reads unconditionally. Shorter files are not fonts by that
    // contract. (The engine itself does not check this: an empty or <12-byte font file overreads
    // in STBText::initFace -> stbtt_InitFont; reported in the PR, not fuzzed here, since libFuzzer
    // runs the empty input first and the target would never iterate.)
    if (size < 12) return -1;
    static const std::string path = fuzzinit::scratchPath(".ttf");
    if (!fuzzinit::writeFile(path, data, size)) return 0;

    STBText text;  // fresh per input: atlas, glyph caches and faces start empty
    if (!text.load(path, {}, 16)) return 0;

    InterleavedBuffer buffer;
    buffer.addAttribute(AttributeType::POSITION, 3);
    buffer.addAttribute(AttributeType::TEXCOORD1, 2);
    buffer.setUsage(BufferUsage::DYNAMIC);
    std::vector<uint16_t> indices;
    std::vector<Vector2> charPositions;
    std::vector<CharExtent> charExtents;
    unsigned int width = 0, height = 0;
    // Latin, Arabic (RTL, joining), Hebrew, digits and a line break
    static const std::string sample =
        "Doriax fi Wy 0123\n\xd8\xb3\xd9\x84\xd8\xa7\xd9\x85 \xd7\xa9\xd7\x9c\xd7\x95\xd7\x9d AV!";
    text.createText(sample, &buffer, indices, charPositions, charExtents, width, height,
                    false, false, true, false);
    (void)text.getLineHeight();
    (void)text.getCharWidth('W');
    return 0;
}
