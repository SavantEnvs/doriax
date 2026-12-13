// Fuzz Model::loadModel on a gltf file: the engine's public model loader, which picks
// MeshSystem::loadGLTF by the file extension and parses it with the vendored
// tinygltf into mesh buffers, materials, skins, animations, morph targets...
#include "engine_init.h"

#include <cstring>

#include "Scene.h"
#include "object/Model.h"
#include "pool/ModelPool.h"
#include "pool/TexturePool.h"

using namespace doriax;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    fuzzinit::initEngine();
    // MeshSystem::loadGLTFFile picks the binary (.glb) or JSON (.gltf) reader by extension; name
    // the file the way it would be saved: .glb when it carries the GLB magic, .gltf otherwise.
    static const std::string glbPath = fuzzinit::scratchPath(".glb");
    static const std::string gltfPath = fuzzinit::scratchPath(".gltf");
    const bool isGlb = size >= 4 && memcmp(data, "glTF", 4) == 0;
    const std::string& path = isGlb ? glbPath : gltfPath;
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
