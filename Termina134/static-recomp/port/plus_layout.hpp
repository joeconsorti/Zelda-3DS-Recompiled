// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <string>
#include <vector>
#include <unordered_map>
// The release layout readers use only numeric settings. Give those same
// readers a local profile without shipping Qt or opening any config files.
namespace OOT3D {
struct LayoutKey : std::string {
    using std::string::string;
    LayoutKey(std::string s):std::string(std::move(s)){}
    static LayoutKey fromLatin1(const char* key){return key;}
    static LayoutKey number(unsigned n){return std::to_string(n);}
    LayoutKey arg(unsigned n)const{
        auto s=*this;
        s.replace(s.find("%1"),2,std::to_string(n));
        return s;
    }
};
struct LayoutSettings {
    struct Value {
        float v;
        LayoutKey toString()const{return v?"bold":"thin";}
        float toFloat(bool* valid=nullptr)const{if(valid)*valid=true;return v;}
        bool toBool()const{return v!=0;}
        int toInt()const{return int(v);}
        unsigned toUInt()const{return unsigned(v);}
    };
    std::string prefix;
    std::unordered_map<std::string,float> values{
#include "layout.inc"
    };
    std::vector<size_t> groups;
    // A single group name may itself contain slashes.
    void beginGroup(const std::string& path){groups.push_back(prefix.size());prefix+=path+"/";}
    void endGroup(){prefix.resize(groups.back());groups.pop_back();}
    Value value(const std::string& key,const LayoutKey& fallback)const{return value(key,fallback=="bold");}
    void setValue(const std::string& key,const LayoutKey& text){setValue(key,text=="bold");}
    bool contains(const std::string& key)const{return values.contains(prefix+key);}
    Value value(const std::string& key,float fallback=0)const{
        auto i=values.find(prefix+key);
        return {i==values.end()?fallback:i->second};
    }
    void setValue(const std::string& key,float x){values[prefix+key]=x;}
};
}
#define SARIA_PORT_LAYOUT
#define QStringLiteral OOT3D::LayoutKey
#define QString OOT3D::LayoutKey
#define QSettings OOT3D::LayoutSettings
#include "oot3d/authored_screen_config.h"
#include "oot3d/pause_layout_config.h"
#include "oot3d/textbox_layout_config.h"
#include "oot3d/user_hud_config.h"
#include "oot3d/hd_numbers_config.h"
#include "oot3d/android_hud_layout.h"
#undef QSettings
#undef QString
#undef QStringLiteral
#undef SARIA_PORT_LAYOUT
