#include "aim_overlay.h"
#include <cassert>
struct FakePed {
    float height;
    bool operator()(DWORD at,void* out,size_t n)const{
        memset(out,0,n);
        auto set=[&](auto v){memcpy(out,&v,sizeof(v));};
        switch(at){
        case 0x97c2b4:set(1000u);break;
        case 1000:set(2000u);setHeader(out);break;
        case 1500:memset(out,128,n);*static_cast<BYTE*>(out)=1;break;
        case 0x947d30:set(9999u);break;
        case 0x7870bc:set(128u);break;
        case 0x7e1818+180:set(15.f);break;
        case 0x7e1818+360:set(aim::V{0,1,0});break;
        case 2000+92:set(WORD(21));break;
        case 2000+0x354:set(100.f);break;
        case 2000+76:set(5000u);break;
        case 5008:set(6000u);break;
        case 6064:set(7000u);break;
        case 7000:{DWORD b[]={0,1,8000,0,9000};memcpy(out,b,sizeof b);break;}
        case 2000+0x1b0:set(10000u);break;
        case 10020:case 9000:set(5u);break;
        case 8048:set(aim::V{0,0,height});break;
        }
        return true;
    }
    static void setHeader(void* p){DWORD h[]={2000,1500,140};memcpy(p,h,sizeof h);}
    template<class T>bool operator()(DWORD a,T& t)const{return (*this)(a,&t,sizeof t);}
};
int main(){
    {aim::HeadTrack track{};
    aim::Basis basis{};
    basis.a[0].v={1,0,0};basis.a[1].v={0,1,0};basis.a[2].v={0,0,1};
    assert(basis.valid());
    aim::Target t{};t.id=5;t.head={.446f,0,0};
    track.update(t,1,2,10,basis);
    basis.a[0].v={0,1,0};basis.a[1].v={-1,0,0};
    t.root={1,0,0};
    auto estimate=track.update(t,1,2,11,basis);
    assert(t.estimated && estimate.age==1 && t.head.y==.446f);
    t.estimated=false;t.root.x=2;t.head={2,.446f,0};
    auto refresh=track.update(t,1,2,12,basis);
    assert(!strcmp(refresh.event,"refresh") && refresh.error<.0001f && refresh.translationError>.6f);
    t.head={10,10,10};
    assert(track.update(t,1,2,8,basis).error<0 && !track.ready);}
    assert(aim::ShotTrace::miss({},{1,0,0},{4,0,0})==3);
    assert(aim::ShotTrace::miss({},{1,0,0},{4,0,0},true)==0);
    assert(aim::ShotTrace::miss({},{1,0,0},{.4f,.1f,0})==.1f);
    aim::Scene sample;
    FILE* log=nullptr;
    assert(!fopen_s(&log,"ped-fixture.csv","w+"));
    assert(sample.scan(FakePed{5.f},log,1,20,10)&&sample.list.empty()&&sample.stale==1);
    assert(sample.scan(FakePed{1.f},log,2,21,11)&&sample.list.size()==1);
    rewind(log);char row[1024];
    assert(fgets(row,sizeof row,log)&&strstr(row,",stale,stale,"));
    assert(fgets(row,sizeof row,log)&&strstr(row,",ok,ok,"));
    fclose(log);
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
    c={};c.mode=7;c.front={1,0,0};c.eye={.4f,0,0};c.sx=c.sy=.0005f;c.zoom=70;
    for(int frames:{1,2,8,15,27}){
        aim::Target t0{};
        t0.head={.4f+(frames-.5f)*40.f/3,0,0};
        c.predict(t0,move,{},50.f/30);
        assert(t0.flight==frames && std::abs(t0.lead.y-.1f*(frames+1))<1e-5f);
        c.project(t0);assert(t0.solved && t0.dx<0);
    }
    aim::Target shot{};shot.head={100,0,0};
    c.predict(shot,{1,0,0},{},50.f/30);assert(shot.flight==9);
    c.predict(shot,{-1,0,0},{},50.f/30);assert(shot.flight==7);
    c.predict(shot,{},move,1);assert(shot.flight==13 && shot.lead.y==-move.y);
    c.predict(shot,{}, {},0);assert(shot.flight<0);
    shot.head={600,0,0};c.predict(shot,{}, {},50.f/30);assert(shot.flight<0);
    c.mode=4;aim::Target foot{};c.predict(foot,move,{},50.f/30);
    assert(foot.flight==0 && foot.lead.y==move.y);
    c.mode=7;
    aim::Scout scout;
    aim::Target original{};original.id=51;original.head={100,0,0};
    scout.begin(c,original,120);
    auto future=original;
    for(int i=1;i<=9;++i){
        future.head.y=.01f*i*i;
        scout.observe(c,&future,120+i,50.f/30);
        if(i<9)assert(!scout.flight);
    }
    assert(scout.flight==8 && !scout.invalid);
    assert(!scout.restore(c,original,121));
    auto wrong=original;wrong.id++;
    assert(!scout.restore(c,wrong,120));
    assert(scout.restore(c,original,120));
    assert(std::abs(original.lead.y-.81f)<.001f && original.dx<0);
    scout.begin(c,original,120);scout.observe(c,&future,122,1);
    assert(scout.invalid);
    scout.begin(c,original,120);scout.observe(c,&wrong,121,1);
    assert(scout.invalid);
    puts("solver fixtures OK");
}
