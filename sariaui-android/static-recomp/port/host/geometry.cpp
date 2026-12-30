// SPDX-License-Identifier: GPL-2.0-or-later
#include "../frame.hpp"
#include <bit>
#include <cmath>
using namespace saria;
using namespace saria::port;

// The Python caller checks the primitive table and provides space for
// count vertices and count indices. Read only bounded, model-local data.
extern "C" U convertPrimitive(const unsigned char* src,U bytes,U shape,U start,U count,
                              Vertex* vertices,uint16_t* indices){
    if(bytes<68 || Wide(shape)+264>bytes || !count || count>65535)return 0;
    auto word=[&](U offset){
        U v;
        std::memcpy(&v,src+offset,4);
        return v;
    };
    U vatr=word(56),list=word(60),mask=word(shape+8)>>16;
    if(Wide(vatr)+76>list || Wide(list)+start+2*count>bytes ||
       std::memcmp(src+vatr,"vatr",4))return 0;
    U influences=(mask&64)?word(shape+260)&65535:0;
    if((mask&64) && (!influences || influences>4))return 0;
    auto read=[&](U id,U attr,U n,float* dst){
        U desc=shape+36+attr*28;
        const U type=word(desc+8);
        if(!(mask&(1<<attr)) || type>>16){
            std::memcpy(dst,src+desc+12,4*n);
            return true;
        }
        U width=type==0x1406?4:(type==0x1402 || type==0x1403)?2:1;
        Wide offset=Wide(word(desc))+id*n*width;
        if(offset+n*width>word(vatr+12+8*attr))return false;
        offset+=Wide(vatr)+word(vatr+16+8*attr);
        if(offset+n*width>list)return false;
        float scale=std::bit_cast<float>(word(desc+4));
        for(U j=0;j<n;++j){
            U raw=0;
            std::memcpy(&raw,src+offset+j*width,width);
            switch(type){
            case 0x1400:dst[j]=float(int8_t(raw));break;
            case 0x1401:dst[j]=float(raw);break;
            case 0x1402:dst[j]=float(int16_t(raw));break;
            case 0x1403:dst[j]=float(raw);break;
            case 0x1406:dst[j]=std::bit_cast<float>(raw);break;
            default:return false;
            }
            dst[j]*=scale;
        }
        return true;
    };
    U used=0;
    std::vector<uint16_t> remap;
    for(U i=0;i<count;++i){
        uint16_t id;
        std::memcpy(&id,src+list+start+i*2,2);
        if(id>=remap.size())remap.resize(U(id)+1,UINT16_MAX);
        if(remap[id]!=UINT16_MAX){indices[i]=remap[id];continue;}
        indices[i]=remap[id]=uint16_t(used);
        Vertex v{};
        float n[3];
        if((mask&2) && (!read(id,1,3,n) || !v.setNormal(n)))return 0;
        if(!read(id,0,3,v.position) || !read(id,2,4,v.color) || !read(id,3,2,v.uv))return 0;
        if((mask&16) && !read(id,4,2,v.uv1))return 0;
        if(influences){
            float joints[4]{},weights[4]{1,0,0,0};
            if(!read(id,6,influences,joints) || ((mask&128) && !read(id,7,influences,weights)))return 0;
            float sum=weights[0]+weights[1]+weights[2]+weights[3];
            if(!(sum>0) || !std::isfinite(sum))return 0;
            for(U j=0;j<influences;++j){
                if(!(weights[j]>=0 && weights[j]<=sum))return 0;
                if(!weights[j])continue;
                if(!(joints[j]>=0 && joints[j]<20))return 0;
                v.joints[j]=uint8_t(joints[j]);
                v.weights[j]=uint8_t(std::lround(weights[j]*255/sum));
            }
        }
        vertices[used++]=v;
    }
    return used;
}
