// SPDX-License-Identifier: GPL-2.0-or-later
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commdlg.h>
#include <filesystem>
#include <cstdio>
#include <vector>
#include <string>
#include "menu.hpp"
#include "status_bar.hpp"
#include "artwork.hpp"

namespace {
wchar_t faultPath[32768]{};
// Last resort for faults escaping the native workers. No process dump,
// module paths, ROM contents or save data in the report.
LONG WINAPI recordFault(EXCEPTION_POINTERS* info){
    if(!info || !info->ExceptionRecord || !faultPath[0])return EXCEPTION_CONTINUE_SEARCH;
    auto rec=info->ExceptionRecord;
    MEMORY_BASIC_INFORMATION region{};
    wchar_t file[MAX_PATH]{};
    auto name=L"native-code";
    unsigned long long offset=0;
    if(VirtualQuery(rec->ExceptionAddress,&region,sizeof(region))){
        offset=(uintptr_t)rec->ExceptionAddress-(uintptr_t)region.AllocationBase;
        if(region.Type==MEM_IMAGE){
            DWORD n=GetModuleFileNameW((HMODULE)region.AllocationBase,file,MAX_PATH);
            if(n&&n<MAX_PATH){
                auto leaf=wcsrchr(file,L'\\');
                name=leaf?leaf+1:file;
            }
        }
    }
    wchar_t text[512]{};
    int n=swprintf(text,512,L"Windows exception %08lX in %ls + 0x%llX (thread %lu)\r\n",
                    rec->ExceptionCode,name,offset,GetCurrentThreadId());
    if(n>0){
        char bytes[2048];
        int len=WideCharToMultiByte(CP_UTF8,0,text,n,bytes,sizeof bytes,nullptr,nullptr);
        HANDLE f=CreateFileW(faultPath,GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(f!=INVALID_HANDLE_VALUE){
            DWORD wrote;
            WriteFile(f,bytes,len,&wrote,nullptr);
            CloseHandle(f);
        }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
}

int wmain(int argc, wchar_t** argv) {
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_APPLICATION_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    std::vector<wchar_t> path(32768), selected(32768);
    auto n = GetModuleFileNameW(nullptr, path.data(), (DWORD)path.size());
    if (!n || n >= path.size()) return 2;
    auto runtime = std::filesystem::path(path.data()).parent_path() / L"runtime";
    auto dll = runtime / L"python314.dll";
    auto script = (runtime / L"prepare.py").wstring();
    auto python = (runtime / L"python.exe").wstring();
#ifdef TERMINA_BOOT
    std::wstring title = L"MM3D";
#else
    std::wstring title = L"OOT3D";
#endif
    bool interactive = argc == 1;
    if(interactive)SetProcessDPIAware();
    desktop::Gdi drawing;
    wchar_t verify[] = L"--verify";
    bool installed = false;
    if (interactive) {
        auto home = _wgetenv(L"LOCALAPPDATA");
        std::error_code ec;
        installed = home && std::filesystem::is_regular_file(
            std::filesystem::path(home) / "Recompiled" / title / "data" / "initial.bin", ec);
    }
    std::wstring seed;
    if(interactive){
        desktop::Menu home;
        if(!home.run(nullptr,installed))return 0;
        if(home.seed)seed=std::to_wstring(home.seed);
        if(!installed)selected=std::move(home.selectedFile);
    }
    auto module = LoadLibraryExW(dll.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR |
                                 LOAD_LIBRARY_SEARCH_SYSTEM32);
    auto entry = module ? reinterpret_cast<int (*)(int,wchar_t**)>(
        GetProcAddress(module,"Py_Main")) : nullptr;
    if (!entry) {
        if(interactive)MessageBoxW(nullptr,L"Unable to load the bundled Windows runtime. Keep the folder intact.",title.c_str(),MB_ICONERROR);
        else std::fputs("Unable to load the bundled Windows runtime. Keep the folder intact.\n", stderr);
        return 2;
    }
    wchar_t isolated[] = L"-IB";
    std::vector<wchar_t*> args{python.data(),isolated,script.data(),title.data()};
    wchar_t showError[] = L"--show-error";
    wchar_t play[] = L"--play", seedFlag[]=L"--seed";
    if (interactive) {
        args.push_back(showError);
        args.push_back(play);
        if(!seed.empty()){args.push_back(seedFlag);args.push_back(seed.data());}
        args.push_back(installed ? verify : selected.data());
    } else args.insert(args.end(),argv+1,argv+argc);
    args.push_back(nullptr);
    auto crash=(runtime.parent_path()/(title+L"-crash.txt")).wstring();
    if(crash.size()<std::size(faultPath)){
        wcscpy(faultPath,crash.c_str());
        SetUnhandledExceptionFilter(recordFault);
    }
    return entry((int)args.size()-1,args.data());
}
