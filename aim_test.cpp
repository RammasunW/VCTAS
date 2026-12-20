#include "aim_overlay.h"
#include <cassert>
int main(){
    aim::View c{};
    for(WORD mode:{WORD(7),WORD(34)})for(int kind:{0,1,2,3}){
        c.mode=mode;
        auto mock=[&](DWORD at,auto& out){
            DWORD x=mode==7?0x479aba:0x47b3bc,y=mode==7?0x479ac7:0x47b3ca;
            auto set=[&](auto v){if(sizeof(out)!=sizeof(v))return false;memcpy(&out,&v,sizeof(v));return true;};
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
    c.sx=0;aim::Target z;z.head=t.head;c.project(z);assert(!z.solved);
    puts("solver fixtures OK");
}
