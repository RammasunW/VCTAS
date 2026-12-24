#include <windows.h>
#include <string>

// Test against our own short-lived x86 helper. No game or desktop input.
int wmain(int argc,wchar_t** argv){
    if(argc==3 && std::wstring(argv[1])==L"--child"){
        MSG msg{};
        PeekMessageW(&msg,nullptr,0,0,PM_NOREMOVE);
        HANDLE ready=reinterpret_cast<HANDLE>(_wcstoui64(argv[2],nullptr,10));
        SetEvent(ready);
        CloseHandle(ready);
        if(MsgWaitForMultipleObjects(0,nullptr,FALSE,5000,QS_POSTMESSAGE)==WAIT_OBJECT_0)
            PeekMessageW(&msg,nullptr,0,0,PM_REMOVE);
        return 0;
    }
    if(argc!=2)return 2;
    auto dll=LoadLibraryW(argv[1]);
    if(!dll)return 3;
    auto cb=GetProcAddress(dll,"_ProbeMessage@12");
    if(!cb)return 4;
    SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
    auto ready=CreateEventW(&sa,TRUE,FALSE,nullptr);
    if(!ready)return 5;
    STARTUPINFOW si{};si.cb=sizeof(si);
    PROCESS_INFORMATION pi{};
    auto args=L"\""+std::wstring(argv[0])+L"\" --child "+std::to_wstring(reinterpret_cast<uintptr_t>(ready));
    if(!CreateProcessW(argv[0],args.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi))return 6;
    DWORD result=7;
    if(WaitForSingleObject(ready,3000)==WAIT_OBJECT_0){
        auto hook=SetWindowsHookExW(WH_GETMESSAGE,reinterpret_cast<HOOKPROC>(cb),dll,pi.dwThreadId);
        result=hook?0:GetLastError();
        if(hook)UnhookWindowsHookEx(hook);
        else if(!result)result=8;
        PostThreadMessageW(pi.dwThreadId,WM_QUIT,0,0);
    }
    WaitForSingleObject(pi.hProcess,500);
    CloseHandle(pi.hThread);CloseHandle(pi.hProcess);CloseHandle(ready);
    FreeLibrary(dll);
    return int(result);
}