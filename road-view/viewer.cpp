#include "render.h"
#include "snapshot.h"
#include <iomanip>
#include <cstdio>
World world;Canvas canvas;fs::path config;bool pinned=false;
struct Live{
    HANDLE h=nullptr;
    const Layout* layout=nullptr;
    ~Live(){if(h)CloseHandle(h);}
    bool operator()(DWORD at,void* out,size_t n){
        return at>=65536&&n<=0xffffffffu-at&&ReadProcessMemory(h,(void*)(uintptr_t)at,out,n,nullptr);
    }
    template<class T>bool operator()(DWORD at,T& v){return (*this)(at,&v,sizeof v);}
    bool connect(){
        if(h&&WaitForSingleObject(h,0)==WAIT_TIMEOUT)return true;
        if(h){CloseHandle(h);h=nullptr;}
        HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);if(snap==INVALID_HANDLE_VALUE)return false;
        PROCESSENTRY32W pe{};pe.dwSize=sizeof pe;
        if(Process32FirstW(snap,&pe))do{
            if(_wcsicmp(pe.szExeFile,L"gta-vc.exe"))continue;
            h=OpenProcess(PROCESS_VM_READ|PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,pe.th32ProcessID);
            if(!h)continue;
            DWORD off=0,stamp=0,signature=0;
            if((*this)(0x40003c,off)&&off<4096&&(*this)(0x400000+off,signature)&&signature==0x4550&&
               (*this)(0x400008+off,stamp)&&(layout=layoutFor(stamp))!=nullptr)break;
            CloseHandle(h);h=nullptr;
        }while(Process32NextW(snap,&pe));
        CloseHandle(snap);return h!=nullptr;
    }
} live;
#include "../pcj_feed.h"
Frame frame;
PcjSample pcj{};
bool linked=false;
void ReadPcj(){
    linked=false;
    if(live.layout==&intlLayout) return;
    HANDLE m=OpenFileMappingW(FILE_MAP_READ,FALSE,PcjName(GetProcessId(live.h)).c_str());
    if(!m)return;
    if(auto b=static_cast<const PcjBus*>(MapViewOfFile(m,FILE_MAP_READ,0,0,sizeof(PcjBus)))){
        LONG seq=b->serial;
        MemoryBarrier();
        auto s=b->sample;
        MemoryBarrier();
        if(seq && !(seq&1) && seq==b->serial && abs(int(frame.tick-s.tick))<=5){
            if(s.status && (s.eventTick!=pcj.eventTick || s.status!=pcj.status))
                ofstream(config.parent_path()/L"RoadView.log",ios::app)<<"PCJ event "<<s.status<<" tick "<<s.eventTick<<" xy "<<s.x<<" "<<s.y<<endl;
            pcj=s; linked=true;
        }
        UnmapViewOfFile(b);
    }
    CloseHandle(m);
}
bool valid=false,dirty=true,preview=false,panel=false;
ULONGLONG deadline=0;
wstring status=L"Waiting for Vice City";
BITMAPINFO bmi(){BITMAPINFO b{};b.bmiHeader={40,canvas.w,-canvas.h,1,32,BI_RGB};return b;}
void paint(HDC dc,RECT rc){
    int w=rc.right,h=rc.bottom;
    HDC mem=CreateCompatibleDC(dc);auto bmp=CreateCompatibleBitmap(dc,w,h);auto saved=SelectObject(mem,bmp);
    auto fill=[&](RECT r,COLORREF color){auto br=CreateSolidBrush(color);FillRect(mem,&r,br);DeleteObject(br);};
    fill(rc,RGB(14,26,41));SetBkMode(mem,TRANSPARENT);
    int line=GetDeviceCaps(dc,LOGPIXELSY)*29/96;
    auto font=CreateFontW(-line/2,0,0,0,600,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
    auto old=SelectObject(mem,font);
    auto text=[&](int x,int y,wstring s,COLORREF c){SetTextColor(mem,c);TextOutW(mem,x,y,s.c_str(),int(s.size()));};
    const auto mint=RGB(76,235,201),white=RGB(228,241,251);
    text(14,6,L"ROAD VIEW    /    "+wstring(canvas.overhead?L"TOP":L"CHASE"),mint);
    if(valid){
        if(dirty){canvas.render(world,frame);dirty=false;}
        auto b=bmi();
        StretchDIBits(mem,0,line,w,h-line*2,0,0,canvas.w,canvas.h,canvas.rgb.data(),&b,DIB_RGB_COLORS,SRCCOPY);
        auto p=frame.body.pos;wchar_t buf[192];
        auto name=frame.driving?world.names[frame.body.model]:string("on foot");
        swprintf_s(buf,L"%hs    %.1f m/s     XYZ   %.1f   %.1f   %.1f     tick %lu   area %lu",name.c_str(),frame.speed.length()*50,p.x,p.y,p.z,frame.tick,frame.area);
        text(line*7,6,buf,white);
        if(linked){
            fill({0,h-line*2,w,h-line},RGB(14,26,41));
            text(12,h-line*2+4,PcjLabel(pcj),mint);
            for(auto& e:frame.traffic)if(e.model==191){
                V pt=e.pos;pt.z+=1;
                auto loc=canvas.cam(pt);
                if(loc.z<=.25f)continue;
                auto xy=canvas.project(loc);
                int x=int(xy.x*w/canvas.w),y=int(xy.y*(h-line*2)/canvas.h)+line;
                if(x>=0&&x<w&&y>line&&y<h-line*2){
                    swprintf_s(buf,L"PCJ  %.0fm",(e.pos-p).length());
                    text(x-26,y-14,buf,RGB(255,230,73));
                }
            }
        }
        if(canvas.outline)for(auto& t:frame.skeleton.list)if(t.candidate){
            V loc=canvas.cam(t.head);if(loc.z<=.25f)continue;
            auto xy=canvas.project(loc);int x=int(xy.x*w/canvas.w),y=int(xy.y*(h-2*line)/canvas.h)+line;
            if(y>line&&y<h-line)text(x+(t.model==109?6:-37),y-16,L"#"+to_wstring(t.slot),RGB(255,230,73));
        }
    }else text(24,h/2,status,white);
    text(14,h-line+5,L"Tab  Camera      P  Peds      Wheel  Distance      T  Pin      "+wstring(preview?L"SNAPSHOT":(canvas.hardware?L"D3D11  /  READ ONLY":L"CPU  /  READ ONLY")),white);
    BitBlt(dc,0,0,w,h,mem,0,0,SRCCOPY);SelectObject(mem,old);DeleteObject(font);SelectObject(mem,saved);DeleteObject(bmp);DeleteDC(mem);
}
LRESULT CALLBACK proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
    static ULONGLONG check=0;
    switch(msg){
    case WM_TIMER:{
        if(preview)return 0;
        auto now=GetTickCount64();if(now<check)return 0;
        if(panel && ((live.h && WaitForSingleObject(live.h,0)==WAIT_OBJECT_0) ||
                     (!live.h && now>=deadline))){DestroyWindow(hwnd);return 0;}
        if(!live.connect()){check=now+900;valid=false;status=L"Waiting for gta-vc.exe   /   JP 2004 or INTL 1.0";InvalidateRect(hwnd,nullptr,FALSE);return 0;}
        DWORD tick=0;live(live.layout->tick,tick);
        static ULONGLONG refresh=0;
        if(valid&&tick==frame.tick&&now<refresh)return 0;
        Frame next;if(next.capture(live,*live.layout)){frame=move(next);ReadPcj();
            static unsigned samples=0;
            if(!valid||++samples%60==0){
                ofstream log(config.parent_path()/L"RoadView.log",ios::app);
                log<<(live.layout==&intlLayout?"INTL 1.0 ":"JP 2004 ")<<"samples "<<samples<<" tick "<<frame.tick<<" camera "<<frame.skeleton.cam.mode<<" body "<<frame.body.model<<" traffic "<<frame.traffic.size()<<" peds "<<frame.peds.size()<<" skeletons "<<frame.skeleton.list.size()<<" area "<<frame.area<<" playerPose "<<frame.skeleton.playerPose<<" viewer only\n";
            }
            valid=true;dirty=true;refresh=now+350;}
        else if(valid&&now<refresh+450)return 0;
        else{valid=false;status=L"Waiting for player or checkpoint restore";check=now+100;}
        InvalidateRect(hwnd,nullptr,FALSE);return 0;}
    case WM_MOUSEWHEEL:canvas.zoom=clamp(canvas.zoom*(GET_WHEEL_DELTA_WPARAM(wp)>0?.86f:1.163f),.45f,3.f);break;
    case WM_KEYDOWN:
        if(wp==VK_TAB)canvas.overhead=!canvas.overhead;
        if(wp=='P')canvas.outline=!canvas.outline;
        if(wp=='T'){pinned=!pinned;SetWindowPos(hwnd,pinned?HWND_TOPMOST:HWND_NOTOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE);}
        break;
    case WM_GETMINMAXINFO:((MINMAXINFO*)lp)->ptMinTrackSize={500,320};return 0;
    case WM_SIZE:{
        if(wp==SIZE_MINIMIZED)return 0;
        auto dc=GetDC(hwnd);int line=GetDeviceCaps(dc,LOGPIXELSY)*29/96;ReleaseDC(hwnd,dc);
        canvas.w=clamp(int(LOWORD(lp)),320,1100);canvas.h=clamp(int(HIWORD(lp)-2*line)*canvas.w/max(1,int(LOWORD(lp))),100,1000);break;}
    case WM_ERASEBKGND:return 1;
    case WM_PAINT:{PAINTSTRUCT ps;auto dc=BeginPaint(hwnd,&ps);RECT r;GetClientRect(hwnd,&r);if(!IsRectEmpty(&r))paint(dc,r);EndPaint(hwnd,&ps);return 0;}
    case WM_DESTROY:{
        WINDOWPLACEMENT place{sizeof place};GetWindowPlacement(hwnd,&place);auto r=place.rcNormalPosition;
        if(!preview)ofstream(config)<<r.left<<" "<<r.top<<" "<<r.right<<" "<<r.bottom<<" "<<canvas.overhead<<" "<<canvas.outline<<" "<<canvas.zoom<<" "<<pinned;
        PostQuitMessage(0);return 0;}
    default:return DefWindowProcW(hwnd,msg,wp,lp);
    }
    dirty=true;InvalidateRect(hwnd,nullptr,FALSE);return 0;
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,LPWSTR,int){
    int n=0;auto argv=CommandLineToArgvW(GetCommandLineW(),&n);
    panel=n==3 && wcscmp(argv[2],L"--panel")==0;
    if(panel){
        HANDLE single=CreateMutexW(nullptr,FALSE,L"Local\\VCTASRoadViewPanel");
        if(!single||GetLastError()==ERROR_ALREADY_EXISTS||FindWindowW(L"VCTASRoadView",L"Vice City TAS  |  Road View"))return 0;
        deadline=GetTickCount64()+15000;
    }
    bool batch=n>=4;
    try{
        SetProcessDPIAware();


        wchar_t self[MAX_PATH]{};GetModuleFileNameW(nullptr,self,MAX_PATH);
        config=fs::path(self).parent_path()/L"RoadView.settings";
        canvas.log=config.parent_path()/L"Renderer.log";
        wchar_t backend[16]{};GetEnvironmentVariableW(L"ROADVIEW_CPU",backend,16);canvas.gpu.failed=wstring(backend)==L"cpu" || fs::exists(config.parent_path()/L"software.flag");
        wstring path;wifstream paths(config.parent_path()/L"GameFolder.txt");getline(paths,path);
        auto game=n>1?fs::path(argv[1]):fs::path(path);
        if(game.empty())throw runtime_error("Set GameFolder.txt to your local Vice City game folder.");
        world.load(game);
        if(n>=3&&!panel){
            Reader file(argv[2]);if(!frame.capture(file))throw runtime_error("No valid player in snapshot");
            preview=valid=true;
        }
        if(batch){
            canvas.overhead=n>=5;
            canvas.render(world,frame);
            int runs=GetEnvironmentVariableW(L"ROADVIEW_BENCH",nullptr,0)?90:1;auto start=chrono::steady_clock::now();
            FILETIME a,endTime,k,u;GetProcessTimes(GetCurrentProcess(),&a,&endTime,&k,&u);
            auto ticks=[&](){return (ULONGLONG(k.dwHighDateTime+u.dwHighDateTime)<<32)+k.dwLowDateTime+ULONGLONG(u.dwLowDateTime);};
            auto previous=ticks();
            for(int i=0;i<runs;i++)canvas.render(world,frame);
            GetProcessTimes(GetCurrentProcess(),&a,&endTime,&k,&u);
            ofstream("results.txt",ios::app)<<(canvas.hardware?"D3D11":"CPU")<<" cpuMs="<<(ticks()-previous)/(runs*10000.0)<<" ";
            auto ms=chrono::duration<double,milli>(chrono::steady_clock::now()-start).count()/runs;
            auto b=bmi();unsigned bytes=canvas.w*canvas.h*4;
            BITMAPFILEHEADER head{0x4d42,54+bytes,0,0,54};
            ofstream out(argv[3],ios::binary);out.write((char*)&head,14);out.write((char*)&b,40);out.write((char*)canvas.rgb.data(),bytes);
            ofstream("results.txt",ios::app)<<world.parts.size()<<" instances "<<world.tris<<" faces "<<world.cars.size()<<" models, tick "<<frame.tick<<" player "<<frame.body.model<<" traffic "<<frame.traffic.size()<<" peds "<<frame.peds.size()<<" skeletons "<<frame.skeleton.list.size()<<" area "<<frame.area<<" areaParts "<<canvas.areaParts<<" playerPose "<<frame.skeleton.playerPose<<" render "<<ms<<" ms\n";
            return out?0:2;
        }
        WNDCLASSW wc{};wc.hInstance=instance;wc.lpszClassName=L"VCTASRoadView";wc.lpfnWndProc=proc;wc.hCursor=LoadCursor(nullptr,IDC_ARROW);
        RegisterClassW(&wc);
        auto hwnd=CreateWindowW(wc.lpszClassName,preview?L"Road View  |  Snapshot":L"Vice City TAS  |  Road View",WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,920,620,nullptr,nullptr,instance,nullptr);
        if(!hwnd)return 2;
        RECT r{};ifstream cfg(config);float zoom=1;
        if(!preview&&cfg>>r.left>>r.top>>r.right>>r.bottom>>canvas.overhead>>canvas.outline>>zoom>>pinned&&
           MonitorFromRect(&r,MONITOR_DEFAULTTONULL)&&r.right>r.left&&r.bottom>r.top){
            canvas.zoom=clamp(zoom,.45f,3.f);
            SetWindowPos(hwnd,pinned?HWND_TOPMOST:HWND_NOTOPMOST,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_NOACTIVATE);
        }
        ShowWindow(hwnd,SW_SHOWNOACTIVATE);SetTimer(hwnd,1,30,nullptr);
        MSG msg;while(GetMessageW(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}
    }catch(const exception& e){if(batch)ofstream("results.txt",ios::app)<<e.what()<<endl;else if(panel)ofstream(config.parent_path()/L"RoadView.log",ios::app)<<e.what()<<endl;else MessageBoxA(nullptr,e.what(),"Road View",MB_ICONERROR);return 1;}
    return 0;
}
