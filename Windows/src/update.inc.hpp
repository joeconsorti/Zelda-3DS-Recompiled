// SPDX-License-Identifier: GPL-2.0-or-later
// Part of Menu. A short-lived isolated worker uses the bundled Python runtime
// for HTTPS and JSON. Poll its exit status from the existing home-screen timer.
// Closing the launcher never waits on the network or cancels an approved download.
struct ReleaseUpdate {
    HANDLE worker{};
    bool downloading=false, saved=false;
    std::wstring next, downloads, label=L"Check for updates";
    ~ReleaseUpdate(){if(worker)CloseHandle(worker);}
    void show(HWND button,std::wstring text){
        label=std::move(text);
        SetWindowTextW(button,label.c_str());
        InvalidateRect(button,nullptr,FALSE);
    }
    void click(HWND button){
        if(worker)return;
        if(saved){
            saved=false;
            ShellExecuteW(button,L"open",downloads.c_str(),nullptr,nullptr,SW_SHOWNORMAL);
            show(button,L"Check for updates");
            return;
        }
        downloading=!next.empty();
        wchar_t exe[32768]{};
        auto n=GetModuleFileNameW(nullptr,exe,std::size(exe));
        if(!n||n>=std::size(exe)){show(button,L"Check failed · Retry");return;}
        auto runtime=std::filesystem::path(exe).parent_path()/L"runtime";
        auto python=(runtime/L"pythonw.exe").wstring();
        std::wstring args=L"\""+python+L"\" -IB release_update.py "+game+L" "+releaseVersion;
        if(downloading){
            PWSTR path=nullptr;
            if(FAILED(SHGetKnownFolderPath(FOLDERID_Downloads,KF_FLAG_CREATE,nullptr,&path))){
                CoTaskMemFree(path);
                show(button,L"No Downloads folder");return;
            }
            downloads=path;CoTaskMemFree(path);
            args+=L" "+next+L" \""+downloads+L"\\.\"";
        }
        STARTUPINFOW info{sizeof(info)};
        PROCESS_INFORMATION process{};
        if(!CreateProcessW(python.c_str(),args.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,
                           nullptr,runtime.c_str(),&info,&process)){
            show(button,downloading?L"Download failed · Retry":L"Check failed · Retry");
            return;
        }
        CloseHandle(process.hThread);
        worker=process.hProcess;
        show(button,downloading?L"Downloading "+next+L"…":L"Checking for updates…");
    }
    void poll(HWND button){
        if(!worker||WaitForSingleObject(worker,0)==WAIT_TIMEOUT)return;
        DWORD result=1;
        GetExitCodeProcess(worker,&result);
        CloseHandle(worker);worker=nullptr;
        constexpr DWORD available=0x40000000; // release_update.py
        if(result>=available&&result<available+1000000000){
            auto v=result-available;
            next=std::to_wstring(v/1000000)+L"."+std::to_wstring(v/1000%1000)+L"."+std::to_wstring(v%1000);
            show(button,L"Download "+next);
        }else if(result==0){
            next.clear();show(button,L"Up to date · Recheck");
        }else if(result==0x20000000&&downloading){
            next.clear();saved=true;show(button,L"Verified · Open Downloads");
        }else{
            show(button,downloading?L"Download failed · Retry":L"Check failed · Retry");
        }
    }
} update;
