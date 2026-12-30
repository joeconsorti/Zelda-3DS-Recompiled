// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <vulkan/vulkan.h>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace saria::port {
// The blob is driver-owned. Keep it private, replace atomically, and treat
// a rejected or empty cache as a cold launch. Never serialize handles.
struct PipelineStore {
    std::string path;
    VkPipelineCacheHeaderVersionOne expected{};
    static constexpr size_t limit=48u<<20;
    static uint64_t checksum(const unsigned char* data,size_t size){
        uint64_t value=14695981039346656037ull;
        for(size_t i=0;i<size;i++)value=(value^data[i])*1099511628211ull;
        return value;
    }
    void identify(const VkPhysicalDeviceProperties& p){
        expected.headerSize=sizeof(expected);
        expected.headerVersion=VK_PIPELINE_CACHE_HEADER_VERSION_ONE;
        expected.vendorID=p.vendorID;expected.deviceID=p.deviceID;
        std::memcpy(expected.pipelineCacheUUID,p.pipelineCacheUUID,VK_UUID_SIZE);
    }
    bool compatible(const std::vector<unsigned char>& data)const{
        return data.size()>=sizeof(expected) && data.size()<=limit &&
               !std::memcmp(&expected,data.data(),sizeof(expected));
    }
    std::vector<unsigned char> load()const{
        if(path.empty())return {};
        auto close=[](FILE* f){std::fclose(f);};
        std::unique_ptr<FILE,decltype(close)> file(std::fopen(path.c_str(),"rb"),close);
        if(!file)return {};
        uint64_t header[2];
        if(std::fread(header,sizeof(header),1,file.get())!=1 ||
           header[0]<sizeof(expected) || header[0]>limit)return {};
        std::vector<unsigned char> data(header[0]);
        if(std::fread(data.data(),data.size(),1,file.get())!=1 || std::fgetc(file.get())!=EOF ||
           !compatible(data) || header[1]!=checksum(data.data(),data.size()))return {};
        return data;
    }
    bool save(const std::vector<unsigned char>& data)const{
        if(path.empty() || !compatible(data))return false;
        const auto temp=path+".tmp";
        auto file=std::fopen(temp.c_str(),"wb");
        if(!file)return false;
        const uint64_t header[]={data.size(),checksum(data.data(),data.size())};
        bool ok=std::fwrite(header,sizeof(header),1,file)==1 &&
                std::fwrite(data.data(),data.size(),1,file)==1;
        if(!std::fclose(file) && ok && !std::rename(temp.c_str(),path.c_str()))return true;
        std::remove(temp.c_str());
        return false;
    }
};
}
