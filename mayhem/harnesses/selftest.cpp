// Known-answer checks for the code the fuzz targets reach, built with the project's normal
// flags and run by mayhem/test.sh. Each check prints "PASS <name>" or "FAIL <name>: <why>".
#include "engine_init.h"

#include "Scene.h"
#include "object/Model.h"
#include "component/MeshComponent.h"
#include "pool/ModelPool.h"
#include "pool/TexturePool.h"
#include "texture/TextureData.h"
#include "shader/ShaderDataSerializer.h"

#include <cstring>
#include <string>
#include <vector>

using namespace doriax;

static int failures = 0;

static void check(const char* name, bool ok, const std::string& why) {
    if (ok) printf("PASS %s\n", name);
    else { printf("FAIL %s: %s\n", name, why.c_str()); failures++; }
}

static int objVertexCount(const std::string& text, bool& loaded) {
    std::string path = fuzzinit::scratchPath(".obj");
    fuzzinit::writeFile(path, (const uint8_t*)text.data(), text.size());
    int count = -1;
    {
        Scene scene;
        Model model(&scene);
        loaded = model.loadModel(path);
        if (loaded) count = (int)model.getComponent<MeshComponent>().buffer.getCount();
    }
    ModelPool::clear();
    TexturePool::clear();
    remove(path.c_str());
    return count;
}

static ShaderData sampleShader() {
    ShaderData sd;
    sd.lang = ShaderLang::GLSL;
    sd.version = 330;
    sd.es = false;
    sd.flags = ShaderFlag_Unlit | ShaderFlag_VertexColor;
    ShaderStage vs;
    vs.type = ShaderStageType::VERTEX;
    vs.name = "main_vs";
    vs.source = "void main(){ gl_Position = vec4(a_position, 1.0); }";
    vs.attributes.push_back({"a_position", "POSITION", 0, 0, ShaderVertexType::FLOAT3});
    ShaderUniformBlock ub;
    ub.name = "u_vs_params"; ub.instName = "params"; ub.set = 0; ub.binding = 1; ub.slot = 2;
    ub.sizeBytes = 64; ub.flattened = false;
    ub.uniforms.push_back({"mvp", ShaderUniformType::MAT4, 1, 0});
    vs.uniformblocks.push_back(ub);
    ShaderStage fs;
    fs.type = ShaderStageType::FRAGMENT;
    fs.name = "main_fs";
    fs.source = "void main(){ frag = vec4(1.0); }";
    sd.stages.push_back(vs);
    sd.stages.push_back(fs);
    ShaderParameterInfo p;
    p.member = "tint"; p.name = "Tint"; p.defaultValue = Vector4(1.0f, 0.5f, 0.25f, 1.0f);
    sd.parameters.push_back(p);
    return sd;
}

int main(int argc, char** argv) {
    fuzzinit::initEngine();

    // `doriax_selftest --write-sdat <file>` writes the sample shader as .sdat (seed generation)
    if (argc == 3 && std::string(argv[1]) == "--write-sdat") {
        return ShaderDataSerializer::writeToFile(argv[2], 0x1234abcdULL, sampleShader()) ? 0 : 1;
    }

    {   // .sdat write/read round trip keeps every field
        ShaderData in = sampleShader();
        std::vector<unsigned char> bytes;
        std::string err;
        bool ok = ShaderDataSerializer::writeToBytes(bytes, 0x1234abcdULL, in, &err);
        ShaderData out;
        bool rd = ok && ShaderDataSerializer::readFromBytes(bytes, 0x1234abcdULL, out, &err);
        bool good = rd && out.version == 330 && out.lang == ShaderLang::GLSL && out.stages.size() == 2 &&
                    out.flags == in.flags && out.stages[0].name == "main_vs" &&
                    out.stages[0].source == in.stages[0].source &&
                    out.stages[0].attributes.size() == 1 && out.stages[0].attributes[0].semanticName == "POSITION" &&
                    out.stages[0].uniformblocks.size() == 1 && out.stages[0].uniformblocks[0].sizeBytes == 64 &&
                    out.stages[0].uniformblocks[0].uniforms.size() == 1 &&
                    out.stages[0].uniformblocks[0].uniforms[0].name == "mvp" &&
                    out.stages[1].type == ShaderStageType::FRAGMENT && out.parameters.size() == 1 &&
                    out.parameters[0].member == "tint" && out.parameters[0].defaultValue.y == 0.5f;
        check("sdat_roundtrip", good, "write=" + std::to_string(ok) + " read=" + std::to_string(rd) + " " + err);
        ShaderData other;
        check("sdat_key_mismatch", !ShaderDataSerializer::readFromBytes(bytes, 0x99ULL, other, &err), "wrong key accepted");
        std::vector<unsigned char> cut(bytes.begin(), bytes.begin() + bytes.size() / 2);
        check("sdat_truncated", !ShaderDataSerializer::readFromBytes(cut, 0x1234abcdULL, other, &err), "truncated file accepted");
    }

    {   // two triangles with full v/vt/vn indices
        bool ok = false;
        int n = objVertexCount(
            "v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nvt 0 0\nvt 1 0\nvt 1 1\nvt 0 1\nvn 0 0 1\n"
            "f 1/1/1 2/2/1 3/3/1\nf 1/1/1 3/3/1 4/4/1\n", ok);
        check("obj_quad", ok && n == 6, "loaded=" + std::to_string(ok) + " vertices=" + std::to_string(n));
    }
    {   // faces missing UVs or normals (upstream 4ff38d0a59)
        bool ok = false;
        int n = objVertexCount("v 0 0 0\nv 1 0 0\nv 1 1 0\nvn 0 0 1\nf 1//1 2//1 3//1\nf 1 2 3\n", ok);
        check("obj_missing_uv_normal", ok && n == 6, "loaded=" + std::to_string(ok) + " vertices=" + std::to_string(n));
    }
    {   // a single triangle without UVs or normals
        bool ok = false;
        int n = objVertexCount("v 0 0 0\nv 1 0 0\nv 1 1 0\nf 1 2 3\n", ok);
        check("obj_triangle", ok && n == 3, "loaded=" + std::to_string(ok) + " vertices=" + std::to_string(n));
    }
    {   // 2x2 binary PPM: known pixels
        std::string ppm = "P6\n2 2\n255\n";
        const unsigned char px[12] = {255,0,0, 0,255,0, 0,0,255, 10,20,30};
        ppm.append((const char*)px, 12);
        std::vector<unsigned char> buf(ppm.begin(), ppm.end());
        TextureData td;
        bool ok = td.loadTextureFromMemory(buf.data(), buf.size());
        std::string why = "loaded=" + std::to_string(ok);
        bool good = ok && td.getWidth() == 2 && td.getHeight() == 2;
        if (ok) {
            why += " w=" + std::to_string(td.getWidth()) + " h=" + std::to_string(td.getHeight()) +
                   " ch=" + std::to_string(td.getChannels());
            const unsigned char* d = (const unsigned char*)td.getData();
            int ch = td.getChannels();
            good = good && d && ch >= 3 && d[0] == 255 && d[1] == 0 && d[ch + 1] == 255 &&
                   d[3 * ch] == 10 && d[3 * ch + 1] == 20 && d[3 * ch + 2] == 30;
        }
        check("ppm_pixels", good, why);
    }
    {   // SVG: a 4x2 red rectangle
        std::string svg = "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"4\" height=\"2\">"
                          "<rect x=\"0\" y=\"0\" width=\"4\" height=\"2\" fill=\"#ff0000\"/></svg>";
        std::vector<unsigned char> buf(svg.begin(), svg.end());
        TextureData td;
        bool ok = td.loadTextureFromMemory(buf.data(), buf.size());  // sniffed as SVG
        std::string why = "loaded=" + std::to_string(ok);
        bool good = ok && td.getWidth() == 4 && td.getHeight() == 2;
        if (ok) {
            why += " w=" + std::to_string(td.getWidth()) + " h=" + std::to_string(td.getHeight());
            const unsigned char* d = (const unsigned char*)td.getData();
            good = good && d && d[0] == 255 && d[1] == 0 && d[2] == 0;
        }
        check("svg_rect", good, why);
    }
    {   // garbage is rejected
        unsigned char junk[16] = {1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16};
        TextureData td;
        check("image_reject_garbage", !td.loadTextureFromMemory(junk, sizeof(junk)), "garbage decoded");
    }
    printf("selftest: %d failure(s)\n", failures);
    return failures ? 1 : 0;
}
