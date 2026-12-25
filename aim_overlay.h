#pragma once
#include "aim.h"
#include <share.h>
#include "shortcuts.h"
namespace aim {
struct Remote {
    HANDLE process;
    bool operator()(DWORD address,void* out,size_t size)const{
        return address>=65536 && size<=0xffffffffu-address &&
               ReadProcessMemory(process,reinterpret_cast<const void*>(address),out,size,nullptr);
    }
    template<class T>bool operator()(DWORD address,T& out)const{return (*this)(address,&out,sizeof out);}
};
// JP 005C44D6..005C4518 publishes the most recent sniper segment.
// Only sample parked frames. Never interpret a projected ray as a hit.
struct ShotTrace {
    struct Bullet {DWORD weapon,owner;float expiry;DWORD active;V pos,velocity;DWORD damage;};
    static_assert(sizeof(Bullet)==0x2c);
    FILE* file{};
    DWORD target{};
    LONG start{},last{};
    unsigned trial{};
    V goal{},previous{};
    bool known{};
    int flight{};
    ~ShotTrace(){if(file)fclose(file);}
    static float dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
    static float miss(V a,V b,V p,bool ray=false){
        V d=b-a;
        float n=dot(d,d);
        if(!(n>1.e-9f))return -1;
        float s=dot(p-a,d)/n;
        return (a+d*(ray?(std::max)(0.f,s):std::clamp(s,0.f,1.f))-p).length();
    }
    void begin(const std::filesystem::path& dir,LONG cursor,const Target& t,const Scout& scout){
        if(!file){
            file=_wfsopen((dir/L"sniper-shots.csv").c_str(),L"wx",_SH_DENYWR);
            if(!file)return;
            fputs("trial,cursor,movie,elapsed,target,slot,flight,scheduled,goalX,goalY,goalZ,tracked,estimated,hx,hy,hz,hp,armour,part507,bleed56a,segment,ax,ay,az,bx,by,bz,bullet,active,weapon,goalMiss,goalRayMiss,headMiss,previousHeadMiss,headRayMiss,headDrift,step\n",file);
        }
        ++trial;start=cursor;last=cursor-1;target=t.id;goal=scout.hit;flight=scout.flight;known=false;
    }
    void sample(Remote read,LONG cursor,LONG movie,const Scene& scene){
        if(!target||!file||cursor==last)return;
        if(cursor<last||cursor-start>45){target=0;return;}
        const auto slot=(target>>8)&255;
        const auto it=std::find_if(scene.list.begin(),scene.list.end(),[&](const Target& t){return t.id==target;});
        bool found=it!=scene.list.end();
        V head=found?it->head:V{};
        DWORD pool{},header[3]{},player{};BYTE flag{},pi{},part=255,bleed=255,valid{};
        float hp=-1,armour=-1;
        if(read(vc::A(0x97c2b4),pool)&&read(pool,header)&&slot<header[2]&&read(header[1]+slot,flag)&&flag==BYTE(target)){
            DWORD ped=header[0]+slot*0x6d8;
            WORD model{};
            if(read(ped+92,model)&&model==(target>>16)){
                read(ped+0x354,hp);read(ped+0x358,armour);read(ped+0x507,part);read(ped+0x56a,bleed);
            }
        }
        V a{},b{};
        bool segment=read(vc::A(0xa0db4b),valid)&&valid&&read(vc::A(0xa0a954),a)&&read(vc::A(0xa0cde0),b)&&a.valid()&&b.valid();
        int index=-1,active=-1,weapon=-1;
        Bullet bullets[100]{};
        if(segment&&read(vc::A(0xa0db0b),pi)&&pi<2&&read(vc::A(0x947d30)+pi*368,player)&&player&&read(vc::A(0x77cb58),bullets)){
            for(int i=0;i<100;++i){
                auto& q=bullets[i];
                if(q.owner!=player||(q.weapon!=28&&q.weapon!=29)||!((q.pos-b).length()<.001f))continue;
                index=i;active=int(q.active&255);weapon=int(q.weapon);
                if(active)break;
            }
        }
        fprintf(file,"%u,%ld,%ld,%ld,%lu,%lu,%d,%d,%.6f,%.6f,%.6f,%d,%d,%.6f,%.6f,%.6f,%.2f,%.2f,%u,%u,%d,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%d,%d,%d,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f\n",
            trial,cursor,movie,cursor-start,target,slot,flight,int(cursor-start==flight+1),goal.x,goal.y,goal.z,
            int(found),int(found&&it->estimated),head.x,head.y,head.z,hp,armour,unsigned(part),unsigned(bleed),
            int(segment),a.x,a.y,a.z,b.x,b.y,b.z,index,active,weapon,
            segment?miss(a,b,goal):-1.f,segment?miss(a,b,goal,true):-1.f,
            segment&&found?miss(a,b,head):-1.f,segment&&known&&cursor==last+1?miss(a,b,previous):-1.f,
            segment&&found?miss(a,b,head,true):-1.f,found?(head-goal).length():-1.f,scene.step);
        fflush(file);last=cursor;previous=head;known=found;
    }
};

struct Overlay {
    ShotTrace shots;
    HWND surface{};
    Scene scene{};
    Scout scout{};
    decltype(scene.tracks) savedTracks{};
    bool observed{},autoQueued{};
    DWORD selected{};
    bool visible=false;
    LONG last=-1;
    RECT area{};
    std::filesystem::path tracePath;
    FILE* trace{};
    unsigned segment{};
    LONG movieFrame=-1;
    ~Overlay(){if(trace)fclose(trace);if(surface)DestroyWindow(surface);}
    void hide(){if(surface&&IsWindowVisible(surface))ShowWindow(surface,SW_HIDE);last=-1;}
    bool update(HWND game,HANDLE reader,LONG cursor,int key,int& dx,int& dy){
        if(key==17){visible=!visible;selected=0;scout={};}
        if(key==18)scout={};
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
        if(key==17 && !tracePath.empty()){
            ++segment;
            if(!trace && (trace=_wfsopen(tracePath.c_str(),L"wx",_SH_DENYWR))!=nullptr){
                fputs("segment,cursor,movie,slot,generation,model,hp,riding,vehicle,vehicleModel,vehicleRead,vx,vy,vz,rootRead,x,y,z,clump,hierarchy,matrices,tag,headRead,hx,hy,hz,headDistance,bone,result,inFront,solved,u,v,mode,fov,eyeX,eyeY,eyeZ,frontX,frontY,frontZ,event,age,predX,predY,predZ,errorM,translationErrorM\n",trace);
            }
        }
        if(scout.id && cursor==scout.start && scout.last>cursor)scene.tracks=savedTracks;
        const bool ok=scene.scan(Remote{reader},trace,segment,cursor,movieFrame);
        if(trace)fflush(trace);
        if(key==17 || !ok)printf("passenger trace segment=%u cursor=%ld movie=%ld scan=%d log=%d\n",segment,cursor,movieFrame,int(ok),int(trace!=nullptr));
        auto& list=scene.list;
        auto it=std::find_if(list.begin(),list.end(),[&](const Target& t){return t.id==selected;});
        const bool lost=selected&&it==list.end();
        if(key==18&&it!=list.end())++it;
        if(it==list.end()&&!list.empty()&&(!lost||key==18||key==17))it=list.begin();
        const bool found=it!=list.end();
        if(found)selected=it->id;
        if(key==20){
            if(scout.id)scout={};
            else if(found){scout.begin(scene.cam,*it,cursor);savedTracks=scene.tracks;}
        }
        scout.observe(scene.cam,found?&*it:nullptr,cursor,scene.step);
        observed=found && scout.restore(scene.cam,*it,cursor);
        const bool queue=key==19&&found&&it->solved&&(!scout.id||observed);
        if(key==20 || (scout.flight && cursor==scout.last && !key) || (observed && key==19)){
            std::printf("aim scout start=%ld cursor=%ld target=%lu flight=%d observed=%d hit=%.4f,%.4f,%.4f queue=%d\n",
                scout.start,cursor,scout.id,scout.flight,int(observed),scout.hit.x,scout.hit.y,scout.hit.z,int(queue));
            std::fflush(stdout);
        }
        if(queue){dx=it->dx;dy=it->dy;}
        if(queue && observed && !tracePath.empty())shots.begin(tracePath.parent_path(),cursor,*it,scout);
        if(key==20)shots.target=0;
        if(ok)shots.sample(Remote{reader},cursor,movieFrame,scene);
        HDC screen=GetDC(surface);
        draw(screen,w,h,queue||autoQueued,ok,lost,found?&*it:nullptr,key,cursor);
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
            const auto color=t.estimated?RGB(255,125,240):(chosen?gold:mint);
            SetDCPenColor(dc,color);SetTextColor(dc,color);
            const int rad=chosen?9:5;
            Ellipse(dc,pt.x-rad,pt.y-rad,pt.x+rad+1,pt.y+rad+1);
            char label[32];sprintf_s(label,"%d%s",t.slot,t.estimated?" ~":t.candidate?" *":"");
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
        auto keyName=[](int id,const char* fallback){auto label=shortcuts::get(id).label;return label.empty()?std::string(fallback):label;};
        line(12,(" AIM LAB   "+keyName(17,"Num/")+" hide   "+keyName(18,"Num*")+" next   "+keyName(19,"Num+")+" queue   "+keyName(21,"Num0")+" auto   "+keyName(20,"Num-")+" manual/reset").c_str());
        char text[192];
        sprintf_s(text," Log %u | %zu heads | %d stale | camera %u | FOV %.2f ",trace?segment:0u,list.size(),scene.stale,scene.cam.mode,scene.cam.zoom);
        if(tracePath.empty())sprintf_s(text," %zu heads | %d stale | camera %u | FOV %.2f ",list.size(),scene.stale,scene.cam.mode,scene.cam.zoom);
        line(31,text);
        if(shots.target && cursor>=shots.start && cursor-shots.start<=45){
            sprintf_s(text," Shot log #%u   +%ld   expected +%d ",shots.trial,cursor-shots.start,shots.flight+1);
            line(134,text);
        }
        if(found){
            SetTextColor(dc,gold);
            sprintf_s(text," #%d model %d%s | %.1fm | %.2f %.2f %.2f ",it->slot,it->model,it->estimated?" EST":it->candidate?" Sanchez *":"",it->range,it->head.x,it->head.y,it->head.z);
            line(50,text);
            if(it->solved){
                sprintf_s(text," %s X %+d  Y %+d | %s | lead %.2fm | residual %.3fm ",queue?"QUEUED":"Next",it->dx,it->dy,it->limited?"partial turn":"estimate",it->lead.length(),it->miss);
                line(69,text);
                if(it->flight>0){
                    sprintf_s(text," Sniper flight %df | fire on step after aim | constant velocity ",it->flight);
                    line(88,text);
                }
            }else if(it->flight<0)line(69," No predicted sniper intercept | step and recalculate ");
            else if(scene.cam.scoped()||scene.cam.follow())line(69," Check camera, sensitivity or elevation | queue disabled ");else line(69," Use on-foot mouse view or first-person weapon aim ");
            if(key){std::printf("aim cursor=%ld slot=%d model=%d head=%.4f,%.4f,%.4f fov=%.4f gain=%.7f,%.7f pitch=%.7f mouse=%d,%d queue=%d\n",cursor,it->slot,it->model,it->head.x,it->head.y,it->head.z,scene.cam.zoom,scene.cam.sx,scene.cam.sy,scene.cam.pitch,it->dx,it->dy,int(queue));std::fflush(stdout);}
        }else line(50,!ok?" Camera or pool unavailable ":lost?" Target lost | * select again ":" No valid heads ");
        if(scout.id){
            SetTextColor(dc,gold);
            if(!observed && scout.flight){
                sprintf_s(text," Measured flight %df | return to starting checkpoint ",scout.flight);
                line(88,text);
            }
            if(scout.invalid)line(110," Scout interrupted | reset, return to checkpoint and retry ");
            else if(!scout.flight)line(110," Scouting | step without firing until ready | queue disabled ");
            else if(observed)line(110,queue?" AIM QUEUED | step once, then fire next step ":" Observed head ready | queue, step once, fire next step ");
            else line(110," Head sampled | reload exact starting checkpoint | queue disabled ");
        }
        BitBlt(screen,0,0,w,h,dc,0,0,SRCCOPY);
        SelectObject(dc,hollow);SelectObject(dc,pen);SelectObject(dc,old);DeleteObject(bmp);DeleteDC(dc);
    }
};
}
