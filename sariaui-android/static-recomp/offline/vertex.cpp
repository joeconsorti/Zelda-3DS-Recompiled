// SPDX-License-Identifier: GPL-2.0-or-later
// Runs only at build time. Emit one Vulkan compute module per entry point.
// All sixteen output vectors are retained for the draw-specific output map.
#include <fstream>
#include <set>
#include <iostream>
#include <stdexcept>
#include <string>
#include "video_core/shader/embedded_shader.h"
#include "video_core/shader/generator/glsl_shader_decompiler.h"

using namespace Pica::Shader;
namespace {
struct Reader {
    std::ifstream f;
    std::uint64_t base, length;
    auto GetSize() const { return length; }
    std::size_t ReadFile(std::uint64_t pos, std::size_t bytes, u8* dst) {
        if (pos>length || bytes>length-pos) return 0;
        f.clear();
        f.seekg(base+pos);
        f.read(reinterpret_cast<char*>(dst),bytes);
        return f.gcount();
    }
};
std::string indexed(const char* prefix,u32 i) {
    if (i>=16) throw std::runtime_error("Invalid vector register");
    return prefix+std::to_string(i)+"]";
}
unsigned total{};
bool translate(const EmbeddedVertexProgram& v) {
    for (u32 entry=0;entry<v.program.size();++entry) {
        if (!v.entry_points[entry]) continue;
        std::set<u32> inputs;
        const auto glsl=Generator::GLSL::DecompileProgram(v.program,v.swizzles,entry,
            [&](u32 i){inputs.insert(i);return indexed("vin[",i);}, [](u32 i){return indexed("vout[",i);},true);
        if (glsl.empty()) return false;
        const std::string name="vertex_"+std::to_string(total++)+"_"+std::to_string(entry)+".comp";
        // Emit a normal graphics stage as well. Attributes map to their source
        // register numbers and do not pass through a compute staging buffer.
        std::ofstream vertex(name.substr(0,name.size()-4)+"vert");
        vertex<<"#version 450\n";
        for (auto i:inputs)
            vertex<<"layout(location="<<i<<") in vec4 attribute"<<i<<";\n";
        vertex<<R"(
layout(std140,binding=2) uniform Params {
    vec4 f[96];
    uvec4 i[4];
    uint b;
    uint count;
} uniforms;
layout(location=0) out vec4 tint;
layout(location=1) out vec2 uv;
vec4 vin[16], vout[16];
)"<<glsl<<R"(
void main() {
    for (uint i=0u;i<16u;++i) {
        vin[i]=vec4(0.0,0.0,0.0,1.0);
        vout[i]=vec4(0.0,0.0,0.0,1.0);
    }
)";
        for (auto i:inputs) vertex<<"    vin["<<i<<"]=attribute"<<i<<";\n";
        vertex<<R"(
    exec_shader();
    gl_Position=vec4(vout[0].xy,-vout[0].z,vout[0].w);
    tint=vout[1];
    uv=vout[2].xy;
}
)";
        vertex.close();
        if (!vertex) throw std::runtime_error("Writing Vulkan vertex stage failed");
        std::ofstream output(name);
        output<<R"(#version 450
layout(local_size_x=64) in;
layout(std430,binding=0) readonly buffer Input { vec4 inputs[]; };
layout(std430,binding=1) writeonly buffer Output { vec4 outputs[]; };
layout(std140,binding=2) uniform Params {
    vec4 f[96];
    uvec4 i[4];
    uint b;
    uint count;
} uniforms;
vec4 vin[16], vout[16];
)"<<glsl<<R"(
void main() {
    uint id = gl_GlobalInvocationID.x;
    if (id >= uniforms.count) return;
    for (uint i=0u;i<16u;++i) {
        vin[i]=inputs[16u*id+i];
        vout[i]=vec4(0.0,0.0,0.0,1.0);
    }
    exec_shader();
    for (uint i=0u;i<16u;++i) outputs[16u*id+i]=vout[i];
}
)";
        output.close();
        if (!output) throw std::runtime_error("Writing Vulkan source failed");
    }
    return true;
}
}

int main(int argc,char** argv) try {
    if (argc!=2 && argc!=5) throw std::runtime_error("Expected program bundle or RomFS range");
    ShaderScanLog log{stderr};
    if (argc==5) {
        Reader rom{std::ifstream(argv[2],std::ios::binary),std::stoull(argv[3]),std::stoull(argv[4])};
        if (!VisitRomShaders(rom,translate,&log)) throw std::runtime_error("Cannot read RomFS");
    }
    std::ifstream f(argv[1],std::ios::binary);
    if (!f) throw std::runtime_error("No program file");
    while (f.peek()!=EOF) {
        u32 size{};
        if (!f.read(reinterpret_cast<char*>(&size),4) || !size || size>1024*1024)
            throw std::runtime_error("Invalid shader extent");
        std::vector<u8> data(size);
        if (!f.read(reinterpret_cast<char*>(data.data()),size))
            throw std::runtime_error("Short shader program");
        const auto shader=ReadEmbeddedProgram(data,&log);
        if (!shader || !translate(*shader)) throw std::runtime_error("Unsupported vertex program");
    }
    if (log.issues) throw std::runtime_error("Incomplete shader scan, see diagnostics");
    std::cout<<total<<'\n';
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
