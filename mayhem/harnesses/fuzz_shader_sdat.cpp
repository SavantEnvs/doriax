// Fuzz ShaderDataSerializer::readFromBytes: the binary compiled-shader (.sdat) reader used by
// ShaderPool, then validate() and a write/read round trip of what it accepted.
#include "engine_init.h"
#include "shader/ShaderDataSerializer.h"

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

using namespace doriax;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    fuzzinit::initEngine();  // Log and file access go through the System instance
    // The caller always knows the shader key it asks for (ShaderPool derives it from the shader
    // type and properties) and the reader rejects any other; the file stores it at offset 8
    // after magic+version, so use that key to get past the lookup and reach the payload parser.
    uint64_t key = 0;
    if (size >= 16) memcpy(&key, data + 8, sizeof(key));
    std::vector<unsigned char> bytes(data, data + size);
    ShaderData sd;
    std::string err;
    if (!ShaderDataSerializer::readFromBytes(bytes, key, sd, &err)) return 0;
    if (!ShaderDataSerializer::validate(sd, &err)) return 0;
    std::vector<unsigned char> out;
    if (ShaderDataSerializer::writeToBytes(out, key, sd, &err)) {
        ShaderData again;
        ShaderDataSerializer::readFromBytes(out, key, again, &err);
    }
    return 0;
}
