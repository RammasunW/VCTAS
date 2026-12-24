#pragma once
#include "layout.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>
#include <array>

namespace aim {
struct V {
    float x,y,z;
    V operator-(V b)const{return {x-b.x,y-b.y,z-b.z};}
    V operator*(float k)const{return {x*k,y*k,z*k};}
    float length()const{return std::sqrt(x*x+y*y+z*z);}
    bool valid()const{return length()<10000;}
};
struct Target {
    DWORD id{};
    int slot{},model{};
    V head{},root{};
    std::array<V,56> pose{}; std::array<bool,56> known{}; float range{},u{},v{},miss{};
    int dx{},dy{};
    bool inFront{},candidate{},solved{},limited{};
};
struct View {
    float mat[16]{};
    V eye{},front{};
    float zoom{},sx{},sy{},yaw{},pitch{};
    WORD mode{};
    bool scoped()const{return mode==7||mode==34;}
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
        if(!scoped()||!(sx>0&&sy>0&&sx<0.1f&&sy<0.1f))return;
        // Process_Sniper moves the eye forward after computing the angles.
        const V delta=p-(eye-front*0.4f);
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
struct Scene {
    View cam{};
    std::vector<Target> list;
    Target tommy{};bool playerPose=false;
    int stale{};
    template<class Read> bool scan(Read read,const Layout& layout){
        list.clear();stale=0;playerPose=false;
        BYTE active=0,playerIndex=0;
        DWORD pool=0,header[3]{},player=0,plugin=0;
        BYTE flags[140]{};
        if(!read(layout.peds,pool)||!read(pool,header)||
           header[2]!=140||!read(header[1],flags)||!read(layout.playerIndex,playerIndex)||playerIndex>1||
           !read(layout.players+playerIndex*368,player)||!player||!read(layout.skinPlugin,plugin)||plugin<16||plugin>2048)return false;
        const bool cameraAvailable=read(layout.activeCam,active)&&active<=2;
        const DWORD c=layout.cameras+460*active;
        auto& v=cam;
        const bool projectPeds=cameraAvailable && !(!read(c+12,v.mode)||!read(c+180,v.zoom)||!(v.zoom>=1&&v.zoom<175)||
           !read(c+172,v.pitch)||!read(c+188,v.yaw)||!read(c+360,v.front)||!read(c+372,v.eye)||
           !v.eye.valid()||!(std::abs(v.front.length()-1)<0.02f)||!read(layout.view,v.mat));
           v.sx=v.sy=0; // Viewer only needs pose data, never aim input.
        for(int i=0;i<140;i++){
            const DWORD p=header[0]+i*0x6d8;
            if(flags[i]&128)continue;
            Target t{};float hp=0;WORD model=0;
            if(p!=player&&(!projectPeds||!read(p+0x354,hp)||!(hp>0&&hp<1e6f)))continue;
            if(!read(p+92,model)||!read(p+52,t.root)||
               !t.root.valid()||(p!=player&&(t.root-v.eye).length()>600))continue;
            t.id=(DWORD(model)<<16)|(i<<8)|flags[i]; t.slot=i;t.model=model;
            DWORD cl=0,link=0,h=0,frame=0,tag=0,bones[5]{};
            // CPedIK head slot 2 -> HAnim node ID, not matrix index.
            if(!read(p+76,cl)||!cl||!read(cl+8,link)||link<64||link==cl+8||
               !read(link-64+plugin,h)||!h||!read(h,bones)||!bones[1]||bones[1]>128||
               !read(p+0x1b0,frame)||!frame||!read(frame+20,tag)||tag!=5)continue;
            std::array<DWORD,512> nodes{};
            if(!read(bones[4],nodes.data(),bones[1]*16))continue;
            DWORD j=0;while(j<bones[1]&&nodes[j*4]!=tag)++j;
            if(j==bones[1]||!read(bones[2]+64*j+48,t.head)||!t.head.valid()||
               !((t.head-t.root).length()<2.5f)){++stale;continue;}
            DWORD bike=0;WORD type=0;BYTE riding=0;
            t.candidate=(model==109||model==110)&&read(p+0x3ac,riding)&&riding&&
                read(p+0x3a8,bike)&&bike&&read(bike+92,type)&&type==198;
            std::array<float,128*16> transforms;
            if(!read(bones[2],transforms.data(),bones[1]*64))continue;
            for(DWORD k=0;k<bones[1];++k){
                const DWORD id=nodes[k*4];
                if(id>=t.pose.size())continue;
                auto xyz=transforms.data()+16*k+12;
                t.pose[id]={xyz[0],xyz[1],xyz[2]};
                t.known[id]=(t.pose[id]-t.root).length()<2.5f;
            }
            if(p==player){
                if(t.known[5]&&t.known[3]&&t.known[1]&&(t.pose[5]-t.pose[1]).length()>.12f){
                    tommy=t;playerPose=true;
                }
                continue;
            }
            v.project(t);list.push_back(t);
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
