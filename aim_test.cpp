#include "aim_overlay.h"
#include <cassert>
int main(){
    aim::View c{};
    for(WORD mode:{WORD(4),WORD(7),WORD(8),WORD(34)})for(int kind:{0,1,2,3}){
        c.mode=mode;
        auto mock=[&](DWORD at,auto& out){
            DWORD x=mode==7?0x479aba:0x47b3bc,y=mode==7?0x479ac7:0x47b3ca;
            if(mode==4){x=0x47c484;y=0x47c494;}
            if(mode==8){x=0x47a855;y=0x47a862;}
            auto set=[&](auto v){if constexpr(sizeof(out)!=sizeof(v))return false;else {memcpy(&out,&v,sizeof(v));return true;}};
            if(at==x||at==y)return set(WORD(kind==3?0:0x05d9));
            if(at==x+2||at==y+2)return set(DWORD(kind==2?0x777777:(at==y+2&&kind==0?0xa0a974:0x94abd8)));
            if(at==0xa0a974||at==0x94abd8)return set(at==0x94abd8?.0005f:.003f);
            return false;
        };
        assert(c.gains(mock)==(kind<2));
        if(kind<2)assert(c.sy==(kind?.0005f:.003f));
    }
    c={};
    c.mode=7;c.front={.5694918f,-.8180544f,.0804122f};c.eye={-1060.01685f,-278.59271f,11.278576f};
    c.pitch=.08049996f;c.yaw=5.32051754f;c.sx=c.sy=.00049999973f;c.zoom=70;
    aim::Target passenger;passenger.head={-853.7758f,-574.8480f,11.8135f};
    c.project(passenger);assert(passenger.solved&&passenger.dx==0&&passenger.dy==-45&&passenger.miss<.07f);
    c.mode=7;c.front={1,0,0};c.eye={0.4f,0,0};c.yaw=c.pitch=0;c.sx=.0005f;c.sy=.003f;
    for(float fov:{3.f,15.f,35.f,70.f}){
        c.zoom=fov;
        for(int dx:{-1024,-12,0,87,1024})for(int dy:{-24,0,9}){
            float yaw=-dx*3*.0005f*fov/80,pitch=dy*4*.003f*fov/80;
            aim::Target t;t.head={220*std::cos(yaw),220*std::sin(yaw),220*std::tan(pitch)};
            c.project(t);assert(t.solved&&t.dx==dx&&t.dy==dy&&t.miss<0.001f);
        }
    }
    aim::Target t;t.head={0,100,0};c.zoom=3;c.project(t);assert(t.limited&&t.dx==-1024);
    c.sx=0;aim::Target zero;zero.head=t.head;c.project(zero);assert(!zero.solved);
    auto speed=[](DWORD addr,aim::V& v){v={0,.06f,0};return addr==0x10070;};
    const aim::V move=aim::displacement(speed,0x10000,50.f/30);
    assert(std::abs(move.y-.1f)<1e-6f && !aim::displacement(speed,0x10000,0).length());
    c={};c.zoom=70;c.sx=c.sy=.0005f;c.front={1,0,0};c.eye={.4f,0,0};
    for(WORD mode:{WORD(7),WORD(8),WORD(34)}){
        c.mode=mode;aim::Target moving{};moving.head={10,0,0};moving.lead=move;
        c.project(moving);assert(moving.solved && moving.dx==-8 && moving.dy==0);
    }
    c.mode=4;c.pivot={20,10,5};c.crossX=.53f;c.crossY=.4f;c.pitch=-.2f;c.yaw=3.8f;
    for(float aspect:{4.f/3,16.f/9})for(float clip:{0.f,2.f})for(float depth:{6.f,20.f,100.f})
    for(int dx:{-240,0,134})for(int dy:{-120,0,80}){
        c.aspect=aspect;c.clippedDistance=clip;
        float az=c.yaw+3.14159265f-dx*.00109375f,el=c.pitch+dy*.00175f;
        float u=std::cos(az),v=std::sin(az),w=std::cos(el),z=std::sin(el);
        aim::V front{u*w,v*w,z},right{v,-u,0},up{-u*z,-v*z,w};
        float d=clip>0?clip:1.7f+2*w;
        aim::Target m{};m.lead=move;
        m.head=c.pivot+front*(depth-d)+right*(depth*std::tan(.03f*aspect*1.09955743f))+
               up*(depth*std::tan(.109955743f))-move;
        c.project(m);assert(m.solved&&m.dx==dx&&m.dy==dy&&m.miss<.001f);
    }
    puts("solver fixtures OK");
}
