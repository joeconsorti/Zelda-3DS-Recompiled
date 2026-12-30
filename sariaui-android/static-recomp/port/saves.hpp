// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <string_view>
#include <vector>
#include <atomic>
#include <cmath>
#include <bit>
#include <cstdint>
namespace saria::port {
class Saves {
    int dir=-1;
public:
    mutable std::atomic<unsigned> recovered{},backupErrors{};
    static constexpr size_t maxSize=1024*1024;
    enum Result { success, missing, error };
    static inline std::atomic<bool> resumeHere{true};
    struct Position {
        // v2 retains the v1 layout. A build that expects coordinates must
        // ignore an entrance-only record instead of moving the player to zero.
        static constexpr uint32_t entranceOnly=2;
        uint32_t version=entranceOnly,slot=6,age{},entrance{},scene{},room{},xyz[3]{},yaw{},fileTag{},checksum{};
        bool valid()const{
            if((version!=1 && version!=entranceOnly) || slot>=6 || age>1 || entrance>0x62f || room>=64 || yaw>65535)return false;
            // Native dungeons, shared grottos, Link's house and Kokiri Forest
            // have their own spawn or require transient scene state.
            if(scene<0x27 || scene==0x34 || scene==0x3e || scene==0x55 || scene>0x64)return false;
            if(version==entranceOnly)return !(xyz[0]|xyz[1]|xyz[2]|yaw);
            for(auto bits:xyz)if(!(std::abs(std::bit_cast<float>(bits))<32760.f))return false;
            return true;
        }
    } location{};
    Position position(unsigned slot,const unsigned char* data)const;
    Saves()=default;
    bool available() const {return dir>=0;}
    Saves(const Saves&)=delete;
    ~Saves();
    bool openDirectory(const char* root);
    Result read(std::string_view path,std::vector<unsigned char>& out) const;
    Result readRecoverable(std::string_view path,std::vector<unsigned char>& out)const;
    Result write(std::string_view path,const void* data,size_t size) const;
    Result erase(std::string_view path) const;
private:
    Result readNamed(const char* name,std::vector<unsigned char>& out)const;
    Result writeNamed(const char* name,const void* data,size_t size)const;
};
}
