// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <string_view>
#include <atomic>
#include <vector>
namespace saria::port {
class Saves {
    int dir=-1;
    bool joker{};
public:
    mutable std::atomic<unsigned> recovered{},backupErrors{};
    static constexpr size_t maxSize=1024*1024;
    enum Result { success, missing, error };
    Saves()=default;
    bool available() const {return dir>=0;}
    Saves(const Saves&)=delete;
    ~Saves();
    bool openDirectory(const char* root, bool mm=false);
    Result read(std::string_view path,std::vector<unsigned char>& out) const;
    Result readRecoverable(std::string_view path,std::vector<unsigned char>& out) const;
    Result write(std::string_view path,const void* data,size_t size) const;
    Result erase(std::string_view path) const;
private:
    friend struct ClassicStore;
    Result eraseNamed(const char* name) const;
    Result readNamed(const char* name,std::vector<unsigned char>& out) const;
    Result writeNamed(const char* name,const void* data,size_t size) const;
};
}
