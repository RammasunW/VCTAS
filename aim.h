#pragma once
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>
#include <array>
#include "game_layout.h"

namespace aim {
struct V {
    float x,y,z;
    V operator+(V b)const{return {x+b.x,y+b.y,z+b.z};}
    V operator-(V b)const{return {x-b.x,y-b.y,z-b.z};}
    V operator*(float k)const{return {x*k,y*k,z*k};}
    float length()const{return std::sqrt(x*x+y*y+z*z);}
    bool valid()const{return length()<10000;}
};
struct Target {
    DWORD id{};
    int slot{},model{};
    V head{},root{},lead{};
    std::array<V,56> pose{}; std::array<bool,56> known{}; float range{},u{},v{},miss{};
    int dx{},dy{},flight{};
    bool estimated{},inFront{},candidate{},solved{},limited{};
};
struct View {
    float mat[16]{};
    V eye{},front{};
    float zoom{},sx{},sy{},yaw{},pitch{};
    WORD mode{};
    V pivot{};
    float clippedDistance{};
    float crossX{},crossY{},aspect{};
    bool scoped()const{return mode==7||mode==34||mode==8;}
    bool follow()const{return mode==4;}
    // JP camera update uses two FLD [absolute] instructions. Some patches
    // redirect the second load to the first slider. Never follow arbitrary addresses.
    template<class Read> bool gains(Read read){
        sx=sy=0;
        if(!scoped()&&!follow())return true;
        auto gain=[&](DWORD instruction,float& value){
            WORD op=0;DWORD source=0;
            return read(instruction,op)&&op==0x05d9&&read(instruction+2,source)&&
                (source==vc::A(0x94abd8)||source==vc::A(0xa0a974))&&read(source,value)&&value>0&&value<0.1f;
        };
        if(follow())return gain(vc::A(0x47c484),sx)&&gain(vc::A(0x47c494),sy);
        if(mode==8)return gain(vc::A(0x47a855),sx)&&gain(vc::A(0x47a862),sy);
        return gain(vc::A(mode==7?0x479aba:0x47b3bc),sx)&&gain(vc::A(mode==7?0x479ac7:0x47b3ca),sy);
    }
    // JP 46FC91: the third-person firing ray is offset from the view
    // direction. The camera also orbits the ped as the mouse moves.
    void followAim(Target& t)const{
        constexpr float pi=3.141592654f;
        const V p=t.head+t.lead-pivot;
        const float h=std::hypot(p.x,p.y);
        if(h<.1f || !p.valid() || !std::isfinite(yaw+pitch))return;
        const float rx=std::tan((crossX-.5f)*aspect*zoom*.9f*pi/180);
        const float ry=std::tan((.5f-crossY)*zoom*.9f*pi/180);
        const float kx=-2.5f*sx*zoom/80,ky=4*sy*zoom/80;
        float a=std::atan2(p.y,p.x),b=std::atan2(p.z,h);
        // Solve right and up residuals in the rotating camera basis.
        auto error=[&](float az,float el,float& x,float& y){
            const float f=p.x*std::cos(az)+p.y*std::sin(az);
            const float depth=f*std::cos(el)+p.z*std::sin(el)+
                (clippedDistance>0?clippedDistance:1.7f+2*std::cos(el));
            x=p.x*std::sin(az)-p.y*std::cos(az)-rx*depth;
            y=p.z*std::cos(el)-f*std::sin(el)-ry*depth;
            return depth;
        };
        for(int i=0;i<8;++i){
            float x,y;
            error(a,b,x,y);
            a-=x/h;
            b+=y/p.length();
        }
        float x,y;
        if(error(a,b,x,y)<.1f || !(std::hypot(x,y)<.003f) ||
           b>pi/4 || b< -1.56207f)return;
        const float dx=std::round(std::remainder(a-yaw-pi,2*pi)/kx);
        const float dy=std::round((b-pitch)/ky);
        if(!std::isfinite(dx)||!std::isfinite(dy))return;
        t.limited=std::abs(dx)>1024||std::abs(dy)>1024;
        t.dx=int((std::clamp)(dx,-1024.f,1024.f));
        t.dy=int((std::clamp)(dy,-1024.f,1024.f));
        error(yaw+pi+t.dx*kx,pitch+t.dy*ky,x,y);
        t.miss=std::hypot(x,y);
        t.solved=true;
    }
    // JP types 28/29: 5CC676 scales front by 16, 5C3C5D advances
    // by velocity * 0.5 * timeStep. 4A3EAE updates bullets before World.
    // Queue aim now, fire on the following World update. The first segment
    // then sees the target after two World updates. No shooter inheritance.
    void predict(Target& t,V targetMove,V playerMove,float step)const{
        t.lead=targetMove-playerMove;
        if(mode!=7)return;
        t.flight=-1;
        if(!(step>0 && step<=3))return;
        const V start=eye-front*.4f+playerMove;
        // 5C4626 sets expiry to gameMs + 1000. Bound work at extreme slow motion.
        for(int n=1;n<=300 && (n-1)*step<=50.f;++n){
            const V predicted=t.head+targetMove*float(n+1);
            const float distance=(predicted-start).length()-.4f;
            const float segment=8.f*step;
            if(!(distance>0))return;
            if(distance>segment*n)continue;
            // An approaching target can cross a segment boundary between checks.
            if(distance<segment*(n-1))return;
            t.lead=targetMove*float(n+1)-playerMove;
            t.flight=n;
            return;
        }
    }
    void project(Target& t)const{
        const V p=t.head;
        auto coord=[&](int i){return p.x*mat[i]+p.y*mat[i+4]+p.z*mat[i+8]+mat[i+12];};
        const float depth=coord(1);
        t.range=(p-eye).length();
        if(depth>0.05f){
            const float scale=0.5f/(depth*std::tan(zoom*0.00872664626f));
            // JP inverse camera matrix stores the left axis in column zero.
            t.u=-coord(0)*scale;
            t.v=-coord(2)*scale;
            t.inFront=std::isfinite(t.u)&&std::isfinite(t.v);
        }
        if(t.flight<0)return;
        if(!(sx>0&&sy>0&&sx<0.1f&&sy<0.1f))return;
        if(follow()){followAim(t);return;}
        if(!scoped())return;
        // Process_Sniper moves the eye forward after computing the angles.
        const V delta=p+t.lead-(eye-front*0.4f);
        const float horizontal=std::hypot(delta.x,delta.y);
        if(!(horizontal>0.01f))return;
        const float a=std::remainder(std::atan2(delta.y,delta.x)-yaw,6.283185307f);
        const float elevation=std::atan2(delta.z,horizontal);
        if(elevation>1.047198f||elevation< -1.56207f)return;
        const float b=elevation-pitch;
        const float kx=-3*sx*zoom/80,ky=4*sy*zoom/80;
        const float x=std::round(a/kx),y=std::round(b/ky);
        if(!std::isfinite(x)||!std::isfinite(y))return;
        t.limited=std::abs(x)>1024||std::abs(y)>1024;
        t.dx=int((std::clamp)(x,-1024.f,1024.f));
        t.dy=int((std::clamp)(y,-1024.f,1024.f));
        t.miss=std::hypot(horizontal*(a-kx*t.dx),delta.length()*(b-ky*t.dy));
        t.solved=true;
    }
};
// Physical velocity is in game units per 20 ms. Use the previous simulation step.
template<class Read> V displacement(Read read,DWORD body,float step){
    V speed{};
    if(body<65536 || body>0xffffff00u || !(step>0 && step<=3) ||
       !read(body+0x70,speed) || !(speed.length()<3))return {};
    return speed*step;
}
// Session-only observation, deliberately outside the game's rollback state.
struct Scout {
    DWORD id{};
    LONG start{},last{};
    V head{},eye{},origin{},hit{};
    float yaw{},pitch{},zoom{},distance{};
    int flight{};
    bool invalid{};
    void begin(const View& c,const Target& t,LONG cursor){
        *this={};
        if(c.mode!=7 || !t.id)return;
        id=t.id; start=last=cursor; head=t.head; eye=c.eye;
        yaw=c.yaw; pitch=c.pitch; zoom=c.zoom;
    }
    void observe(const View& c,const Target* t,LONG cursor,float step){
        if(!id || invalid || flight || cursor==last)return;
        if(cursor!=last+1 || !t || t->id!=id || c.mode!=7 ||
           std::abs(zoom-c.zoom)>.01f || !(step>0 && step<=3)){
            invalid=true;return;
        }
        last=cursor;
        if(cursor==start+1){
            // Camera at the end of the aim step launches the following shot.
            origin=c.eye-c.front*.4f;
            return;
        }
        const float d=(t->head-origin).length()-.4f;
        const float next=distance+8*step;
        if(!(d>=distance) || distance>400 || cursor-start>301){invalid=true;return;}
        if(d<=next){hit=t->head;flight=int(cursor-start-1);}
        distance=next;
    }
    bool restore(const View& c,Target& t,LONG cursor)const{
        if(!flight || invalid || cursor!=start || t.id!=id || c.mode!=7 ||
           (t.head-head).length()>.05f || (c.eye-eye).length()>.05f ||
           std::abs(c.yaw-yaw)>.001f || std::abs(c.pitch-pitch)>.001f ||
           std::abs(c.zoom-zoom)>.01f)return false;
        t.lead=(hit-t.head)- (origin-(c.eye-c.front*.4f));
        t.flight=flight;t.solved=false;t.limited=false;t.dx=t.dy=0;
        c.project(t);
        return t.solved;
    }
};
struct Basis {
    struct Axis {V v;DWORD pad;} a[3];
    static float dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
    V local(V d)const{return {dot(d,a[0].v),dot(d,a[1].v),dot(d,a[2].v)};}
    V world(V d)const{return a[0].v*d.x+a[1].v*d.y+a[2].v*d.z;}
    bool valid()const{
        for(int i=0;i<3;++i)
            if(!(std::abs(a[i].v.length()-1)<.015f && std::abs(dot(a[i].v,a[(i+1)%3].v))<.015f))return false;
        return true;
    }
};
struct Estimate {
    V point{};
    LONG age{};
    float error=-1,translationError=-1;
    const char* event="none";
};
struct HeadTrack {
    DWORD id{},vehicle{},hierarchy{};
    LONG last{},sample{};
    V raw{},root{},offset{};
    bool ready{},gap{};
    Estimate update(Target& t,DWORD car,DWORD h,LONG cursor,const Basis& basis){
        Estimate e{};
        const float length=(t.head-t.root).length();
        // Only seed from the observed seated pose. A short frozen interval
        // can still pass the overlay's general 2.5 m sanity check.
        const bool seated=std::abs(length-.446f)<.012f;
        if(id!=t.id||vehicle!=car||hierarchy!=h||cursor<last||cursor-sample>180){
            *this={};id=t.id;vehicle=car;hierarchy=h;
        }
        const bool repeated=ready && cursor==last;
        last=cursor;
        if(ready){
            e.point=t.root+basis.world(offset);
            e.age=cursor-sample;
            const bool frozen=(raw-t.head).length()<.0001f;
            if(frozen||!seated){
                if((root-t.root).length()>.001f||!seated||gap){
                    gap=true;t.estimated=true;t.head=e.point;
                    e.event=repeated?"repeat":"estimate";
                }
                return e;
            }
            if(repeated)return e;
            e.error=(t.head-e.point).length();
            e.translationError=(t.head-(t.root+(raw-root))).length();
            e.event=gap?"refresh":"live";
        }else if(!seated){e.event="unseeded";return e;}
        else e.event="seed";
        raw=t.head;root=t.root;sample=cursor;offset=basis.local(raw-root);
        gap=false;ready=true;
        return e;
    }
};

struct Scene {
    std::array<HeadTrack,140> tracks{};
    float step{};
    View cam{};
    std::vector<Target> list;
    int stale{};
    template<class Read> bool scan(Read read,FILE* trace=nullptr,unsigned segment=0,LONG cursor=0,LONG movie=-1){
        list.clear();stale=0;
        BYTE active=0,playerIndex=0;
        DWORD pool=0,header[3]{},player=0,plugin=0;
        BYTE flags[140]{};
        if(!read(vc::A(0x7e1706),active)||active>2||!read(vc::A(0x97c2b4),pool)||!read(pool,header)||
           header[2]!=140||!read(header[1],flags)||!read(vc::A(0xa0db0b),playerIndex)||playerIndex>1||
           !read(vc::A(0x947d30)+playerIndex*368,player)||!player||!read(vc::A(0x7870bc),plugin)||plugin<16||plugin>2048)return false;
        const DWORD c=vc::A(0x7e1818)+460*active;
        auto& v=cam;
        if(!read(c+12,v.mode)||!read(c+180,v.zoom)||!(v.zoom>=1&&v.zoom<175)||
           !read(c+172,v.pitch)||!read(c+188,v.yaw)||!read(c+360,v.front)||!read(c+372,v.eye)||
           !v.eye.valid()||!(std::abs(v.front.length()-1)<0.02f)||!read(vc::A(0x7e1eb0),v.mat))return false;
        BYTE mouse=0;DWORD tracked=0;
        if(!v.gains(read) || (v.follow() && (
           !read(vc::A(0xa0db5c),mouse)||!mouse||!read(c+0x1b0,tracked)||tracked!=player||
           !read(c+0x120,v.pivot)||!v.pivot.valid()||
           !read(vc::A(0xa0a92c),v.crossX)||!read(vc::A(0xa0a934),v.crossY)||!read(vc::A(0x94ad40),v.aspect)||
           !(v.crossX>0&&v.crossX<1&&v.crossY>0&&v.crossY<1&&v.aspect>.4f&&v.aspect<5))))
            v.sx=v.sy=0;
        v.clippedDistance=0;
        if(v.follow() && v.sx>0){
            const float d=(v.pivot-v.eye).length();
            if(d>0 && d<1.7f+2*std::cos(v.pitch)-.03f)v.clippedDistance=d;
        }
        step=0;
        if(!read(vc::A(0x97242c),step))step=0;
        const V playerMove=displacement(read,player,step);
        for(int i=0;i<140;i++){
            const DWORD p=header[0]+i*0x6d8;
            if((flags[i]&128)||player==p){tracks[i]={};continue;}
            Target t{};float hp=0;WORD model=0;
            DWORD cl=0,link=0,h=0,frame=0,tag=0,bones[5]{},bike=0;
            WORD type=0;BYTE riding=0;
            std::array<DWORD,512> nodes{};
            bool headRead=false,rootRead=false;
            auto inspect=[&]() -> const char* {
                rootRead=read(p+52,t.root);
                if(!read(p+92,model)||!read(p+0x354,hp)||!rootRead)return "entity_read";
                t.id=(DWORD(model)<<16)|(i<<8)|flags[i]; t.slot=i;t.model=model;
                if(!read(p+76,cl)||!cl)return "no_clump";
                if(!read(cl+8,link)||link<64||link==cl+8)return "no_atomic";
                if(!read(link-64+plugin,h)||!h||!read(h,bones)||!bones[1]||bones[1]>128)return "no_hierarchy";
                if(!read(p+0x1b0,frame)||!frame||!read(frame+20,tag)||tag!=5)return "head_tag";

                if(!read(bones[4],nodes.data(),bones[1]*16))return "node_read";
                DWORD j=0;while(j<bones[1]&&nodes[j*4]!=tag)++j;
                if(j==bones[1])return "no_head";
                headRead=read(bones[2]+64*j+48,t.head);
                if(!headRead||!t.head.valid())return "head_read";
                if(!((t.head-t.root).length()<2.5f))return "stale";
                return "ok";
            };
            const char* bone=inspect();
            const char* result=!rootRead||!t.root.valid()?"root":!(hp>0&&hp<1e6f)?"health":
                (t.root-v.eye).length()>600?"range":bone;
            const bool aboard=read(p+0x3ac,riding)&&riding&&read(p+0x3a8,bike)&&bike;
            const V raw=t.head;
            Estimate pred{};
            Basis basis{};
            if(aboard && read(bike+92,type) && type==217 && headRead && raw.valid() &&
               (!strcmp(result,"ok")||!strcmp(result,"stale")) && read(p+4,basis) && basis.valid()){
                pred=tracks[i].update(t,bike,h,cursor,basis);
                if(t.estimated)result="estimated";
            }else tracks[i]={};
            auto logRow=[&](){
                if(!trace)return;
                V vehicle{};
                const bool vehicleRead=aboard&&read(bike+92,type)&&read(bike+52,vehicle);
                fprintf(trace,"%u,%ld,%ld,%d,%u,%u,%.2f,%u,%08lx,%u,%d,%.5f,%.5f,%.5f,%d,%.5f,%.5f,%.5f,%08lx,%08lx,%08lx,%lu,%d,%.5f,%.5f,%.5f,%.5f,%s,%s,%d,%d,%.5f,%.5f,%u,%.3f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%s,%ld,%.6f,%.6f,%.6f,%.6f,%.6f\n",
                    segment,cursor,movie,i,unsigned(flags[i]),unsigned(model),hp,unsigned(riding),bike,unsigned(type),
                    int(vehicleRead),vehicle.x,vehicle.y,vehicle.z,int(rootRead),t.root.x,t.root.y,t.root.z,
                    cl,h,bones[2],tag,int(headRead),raw.x,raw.y,raw.z,
                    headRead?(raw-t.root).length():-1.,bone,result,int(t.inFront),int(t.solved),t.u,t.v,
                    unsigned(v.mode),v.zoom,v.eye.x,v.eye.y,v.eye.z,v.front.x,v.front.y,v.front.z,
                    pred.event,pred.age,pred.point.x,pred.point.y,pred.point.z,pred.error,pred.translationError);
            };
            if(!t.estimated && strcmp(result,"ok")!=0){
                if(!strcmp(result,"stale")||!strcmp(result,"no_head")||!strcmp(result,"head_read"))++stale;
                logRow();continue;
            }

            t.candidate=(model==109||model==110)&&aboard&&read(bike+92,type)&&type==198;
            v.predict(t,displacement(read,aboard?bike:p,step),playerMove,step);
            for(DWORD k=0;!t.estimated && k<bones[1];++k){
                const DWORD id=nodes[k*4];
                if(id<t.pose.size()&&read(bones[2]+64*k+48,t.pose[id])&&(t.pose[id]-t.root).length()<2.5f)t.known[id]=true;
            }
            v.project(t);logRow();list.push_back(t);
        }
        std::sort(list.begin(),list.end(),[](const Target& a,const Target& b){
            if(a.candidate!=b.candidate)return a.candidate;
            if(a.inFront!=b.inFront)return a.inFront;
            if(!a.candidate && a.inFront && b.inFront){
                const float da=a.u*a.u+a.v*a.v,db=b.u*b.u+b.v*b.v;
                if(da!=db)return da<db;
            }
            return a.slot<b.slot;
        });
        return true;
    }
};
}
