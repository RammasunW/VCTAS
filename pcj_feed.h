#pragma once
struct PcjSample {
    DWORD tick,starts,roads,eventTick;
    int loaded,known,status;
    float x,y;
};
struct PcjBus { volatile LONG serial; PcjSample sample; };
inline std::wstring PcjName(DWORD pid){return L"Local\\VcTasPcj2-"+std::to_wstring(pid);}
inline std::wstring PcjLabel(const PcjSample& s){
    std::wstring label=L"PCJ  ";
    if(s.status && s.tick-s.eventTick<90)
        label+=(s.status==2?L"ADDED  ":L"ROAD CANDIDATE  ");
    if(!s.loaded)return label+L"unloaded";
    if(!s.known)return label+L"waiting for zone";
    if(s.roads){
        label+=L"road possible at";
        for(int i=0;i<24;i++)if(s.roads&(1u<<i))label+=L" #"+std::to_wstring(i+1);
        return label;
    }
    label+=L"model only at";
    if(!s.starts)return label+L" none (#1-24)";
    for(int i=0;i<24;i++)if(s.starts&(1u<<i))label+=L" #"+std::to_wstring(i+1);
    return label;
}
