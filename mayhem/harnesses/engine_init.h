// Shared setup for the doriax fuzz harnesses: start the engine once (headless build, dummy
// graphics backend) with synchronous asset loading, and give each input a scratch file with
// the extension the engine dispatches on (Model::loadModel picks the loader by extension).
#pragma once

#include "Engine.h"
#include "System.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <unistd.h>

namespace fuzzinit {

class FuzzSystem : public doriax::System {
public:
    int getScreenWidth() override { return 960; }
    int getScreenHeight() override { return 540; }
    std::string getAssetPath() override { return ""; }
    std::string getUserDataPath() override { return "."; }
    std::string getLuaPath() override { return "lua"; }
};

inline void initEngine() {
    static bool done = false;
    if (done) return;
    done = true;
    static char arg0[] = "fuzz";
    static char* argv[] = {arg0, nullptr};
    doriax::Engine::systemInit(1, argv, new FuzzSystem());
    doriax::Engine::systemViewLoaded();
    doriax::Engine::systemViewChanged();
    doriax::Engine::setAsyncLoading(false);
}

// Scratch path under $TMPDIR (fallback /tmp), unique per process, fixed per run.
inline std::string scratchPath(const char* ext) {
    const char* tmp = getenv("TMPDIR");
    if (!tmp || !*tmp) tmp = "/tmp";
    return std::string(tmp) + "/doriax-fuzz-" + std::to_string(getpid()) + ext;
}

inline bool writeFile(const std::string& path, const uint8_t* data, size_t size) {
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) return false;
    bool ok = fwrite(data, 1, size, f) == size;
    ok = (fclose(f) == 0) && ok;
    return ok;
}

} // namespace fuzzinit
