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
    Options a;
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
    assert(b.binding(true,10)==trigger && b.binding(true,12)==button);
    assert(b.binding(false,10)==VK_XBUTTON1 && b.binding(false,11)==initial);
    b.bind(false,0,VK_XBUTTON1);
    assert(b.binding(false,10)=='E');
    b.mapping.custom[0][10]=0;
    assert(b.save());
    Options c;
    assert(!c.mapping.custom[0][10] && c.binding(false,0)==VK_XBUTTON1);
    assert(c.binding(true,12)==button);
    return 0;
}
