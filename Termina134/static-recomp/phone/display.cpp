// SPDX-License-Identifier: GPL-2.0-or-later
#include <EGL/egl.h>
#include <GLES3/gl31.h>
#include <cstring>
#include "draw.hpp"
namespace saria {
namespace {
// Dedicated offscreen context for the startup transfer. This runs only on
// the preparation worker and never changes a view's rendering context.
constexpr char shader[]=R"(#version 310 es
layout(local_size_x=8,local_size_y=8) in;
layout(std430,binding=0) readonly buffer Source {uint src[];};
layout(std430,binding=1) writeonly buffer Destination {uint dst[];};
void main() {
    uint x=gl_GlobalInvocationID.x*2u,y=gl_GlobalInvocationID.y;
    uint i=((y/8u)*16u+x/8u)*64u;
    for(uint k=0u;k<3u;k++)
        i|=(((x>>k)&1u)|(((y>>k)&1u)<<1u))<<(2u*k);
    dst[y*64u+x/2u]=src[i/2u];
})";
struct Compute {
    EGLDisplay display=EGL_NO_DISPLAY;
    EGLSurface surface=EGL_NO_SURFACE;
    EGLContext context=EGL_NO_CONTEXT;
    GLuint program{},buffers[2]{};
    bool init(bool compute=true) {
        display=eglGetDisplay(EGL_DEFAULT_DISPLAY);
        if(display==EGL_NO_DISPLAY||!eglInitialize(display,nullptr,nullptr))return false;
        const EGLint attrs[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,0x40,EGL_NONE};
        EGLConfig config;EGLint count;
        if(!eglChooseConfig(display,attrs,&config,1,&count)||count!=1)return false;
        const EGLint dims[]={EGL_WIDTH,1,EGL_HEIGHT,1,EGL_NONE};
        const EGLint version[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};
        surface=eglCreatePbufferSurface(display,config,dims);
        context=eglCreateContext(display,config,EGL_NO_CONTEXT,version);
        if(!context||!surface||!eglMakeCurrent(display,surface,surface,context))return false;
        if(!compute)return true;
        GLuint cs=glCreateShader(GL_COMPUTE_SHADER);
        const char* source=shader;
        glShaderSource(cs,1,&source,nullptr);
        glCompileShader(cs);
        program=glCreateProgram();glAttachShader(program,cs);glLinkProgram(program);glDeleteShader(cs);
        GLint linked=0;glGetProgramiv(program,GL_LINK_STATUS,&linked);
        if(!linked)return false;
        glUseProgram(program);glGenBuffers(2,buffers);
        return glGetError()==GL_NO_ERROR;
    }
    ~Compute(){
        if(!display)return;
        if(context&&eglGetCurrentContext()==context) {
            glDeleteBuffers(2,buffers);glDeleteProgram(program);
            eglMakeCurrent(display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
        }
        if(context)eglDestroyContext(display,context);
        if(surface)eglDestroySurface(display,surface);
        eglTerminate(display);
    }
};
}
bool detile(const unsigned char* src,unsigned char* dst) {
    if(eglGetCurrentContext()!=EGL_NO_CONTEXT)return false;
    Compute gpu;
    if(!gpu.init())return false;
    constexpr GLenum target=GL_SHADER_STORAGE_BUFFER;
    for(unsigned i=0;i<2;++i) {
        glBindBuffer(target,gpu.buffers[i]);
        glBufferData(target,32768,i?nullptr:src,GL_STREAM_COPY);
        glBindBufferBase(target,i,gpu.buffers[i]);
    }
    glDispatchCompute(8,16,1);
    glMemoryBarrier(GL_BUFFER_UPDATE_BARRIER_BIT);
    if(glGetError()!=GL_NO_ERROR)return false;
    auto data=glMapBufferRange(target,0,32768,GL_MAP_READ_BIT);
    if(!data)return false;
    std::memcpy(dst,data,32768);
    return glUnmapBuffer(target)&&glGetError()==GL_NO_ERROR;
}
}

namespace saria::draw {
// The second attachment records coverage and depth, including for opaque black.
bool raster(const Mesh& mesh,const Program& p,const std::string& source,Pixels& result) {
    if(eglGetCurrentContext()!=EGL_NO_CONTEXT)return false;
    Compute gpu;
    if(!gpu.init(false))return false;
    gpu.program=glCreateProgram();
    auto attach=[&](GLenum type,const char* text){
        auto shader=glCreateShader(type);
        glShaderSource(shader,1,&text,nullptr);
        glCompileShader(shader);
        glAttachShader(gpu.program,shader);
        glDeleteShader(shader);
    };
    attach(GL_VERTEX_SHADER,source.c_str());
    attach(GL_FRAGMENT_SHADER,R"(#version 310 es
precision highp float;
precision highp int;
in vec4 tint;
in vec2 uv;
uniform highp sampler2D image0;
uniform highp sampler2D previous;
uniform bool textured,blend;
layout(location=0)out vec4 color;
layout(location=1)out vec4 depth;
void main(){
    vec4 source=clamp(tint,0.0,1.0);
    if(textured)source*=texture(image0,uv);
    color=blend?mix(texelFetch(previous,ivec2(gl_FragCoord.xy),0),source,source.a):source;
    uint z=uint(round(clamp(gl_FragCoord.z,0.0,1.0)*16777215.0));
    depth=vec4(float(z&255u),float((z>>8u)&255u),float(z>>16u),255.0)/255.0;
})");
    glLinkProgram(gpu.program);
    GLint linked=0;glGetProgramiv(gpu.program,GL_LINK_STATUS,&linked);
    if(!linked)return false;
    glUseProgram(gpu.program);
    glUniform4fv(glGetUniformLocation(gpu.program,"u[0]"),96,p.constants.front().data());
    GLuint textures[2]{};
    glGenTextures(2,textures);
    const U white=~0u;
    for(U i=0;i<2;i++) {
        const auto& data=i?mesh.background:mesh.texture;
        glActiveTexture(GL_TEXTURE0+i);glBindTexture(GL_TEXTURE_2D,textures[i]);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        U w=i?mesh.width:mesh.tw,h=i?mesh.height:mesh.th;
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,data.empty()?1:w,data.empty()?1:h,0,GL_RGBA,
                     GL_UNSIGNED_BYTE,data.empty()?&white:data.data());
        glUniform1i(glGetUniformLocation(gpu.program,i?"previous":"image0"),i);
    }
    glUniform1i(glGetUniformLocation(gpu.program,"textured"),!mesh.texture.empty());
    glUniform1i(glGetUniformLocation(gpu.program,"blend"),mesh.blend);
    GLuint fbo{},targets[2]{},buffers[3]{};
    glGenFramebuffers(1,&fbo);glBindFramebuffer(GL_FRAMEBUFFER,fbo);
    glGenRenderbuffers(2,targets);
    constexpr GLenum outputs[]={GL_COLOR_ATTACHMENT0,GL_COLOR_ATTACHMENT1};
    for(U i=0;i<2;i++){
        glBindRenderbuffer(GL_RENDERBUFFER,targets[i]);
        glRenderbufferStorage(GL_RENDERBUFFER,GL_RGBA8,mesh.width,mesh.height);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER,outputs[i],GL_RENDERBUFFER,targets[i]);
    }
    glDrawBuffers(2,outputs);
    if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)return false;
    glDisable(GL_DITHER);
    const float zero[]={0,0,0,0};
    glClearBufferfv(GL_COLOR,0,zero);glClearBufferfv(GL_COLOR,1,zero);
    glViewport(0,0,mesh.width,mesh.height);
    glGenBuffers(3,buffers);
    for(U i=0;i<2;i++) {
        const auto& data=i?mesh.colors:mesh.positions;
        glBindBuffer(GL_ARRAY_BUFFER,buffers[i]);
        glBufferData(GL_ARRAY_BUFFER,data.size()*4,data.data(),GL_STATIC_DRAW);
        glVertexAttribPointer(i,3+i,GL_FLOAT,0,0,nullptr);glEnableVertexAttribArray(i);
    }
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,buffers[2]);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,mesh.indices.size()*2,mesh.indices.data(),GL_STATIC_DRAW);
    glDrawElements(GL_TRIANGLE_STRIP,mesh.indices.size(),GL_UNSIGNED_SHORT,nullptr);
    for(U i=0;i<2;i++) {
        auto& dest=i?result.depth:result.color;
        dest.resize(mesh.width*mesh.height);
        glReadBuffer(outputs[i]);
        glReadPixels(0,0,mesh.width,mesh.height,GL_RGBA,GL_UNSIGNED_BYTE,dest.data());
    }
    glDeleteTextures(2,textures);
    glDeleteBuffers(3,buffers);glDeleteFramebuffers(1,&fbo);glDeleteRenderbuffers(2,targets);
    return glGetError()==GL_NO_ERROR;
}
}
