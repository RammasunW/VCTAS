#pragma once
#include "aim.h"
namespace aim {
struct Remote {
    HANDLE process;
    bool operator()(DWORD address,void* out,size_t size)const{
        return address>=65536 && size<=0xffffffffu-address &&
               ReadProcessMemory(process,reinterpret_cast<const void*>(address),out,size,nullptr);
    }
    template<class T>bool operator()(DWORD address,T& out)const{return (*this)(address,&out,sizeof out);}
};
struct Overlay {
    HWND surface{};
    Scene scene{};
    DWORD selected{};
    bool visible=false;
    LONG last=-1;
    RECT area{};
    ~Overlay(){if(surface)DestroyWindow(surface);}
    void hide(){if(surface&&IsWindowVisible(surface))ShowWindow(surface,SW_HIDE);last=-1;}
    bool update(HWND game,HANDLE reader,LONG cursor,int key,int& dx,int& dy){
        if(key==17){visible=!visible;selected=0;}
        if(!visible){hide();return false;}
        RECT r{};GetClientRect(game,&r);MapWindowPoints(game,nullptr,reinterpret_cast<POINT*>(&r),2);
        const int w=r.right-r.left,h=r.bottom-r.top;
        if(w<160||h<120){hide();return false;}
        if(!key&&last==cursor&&EqualRect(&area,&r))return false;
        area=r;last=cursor;
        if(!surface){
            surface=CreateWindowExW(WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,
                L"STATIC",L"TAS aim",WS_POPUP,0,0,w,h,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
            if(!surface||!SetLayeredWindowAttributes(surface,0,255,LWA_COLORKEY)){hide();return false;}
        }
        SetWindowPos(surface,HWND_TOPMOST,r.left,r.top,w,h,SWP_NOACTIVATE|SWP_SHOWWINDOW);
        MSG msg{};
        while(PeekMessageW(&msg,surface,0,0,PM_REMOVE))DispatchMessageW(&msg);
        const bool ok=scene.scan(Remote{reader});
        auto& list=scene.list;
        auto it=std::find_if(list.begin(),list.end(),[&](const Target& t){return t.id==selected;});
        const bool lost=selected&&it==list.end();
        if(key==18&&it!=list.end())++it;
        if(it==list.end()&&!list.empty()&&(!lost||key==18||key==17))it=list.begin();
        const bool found=it!=list.end();
        if(found)selected=it->id;
        const bool queue=key==19&&found&&it->solved;
        if(queue){dx=it->dx;dy=it->dy;}
        HDC screen=GetDC(surface);
        draw(screen,w,h,queue,ok,lost,found?&*it:nullptr,key,cursor);
        ReleaseDC(surface,screen);
        return queue;
    }
    void draw(HDC screen,int w,int h,bool queue,bool ok,bool lost,const Target* it,int key,LONG cursor){
        const bool found=it!=nullptr;
        const auto& list=scene.list;
        HDC dc=CreateCompatibleDC(screen);
        HBITMAP bmp=CreateCompatibleBitmap(screen,w,h);
        const auto old=SelectObject(dc,bmp);
        PatBlt(dc,0,0,w,h,BLACKNESS);
        const auto hollow=SelectObject(dc,GetStockObject(HOLLOW_BRUSH));
        const auto pen=SelectObject(dc,GetStockObject(DC_PEN));
        SetBkMode(dc,TRANSPARENT);
        const COLORREF gold=RGB(255,212,76),mint=RGB(75,255,219);
        auto pixel=[&](const Target& t,POINT& xy){
            if(!t.inFront||std::abs(t.u)>0.51f||std::abs(t.v)>float(h)/w*0.51f)return false;
            xy={LONG(w*(0.5f+t.u)),LONG(h*0.5f+w*t.v)};return true;
        };
        for(const auto& t:list){
            POINT pt{};if(!pixel(t,pt))continue;
            const bool chosen=t.id==selected;
            const auto color=chosen?gold:mint;
            SetDCPenColor(dc,color);SetTextColor(dc,color);
            const int rad=chosen?9:5;
            Ellipse(dc,pt.x-rad,pt.y-rad,pt.x+rad+1,pt.y+rad+1);
            char label[32];sprintf_s(label,"%d%s",t.slot,t.candidate?" *":"");
            if(t.candidate){
                const int shift=t.model==109?1:-1;
                MoveToEx(dc,pt.x+shift*rad,pt.y,nullptr);
                LineTo(dc,pt.x+shift*24,pt.y-18);
                TextOutA(dc,pt.x+(shift>0?25:-57),pt.y-26,label,lstrlenA(label));
            }else TextOutA(dc,pt.x+10,pt.y-8,label,lstrlenA(label));
            if(!chosen)continue;
            constexpr int edges[][2]={{5,4},{4,3},{3,2},{2,1},{3,31},{31,32},{32,33},{33,34},
                {3,21},{21,22},{22,23},{23,24},{1,41},{41,42},{42,43},{1,51},{51,52},{52,53}};
            for(auto& edge:edges){
                if(!t.known[edge[0]]||!t.known[edge[1]])continue;
                Target a{},b{};a.head=t.pose[edge[0]];b.head=t.pose[edge[1]];
                scene.cam.project(a);scene.cam.project(b);
                POINT u{},v{};if(pixel(a,u)&&pixel(b,v)){MoveToEx(dc,u.x,u.y,nullptr);LineTo(dc,v.x,v.y);}
            }
        }
        SetBkMode(dc,OPAQUE);SetBkColor(dc,RGB(15,25,37));SetTextColor(dc,mint);
        auto line=[&](int y,const char* str){TextOutA(dc,12,y,str,lstrlenA(str));};
        line(12," AIM LAB   / hide   * next   + queue   (numpad) ");
        char text[192];
        sprintf_s(text," %zu heads | %d stale | camera %u | FOV %.2f ",list.size(),scene.stale,scene.cam.mode,scene.cam.zoom);
        line(31,text);
        if(found){
            SetTextColor(dc,gold);
            sprintf_s(text," #%d model %d%s | %.1fm | %.2f %.2f %.2f ",it->slot,it->model,it->candidate?" Sanchez *":"",it->range,it->head.x,it->head.y,it->head.z);
            line(50,text);
            if(it->solved){
                sprintf_s(text," %s X %+d  Y %+d | %s | lead %.2fm | residual %.3fm ",queue?"QUEUED":"Next",it->dx,it->dy,it->limited?"partial turn":"estimate",it->lead.length(),it->miss);
                line(69,text);
            }else if(scene.cam.scoped()||scene.cam.follow())line(69," Check camera, sensitivity or elevation | queue disabled ");else line(69," Use on-foot mouse view or first-person weapon aim ");
            if(key){std::printf("aim cursor=%ld slot=%d model=%d head=%.4f,%.4f,%.4f fov=%.4f gain=%.7f,%.7f pitch=%.7f mouse=%d,%d queue=%d\n",cursor,it->slot,it->model,it->head.x,it->head.y,it->head.z,scene.cam.zoom,scene.cam.sx,scene.cam.sy,scene.cam.pitch,it->dx,it->dy,int(queue));std::fflush(stdout);}
        }else line(50,!ok?" Camera or pool unavailable ":lost?" Target lost | * select again ":" No valid heads ");
        BitBlt(screen,0,0,w,h,dc,0,0,SRCCOPY);
        SelectObject(dc,hollow);SelectObject(dc,pen);SelectObject(dc,old);DeleteObject(bmp);DeleteDC(dc);
    }
};
}
