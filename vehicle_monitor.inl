#include "pcj_feed.h"
class TrafficMonitor {
    HANDLE mapping{};
    PcjBus* bus{};
    PcjSample sample{};
    jp::TrafficFeed& feed;
    TrafficHud hud;
    std::ofstream log;
    std::wstring names[107],choice=L"—",added=L"—",loading=L"—";
    jp::TrafficFrame last{};
    std::vector<std::wstring> lines;
    int threshold=-1;
    LONG frames=0;
    std::wstring Model(int id) const {
        if(id<130 || id>236) return std::to_wstring(id);
        return std::to_wstring(id)+L" "+names[id-130];
    }
    void Consume(const jp::TrafficFrame& f) {
        if(f.dropped || feed.lost || feed.hooks!=31)incomplete=true;
        if(f.snapshot && last.timer==f.timer && last.seed==f.seed && std::equal(std::begin(last.states),std::end(last.states),std::begin(f.states))) return;
        if(f.snapshot) { sample={}; frames=0; }
        sample.roads=0; sample.tick=f.timer; sample.known=f.zoneKnown; sample.starts=f.pcjStarts; sample.loaded=f.states[61]==1;
        if(f.snapshot) { threshold=-1; choice=added=loading=L"—"; }
        if(f.bikeThreshold>=0) threshold=f.bikeThreshold;
        const auto sequence=f.snapshot?0:++frames;
        log<<(f.snapshot?"snapshot ":"frame ")<<sequence<<" timer="<<f.timer<<" seed="<<std::hex<<f.seed<<std::dec
           <<" draws="<<f.draws<<" reseeds="<<f.reseeds<<" traffic="<<f.traffic<<" path="<<f.path
           <<" road="<<f.roadDraws<<" class8Min="<<f.bikeThreshold<<" audio="<<f.audio<<" stream="<<f.stream<<" cooldown="<<f.cooldown<<" bikeClass="<<f.bikeClass
           <<" overflow="<<f.dropped<<" lost="<<feed.lost<<" hooks="<<feed.hooks<<" requests=";
        for(int v:f.requests) log<<v<<',';
        if(f.bikeCount && (!last.bikeCount || f.snapshot)) {
            log<<" bikePool=";
            for(int i=0;i<f.bikeCount;++i) log<<f.candidates[i]<<',';
        }
        log<<'\n';
        if(f.pcjStarts) log<<"next-start-mask="<<f.pcjStarts<<" after="<<f.timer<<'\n';
        for(unsigned i=0;i<f.events;++i) {
            const auto& e=f.log[i];
            if(e.site>=4 && e.site<=11){
                log<<"placement after="<<f.timer<<" start="<<e.value<<" stage="<<e.site<<" info="<<e.rating<<" node="<<e.model<<" x="<<e.x<<" y="<<e.y<<'\n';
                if(e.site==9) sample.roads|=1u<<(e.value-1);
                continue;
            }
            const char* type="rng";
            const auto title=Model(e.model)+L"  #"+std::to_wstring(e.draw)+L"  T"+std::to_wstring(f.timer);
            if(e.site==0x42911B && e.model==jp::Read(feed.enabled))bikes.push_back({f.timer,e.model,e.x,e.y});
            if(e.site==2 || (e.site==0x42911B && e.model==191)){
                sample.eventTick=f.timer; sample.status=e.site==2?1:2;
                sample.x=e.x; sample.y=e.y;
            }
            switch(e.site) {
            case 0x427713:type="veto-rate";break;
            case 0x427971:type="veto-occupied";break;
            case 0x4279b6:type="veto-route";break;
            case 0x427a61:type="veto-no-lane";break;
            case 0x42808b:type="veto-dead-end";break;
            case 0x428b22:type="veto-water";break;
            case 0x428c93:type="veto-ground";break;
            case 0x428ed1:type="veto-visible-distance";break;
            case 0x428f44:type="veto-camera-distance";break;
            case 0x428f74:type="veto-boat-model";break;
            case 0x429008:type="veto-offscreen-distance";break;
            case 0x429079:type="veto-wide-collision";break;
            case 0x4290d0:type="veto-final-collision";break;
            case 0x4290f6:type="veto-relative-speed";break;

            case 21:type="bike-track";tracks[{f.timer-DWORD(e.rating),e.value}].points.at(e.rating)={e.x,e.y,true};break;
            case 22:type="bike-heading";tracks[{f.timer,e.value}].heading={e.x,e.y,true};break;
            case 1:type="predict-pcj";break;
            case 2:type="predict-road";break;
            case 3:type="reject-road";break;
            case 0x43867F:type="road-search";break;
            case 0x409CA8:type="request";break;
            case 0x427346:type="choice";choice=title;break;
            case 0x42911B:type="add";added=title;break;
            case 0x409C73:case 0x40B74F:type="stream-pick";loading=title;break;
            case 0x426DE0:type="stream-roll";break;
            case 0x4270E8:type="class-roll";break;
            case 0x426EF7:type="police-gang-roll";break;
            case 0x426FAF:type="civilian-class";break;
            case 0x427039:type="weighted-model";break;
            case 0x427703:type="node-rate";break;
            }
            log<<type<<" timer="<<f.timer<<" draw="<<e.draw<<" site="<<std::hex<<e.site<<" seed="<<e.seed
               <<std::dec<<" raw="<<((e.seed>>16)&32767)<<" value="<<e.value<<" class="<<e.rating<<(e.site==0x43867F?" lastNode=":" model=")<<e.model;
            if(e.site==0x43867F)log<<" firstDraw="<<e.draw-e.value+1;
            if(e.site==21 || e.site==22 || e.site==0x42911B || e.site==2 || e.site==3)log<<" x="<<e.x<<" y="<<e.y;
            log<<'\n';
        }
        for(int i=0;i<107;++i)
            if(f.states[i]!=last.states[i])log<<"state timer="<<f.timer<<" model="<<130+i<<" state="<<int(f.states[i])<<'\n';
        if(bus){
            InterlockedIncrement(&bus->serial);
            bus->sample=sample;
            InterlockedIncrement(&bus->serial);
        }
        last=f;
    }
    void Format() {
        const auto& f=last;
        wchar_t msg[128];
        swprintf_s(msg,ui::Text(L"Traffic Lab    T%lu    RNG %08lX    %lu draws",L"车流监视    T%lu    RNG %08lX    %lu 次"),f.timer,f.seed,f.draws);
        lines={msg};
        swprintf_s(msg,ui::Text(L"Traffic %lu   Road %d   Ped path %lu   Audio %lu   Stream %lu",L"车流 %lu   道路 %d   行人路径 %lu   音频 %lu   加载 %lu"),f.traffic,f.roadDraws,f.path,f.audio,f.stream);
        lines.push_back(msg);
        lines.push_back(ui::Text(L"Last choice    ",L"最近抽选    ")+choice);
        lines.push_back(ui::Text(L"World add     ",L"加入世界    ")+added);
        const int r=f.bikeClass;
        swprintf_s(msg,ui::Text(L"PCJ  %ls     Class %d    Demand %d    Cooldown %d",L"PCJ  %ls     类别 %d    需求 %d    冷却 %d"),
           f.states[61]==1?ui::Text(L"LOADED",L"已加载"):f.states[61]?ui::Text(L"pending",L"处理中"):ui::Text(L"absent",L"未加载"),r,r>=0?f.requests[r]:0,f.cooldown);
        lines.push_back(msg);
        lines.push_back(ui::Text(L"Stream pick   ",L"加载抽选    ")+loading);
        std::wstring demand=ui::Text(L"Demand 0–10   ",L"需求 0–10   ");
        for(auto v:f.requests) demand+=std::to_wstring(v)+L"  ";
        lines.push_back(demand);
        if(threshold>=0) lines[5]+=ui::Text(L"    Bike ≥ ",L"    摩托 ≥ ")+std::to_wstring(threshold);
        if(f.bikeCount>0 && f.candidates[0]==191) {
            const int upper=(32768-1)/f.bikeCount;
            const DWORD next=((f.seed*jp::rngMultiplier+jp::rngIncrement)>>16)&32767;
            lines.push_back(ui::Text(L"PCJ stream roll 0–",L"PCJ 加载区间 0–")+std::to_wstring(upper)+ui::Text(L"     Next RNG ",L"     下一随机数 ")+std::to_wstring(next));
        }
        lines.push_back(PcjLabel(sample));
        const auto count=std::count(std::begin(f.states),std::end(f.states),1);
        lines.push_back(ui::Text(L"Loaded vehicles    ",L"已加载载具    ")+std::to_wstring(count));
        std::wstring row;
        for(int i=0;i<107;++i) if(f.states[i]==1) {
            const auto name=Model(i+130);
            if(row.size()+name.size()>42){lines.push_back(row);row.clear();}
            row+=name+L"    ";
        }
        if(!row.empty())lines.push_back(row);
        if(feed.lost || f.dropped || feed.hooks!=31 || !log)
            lines.push_back(ui::Text(L"Incomplete trace — check traffic.log",L"追踪不完整，请检查 traffic.log"));
    }
public:
    std::map<DWORD,DWORD> camera;
    struct Point {float x{},y{};bool valid{};};
    struct Track {std::array<Point,11> points{};Point heading;};
    std::map<std::pair<DWORD,int>,Track> tracks;
    struct Bike {DWORD tick;int id;float x,y;}; std::vector<Bike> bikes;
    bool incomplete=false;
    TrafficMonitor(jp::TrafficFeed& source,const std::filesystem::path& dir,DWORD pid)
        :feed(source),log(dir/L"traffic.log") {
        mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(PcjBus),PcjName(pid).c_str());
        if(mapping) bus=static_cast<PcjBus*>(MapViewOfFile(mapping,FILE_MAP_WRITE,0,0,sizeof(PcjBus)));
        std::ifstream file(dir/L"traffic-models.ide");
        for(std::string line;std::getline(file,line);) {
            int id; char model[32]{};
            if(sscanf_s(line.c_str(),"%d, %31[^, \t]",&id,model,32u)==2 && id>=130 && id<=236 && names[id-130].empty())
                names[id-130]=std::wstring(model,model+std::strlen(model));
        }
        lines={ui::Text(L"Traffic Lab    Freeze or start playback",L"车流监视    请冻结或开始回放")};
        int targetModel=0;
        if(!(std::ifstream(dir/L"target-model.txt")>>targetModel)||targetModel<130||targetModel>236)throw std::runtime_error("Invalid traffic target");
        InterlockedExchange(&feed.enabled,targetModel);
    }
    ~TrafficMonitor(){if(bus)UnmapViewOfFile(bus);if(mapping)CloseHandle(mapping);InterlockedExchange(&feed.enabled,0);}
    void Update(bool visible) {
        const auto end=jp::Read(feed.written);
        LONG pos=jp::Read(feed.read);
        if(pos!=end) {
            while(pos<end) {
                Consume(feed.frames[pos%64]);
                ++pos;
                InterlockedExchange(&feed.read,pos);
            }
            Format();
            log.flush();
        }
        hud.Update(lines,visible);
    }
};
