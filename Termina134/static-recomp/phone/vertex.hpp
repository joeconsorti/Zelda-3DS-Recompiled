// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../pica_setup.hpp"
#include <cmath>
#include <string>
#include <span>
namespace saria::draw {
using Vec=std::array<float,4>;
using Regs=std::array<U,0x300>;
inline float f24(U v) {
    U e=(v>>16)&127;
    float value=std::ldexp(float((v&65535)+(e?65536:0)),int(e?e:1)-79);
    return (v&0x800000)?-value:value;
}
inline Vec unpack(const U* w){
    return {f24(w[2]),f24((w[1]<<8)|(w[2]>>24)),f24((w[0]<<16)|(w[1]>>16)),f24(w[0]>>8)};
}
// Capture ordered PICA upload ports, including three-word packed float24 data.
struct Program {
    std::array<U,1024> code{};
    std::array<U,128> desc{};
    std::array<Vec,96> constants{};
    U ip{},dp{},slot{},len{},words[4]{};
    bool fp32{};
    bool upload(std::span<const PicaSetup::Write> writes){
        for(auto [id,value,mask]:writes) {
            if(id==0x2cb)ip=value&1023;
            else if(id>=0x2cc&&id<=0x2d3){
                if(ip>=code.size())return false;
                code[ip++]=value;
            }else if(id==0x2d5)dp=value&127;
            else if(id>=0x2d6&&id<=0x2dd){
                if(dp>=desc.size())return false;
                desc[dp++]=value;
            }else if(id==0x2c0){
                fp32=value>>31;slot=value&127;len=0;
            }else if(id>=0x2c1&&id<=0x2c8){
                if(slot>=constants.size())return false;
                words[len++]=value;
                if(len==(fp32?4u:3u)){
                    if(fp32)for(unsigned j=0;j<4;j++)constants[slot][j]=std::bit_cast<float>(words[3-j]);
                    else constants[slot]=unpack(words);
                    ++slot;len=0;
                }
            }
        }
        return true;
    }
};
// Specialize only control flow whose inputs are proven uniform. Attribute
// arithmetic remains GLSL and runs for each vertex on the device.
struct Translator {
    const Program& p;
    U bools;
    std::string body;
    static constexpr char lane[]="xyzw";
    struct Component {bool known{};float value{};};
    std::array<std::array<Component,4>,128> values{};
    bool cmp[2]{},compared{},ended{};
    U fuel=1024;
    Translator(const Program& prog,U bits):p(prog),bools(bits){
        for(U i=0;i<96;i++)for(U j=0;j<4;j++)values[i+32][j]={true,p.constants[i][j]};
    }
    std::string src(U i,U sw) {
        std::string s=i>=32?"u["+std::to_string(i-32)+"]":"v["+std::to_string(i)+"]";
        s+=".";
        for(int j=0;j<4;j++)s+=lane[(sw>>(7-j*2))&3];
        return sw&1?"(-"+s+")":s;
    }
    Component at(U i,U sw,U j) {
        auto c=values[i][(sw>>(7-j*2))&3];if(sw&1)c.value=-c.value;return c;
    }
    bool block(U pc,U end,U depth){
        if(depth>16||pc>end||end>p.code.size())return false;
        while(pc<end) {
            if(!fuel--)return false;
            U w=p.code[pc++],op=w>>26,off=w>>10&4095,count=w&255;
            if(op==33)continue;
            if(op==34){ended=true;return depth==0;}
            if(op==36){if(!block(off,off+count,depth+1))return false;continue;}
            if(op==39||op==40) {
                if(off<pc||off+count>end)return false;
                bool yes=bools&(1u<<(w>>22&15));
                if(op==40){
                    if(!compared)return false;
                    bool x=cmp[0]==bool(w&0x2000000),y=cmp[1]==bool(w&0x1000000);
                    switch(w>>22&3){
                    case 0:yes=x||y;break;case 1:yes=x&&y;break;
                    case 2:yes=x;break;case 3:yes=y;break;}
                }
                if(!block(yes?pc:off,yes?off:off+count,depth+1))return false;
                pc=off+count;continue;
            }
            if(w&0x180000)return false; // Relative addressing
            U d=w>>21&31,a=w>>12&127,b=w>>7&31,desc=p.desc[w&127],s=desc>>4,t=desc>>13;
            if(op==46||op==47){
                for(U j=0;j<2;j++){
                    auto x=at(a,s,j),y=at(b,t,j);
                    if(!x.known||!y.known)return false;
                    switch(w>>(24-j*3)&7) {
                    case 0:cmp[j]=x.value==y.value;break;case 1:cmp[j]=x.value!=y.value;break;
                    case 2:cmp[j]=x.value<y.value;break;case 3:cmp[j]=x.value<=y.value;break;
                    case 4:cmp[j]=x.value>y.value;break;case 5:cmp[j]=x.value>=y.value;break;
                    default:return false;
                    }
                }
                compared=true;continue;
            }
            auto left=src(a,s),right=src(b,t);
            std::string expr;
            switch(op) {
            case 19:expr=left;break;
            case 0:expr=left+"+"+right;break;
            case 8:expr=left+"*"+right;break;
            case 1:expr="vec4(dot(("+left+").xyz,("+right+").xyz))";break;
            case 2:expr="vec4(dot("+left+","+right+"))";break;
            default:return false;
            }
            std::string dest=(d<16?"o[":"v[")+std::to_string(d)+"].",mask;
            auto old=values[d];
            for(U j=0;j<4;j++)if(desc&(8>>j)){
                mask+=lane[j];
                if(d>=16)old[j]=op==19?at(a,s,j):Component{};
            }
            if(d>=16)values[d]=old;
            if(!mask.empty())body+=dest+mask+"=("+expr+")."+mask+";\n";
        }
        return true;
    }
    std::string shader(const Regs& r) {
        if(((r[0x2bb]&255)!=0x20&&(r[0x2bb]&255)!=0x30)||r[0x50]!=0x03020100||r[0x51]!=0x0b0a0908||
           !block(r[0x2ba]&1023,1024,0)||!ended)return {};
        return R"(#version 310 es
precision highp float;
layout(location=0) in vec3 position;
layout(location=1) in vec4 color;
uniform vec4 u[96];
out vec4 tint;
out vec2 uv;
void main(){
vec4 v[32],o[16];
v[0]=vec4(position,1.0);v[2]=color;v[3]=color;
)"+body+R"(
gl_Position=vec4(o[0].xy,-2.0*o[0].z-o[0].w,o[0].w);
tint=o[1];uv=o[2].xy;
})";
    }
};
}
