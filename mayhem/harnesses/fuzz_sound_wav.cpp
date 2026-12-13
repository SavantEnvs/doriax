// Fuzz the engine's sound loader: SoundPool::loadFromFile with synchronous loading reads the
// file and decodes it with SoLoud::Wav::loadMem, which sniffs the content and runs the vendored
// dr_wav, dr_flac, dr_mp3 or stb_vorbis decoder. SoLoud is built and linked into the engine in
// the headless build too (engine/CMakeLists.txt adds libs/soloud unconditionally).
#include "engine_init.h"

#include "pool/SoundPool.h"
#include "soloud_wav.h"

using namespace doriax;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    fuzzinit::initEngine();
    static const std::string path = fuzzinit::scratchPath(".wav");
    if (!fuzzinit::writeFile(path, data, size)) return 0;
    SoundLoadResult r = SoundPool::loadFromFile(path, path);
    if (r.state == ResourceLoadState::Finished && r.data) {
        (void)r.data->getLength();
    }
    // SoundPool caches loaded sounds and failed ids by name: reset so each input stands alone.
    SoundPool::clear();
    return 0;
}
