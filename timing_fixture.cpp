#include "probe_control.cpp"
#include <cassert>
int main(int argc,char** argv) {
    if(argc==3) {
        std::filesystem::path staged(argv[1]);
        std::ifstream in(staged,std::ios::binary);
        auto m=tas::ReadMovie(in);
        TimingCache c;
        c.open(staged,m);
        size_t count=0;
        for(auto b:c.data) count+=b.streaming!=0;
        std::printf("cache samples=%zu\n",count);
        return count==std::stoul(argv[2]) ? 0 : 1;
    }
    Timeline t{};
    jp::ControlFrame f{};
    f.rngValid=true;
    f.retailTimer.capture=true;
    f.retailTimer.ordered=true;
    f.retailTimer.updates=1;
    auto& a=f.retailTimer.samples[0];
    a.site=0x4A56A7; a.virtualClock=true; a.elapsedTicks=333333; a.ticksPerMs=10000;
    const jp::PopulationBudget values[]={{},{1,1},{1,2},{2,0}};
    for(auto b:values) {
        f.budget=b;
        t.original.push_back(t.Capture(t.original.size(),f));
    }
    auto dir=std::filesystem::path("timing-fixture")/std::to_string(GetTickCount64());
    std::filesystem::create_directories(dir);
    ExportTimeline(dir,t,{},Checkpoint{},false);
    std::ifstream file(dir/"movie.vctas",std::ios::binary);
    auto movie=tas::ReadMovie(file);
    assert(jp::HasPopulationBudget(movie.settings.adapterSchema) && movie.frames.size()==4);
    for(size_t i=0;i<4;++i) {
        jp::InputSample s{};
        assert(jp::DecodeMovieInput(movie.frames[i],s,movie.settings.adapterSchema));
        assert(s.budget==values[i]);
    }
    puts("Timing timeline roundtrip passed");
}
