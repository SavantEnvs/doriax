// Fuzz Model::loadModel on a obj file: the engine's public model loader, which picks
// MeshSystem::loadOBJ by the file extension and parses it with the vendored
// tinyobjloader into mesh buffers, materials...
#include "engine_init.h"

#include "Scene.h"
#include "object/Model.h"
#include "pool/ModelPool.h"
#include "pool/TexturePool.h"

using namespace doriax;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    fuzzinit::initEngine();
    static const std::string path = fuzzinit::scratchPath(".obj");
    if (!fuzzinit::writeFile(path, data, size)) return 0;
    {
        Scene scene;
        Model model(&scene);
        model.loadModel(path);
    }
    // ModelPool/TexturePool cache parsed files by name: reset so each input stands alone.
    ModelPool::clear();
    TexturePool::clear();
    return 0;
}
