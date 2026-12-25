// Single game-thread producer. Keep disk and UI work out of the simulation.
thread_local jp::TrafficFrame* trafficActive;
thread_local int* ratingOut;
thread_local const WORD* trafficZone;
thread_local int streamClass;


void TrafficNote(DWORD site, int value, int rating=-1, int model=-1, float x=0, float y=0) {
    auto* f=trafficActive;
    if (!f) return;
    if (f->events == std::size(f->log)) { ++f->dropped; return; }
    f->log[f->events++]={site,f->draws,f->seed,value,rating,model,x,y};
}

void TrafficDraw(DWORD caller, DWORD seed, bool reseed, DWORD argument) {
    auto& f=*trafficActive;
    if (reseed) { ++f.reseeds; f.seed=argument; return; }
    ++f.draws;
    f.seed=seed*jp::rngMultiplier+jp::rngIncrement;
    const int raw=(f.seed>>16)&32767;
    if (caller==vc::A(0x5F83BB)) ++f.audio;
    else if (caller==vc::A(0x438684)) {
        ++f.roadDraws;
        const int nodes=ReadGlobal<int>(vc::A(0x9B3E6C)+0x537F4);
        const int node=nodes>0?(raw>>3)%nodes:-1;
        if(f.events && f.log[f.events-1].site==0x43867F) {
            auto& e=f.log[f.events-1];
            ++e.value; e.seed=f.seed; e.draw=f.draws; e.model=node;
        } else TrafficNote(0x43867F,1,-1,node);
    }
    else if (caller==vc::A(0x438105)) ++f.path;
    else if (caller==vc::A(0x426DE5) || caller==vc::A(0x4270ED)) ++f.stream;
    else if (caller>=vc::A(0x426BF0) && caller<vc::A(0x4294CD)) ++f.traffic;
    if (caller==vc::A(0x426DE5)) TrafficNote(0x426DE5-5,raw,streamClass);
    else if (caller==vc::A(0x4270ED)) TrafficNote(0x4270ED-5,raw*1000/32768);
    else if (caller==vc::A(0x426EFC)) { if(trafficZone) TrafficNote(0x426EFC-5,raw*1000/32768); }
    else if (caller==vc::A(0x426FB4)) {
        if(trafficZone) {
            int r=0, roll=raw*1000/32768;
            while(r<8 && roll>=trafficZone[r+1]) ++r;
            TrafficNote(0x426FB4-5,roll,r);
        }
    } else if (caller==vc::A(0x42703E)) {
        if(ratingOut && *ratingOut>=0 && *ratingOut<=8) {
            const int r=*ratingOut, n=ReadGlobal<int>(vc::A(0x975E24)+4*r);
            if(n>=1 && n<=25) {
                const auto freq=reinterpret_cast<const int*>(vc::A(0xA0A434))+25*r;
                const int roll=int((static_cast<long long>(raw)*freq[n-1])/32768);
                int i=0;
                while(i<n && roll>freq[i]) ++i;
                TrafficNote(0x42703E-5,roll,r,i<n ? ReadGlobal<int>(vc::A(0xA0CE00)+4*(25*r+i)) : -1);
            }
        }
    } else if (caller==vc::A(0x427708)) TrafficNote(0x427708-5,raw & 15);
}
BYTE* RngRecord();
thread_local WORD lastZone[22];
thread_local DWORD zoneTick;
thread_local bool haveZone, pcjChosen;
DWORD RollCopy(DWORD& seed) {
    seed=seed*jp::rngMultiplier+jp::rngIncrement;
    return (seed>>16)&32767;
}
// Return the relative weighted draw if the civilian selector would pick 191.
int PcjAt(DWORD seed,const WORD* zone) {
    int group=int(RollCopy(seed)*1000/32768);
    if(group<zone[21]) return 0;
    for(int i=12;i<=20;i++) if(group<zone[i]) return 0;
    for(int draw=3;draw<=12;draw++) {
        int bucket=int(RollCopy(seed)*1000/32768),r=0;
        while(r<8 && bucket>=zone[r+1]) ++r;
        int n=ReadGlobal<int>(vc::A(0x975E24)+4*r);
        if(!n) continue;
        if(r!=8 || n<0 || n>25) return 0;
        auto weights=reinterpret_cast<const int*>(vc::A(0xA0A434))+25*r;
        int roll=int((static_cast<long long>(RollCopy(seed))*weights[n-1])/32768);
        int i=0;
        while(i<n && roll>weights[i]) ++i;
        return i<n && ReadGlobal<int>(vc::A(0xA0CE00)+4*(25*r+i))==191 ? draw : 0;
    }
    return 0;
}
#include "placement.inl"
void ForecastRoad(const DWORD* sp,DWORD seed) {
    if(!pcjChosen) return;
    // JP 4276D0..427713. Path search returns its vector at ESP+CC.
    auto a=sp[0xc0/4],b=sp[0xc4/4];
    auto count=ReadGlobal<DWORD>(vc::A(0x9B3E6C)+0x537F4);
    if(a>=count || b>=count || count>18000) return;
    int cap=(std::min)(ReadGlobal<BYTE>(vc::A(0x9B3E7E)+20*a)&15,ReadGlobal<BYTE>(vc::A(0x9B3E7E)+20*b)&15);
    int roll=RollCopy(seed)&15;
    TrafficNote(roll<=cap?2:3,roll,cap,191,ReadField<float>(reinterpret_cast<const BYTE*>(sp),0xcc),ReadField<float>(reinterpret_cast<const BYTE*>(sp),0xd0));
}
int __cdecl ObserveChoice(const WORD* zone, int* rating) {
    trafficZone=zone; ratingOut=rating;
    if (trafficActive) {
        trafficActive->bikeThreshold=zone[8];
        std::copy_n(zone,22,lastZone);
        zoneTick=ReadGlobal<DWORD>(vc::A(jp::frameCounter));
        haveZone=true;
        if(auto record=RngRecord()) {
            DWORD seed=ReadField<DWORD>(record,jp::rngSeedOffset);
            if(int d=PcjAt(seed,zone)) TrafficNote(1,int(trafficActive->draws)+d,8,191);
        }
    }
    int result=reinterpret_cast<decltype(&ObserveChoice)>(vc::A(0x426EE0))(zone,rating);
    pcjChosen=result==191;
    trafficZone=nullptr; ratingOut=nullptr;
    const int lastRating=result==-1 ? -1 : *rating;
    TrafficNote(0x427346,0,lastRating,result);
    return result;
}
void TrackPCJ(const BYTE*);
void SamplePCJ(bool);
void __cdecl ObserveAdd(const BYTE* entity) {
    reinterpret_cast<decltype(&ObserveAdd)>(vc::A(0x4DAD60))(entity);
    if(trafficActive && ReadField<WORD>(entity,0x5c)==jp::Read(report->traffic.enabled))TrackPCJ(entity);
    TrafficNote(0x42911B,0,-1,ReadField<WORD>(entity,0x5c),ReadField<float>(entity,0x34),ReadField<float>(entity,0x38));
}
int StreamPick(int rating,DWORD site) {
    streamClass=rating;
    int model=reinterpret_cast<int(__cdecl*)(int)>(vc::A(0x426DD0))(rating);
    TrafficNote(site,0,rating,model);
    return model;
}
void __cdecl ObserveRequest(int model, int flags) {
    TrafficNote(0x409CA8,flags,streamClass,model);
    reinterpret_cast<decltype(&ObserveRequest)>(vc::A(0x40E6B0))(model,flags);
}
int __cdecl ObserveStream(int rating){return StreamPick(rating,0x409C73);}
int __cdecl ObserveWarm(int rating){return StreamPick(rating,0x40B74F);}

void StartTraffic() {
    pcjChosen=false;
    auto& feed=report->traffic;
    const LONG pos=jp::Read(feed.written);
    if (pos-jp::Read(feed.read)>=64) { InterlockedIncrement(&feed.lost); return; }
    trafficActive=&feed.frames[pos%64];
    *trafficActive={};
    trafficActive->bikeClass=-1;
    trafficActive->bikeThreshold=-1;
    streamClass=-1;
}
void FinishTraffic() {
    auto& f=*trafficActive;
    f.timer=ReadGlobal<DWORD>(vc::A(jp::frameCounter));
    SamplePCJ(f.snapshot);
    f.cooldown=ReadGlobal<int>(vc::A(0x6F4764));
    for(int i=0;i<107;++i) f.states[i]=ReadGlobal<BYTE>(vc::A(0x94ADE0)+(130+i)*20);
    for(int r=0;r<11;++r) {
        f.requests[r]=ReadGlobal<int>(vc::A(0xA09E78)+4*r);
        int n=ReadGlobal<int>(vc::A(0x9755B0)+4*r);
        if(n<=0 || n>25) continue;
        auto models=reinterpret_cast<const int*>(vc::A(0x971C40))+25*r;
        if(std::find(models,models+n,191)==models+n) continue;
        f.bikeClass=r; f.bikeCount=n;
        std::copy_n(models,n,f.candidates);
    }
    if(f.snapshot) for(auto& q:roadQuery) q={};
    if(f.snapshot || f.timer-zoneTick>30) haveZone=false;
    if(auto record=RngRecord()) {
        f.seed=ReadField<DWORD>(record,jp::rngSeedOffset);
        f.zoneKnown=haveZone;
        if(haveZone && f.states[61]==1) {
            DWORD seed=f.seed;
            for(int i=0;i<24;i++,RollCopy(seed))
                if(int d=PcjAt(seed,lastZone)) {
                    f.pcjStarts|=1u<<i;
                    PredictPlacement(f.timer+1,seed,d,i+1);
                }
        }
    }
    trafficActive=nullptr;
    InterlockedIncrement(&report->traffic.written);
}
