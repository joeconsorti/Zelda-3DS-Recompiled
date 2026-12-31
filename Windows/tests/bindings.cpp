// SPDX-License-Identifier: GPL-2.0-or-later
#define NOMINMAX
#include <windows.h>
#include <cassert>
#include "preferences.hpp"

int main() {
    // Never resolve the real profile, even when running under Wine.
    wchar_t temp[MAX_PATH],file[MAX_PATH];
    if (!GetTempPathW(MAX_PATH,temp) || !GetTempFileNameW(temp,L"zrb",0,file)) return 2;
    std::wstring folder=std::wstring(file)+L".controls";
    if (_wputenv_s(L"LOCALAPPDATA",folder.c_str())!=0 ||
        desktop::home().parent_path().parent_path()!=folder) return 2;
    using namespace desktop;
    auto common=home().parent_path();
    std::filesystem::create_directories(common);
    auto old=common/L"desktop.ini";
    auto other=common/(moon?L"OOT3D":L"MM3D")/L"desktop.ini";
    assert(WritePrivateProfileStringW(L"Settings",L"textRate",L"1",old.c_str()));
    assert(WritePrivateProfileStringW(L"Keyboard bindings",L"10",L"74",old.c_str()));
    assert(WritePrivateProfileStringW(L"MM3D",L"directCameraVersion",L"1",old.c_str()));
    assert(WritePrivateProfileStringW(L"MM3D",L"mouseSpeed",L"145",old.c_str()));
    assert(WritePrivateProfileStringW(L"Settings",L"mouseSpeed",L"85",old.c_str()));
    Options a;
    assert(profilePath()==home()/L"desktop.ini");
    assert(a[k_textRate]==1 && a.mapping.custom[0][10]=='J');
    assert(a[k_mouseSpeed]==(moon?145:85));
    a.v[k_textRate]=2;
    a.v[k_swap]=1;
    assert(a.binding(true,8)==131072 && a.binding(true,9)==65536);
    assert(a.binding(true,12)==256 && a.binding(true,13)==512);
    a.v[k_swap]=a.original[k_swap];
    int initial = a.binding(false,10);
    int trigger = a.binding(true,12);
    int button = a.binding(true,10);
    a.bind(false,10,VK_F11);
    assert(a.binding(false,10)==initial);
    a.bind(true,10,trigger);
    assert(a.binding(true,12)==button);
    a.bind(false,10,VK_XBUTTON1);
    a.bind(false,11,initial);
    assert(a.save());
    Options b;
    assert(b[k_textRate]==2);
    assert(!std::filesystem::exists(other));
    assert(GetPrivateProfileIntW(L"Settings",L"textRate",0,old.c_str())==1);
    assert(GetPrivateProfileIntW(L"Keyboard bindings",L"10",0,old.c_str())=='J');
    assert(WritePrivateProfileStringW(L"Settings",L"textRate",L"0",old.c_str()));
    assert(b.binding(true,10)==trigger && b.binding(true,12)==button);
    assert(b.binding(false,10)==VK_XBUTTON1 && b.binding(false,11)==initial);
    b.bind(false,0,VK_XBUTTON1);
    assert(b.binding(false,10)=='E');
    b.mapping.custom[0][10]=0;
    assert(b.save());
    Options c;
    assert(c[k_textRate]==2);
    assert(!c.mapping.custom[0][10] && c.binding(false,0)==VK_XBUTTON1);
    assert(c.binding(true,12)==button);
    return 0;
}
