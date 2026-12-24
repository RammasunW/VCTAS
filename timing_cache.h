#pragma once
// Included in the controller's private namespace after FingerprintSlot and ReadHex.
struct TimingCache {
    using Budget = jp::PopulationBudget;
    std::filesystem::path path;
    std::vector<Budget> data;
    std::string name;

    static bool recorded(const tas::Movie& m, size_t i) {
        return jp::HasPopulationBudget(m.settings.adapterSchema) && m.frames[i].gameplay[13];
    }
    void save() const {
        try {
            jp::WriteMovieAtomically(path,[&](std::ostream& out) {
                out<<name<<'\n';
                out.write(reinterpret_cast<const char*>(data.data()),data.size()*sizeof(Budget));
            },true);
        } catch (const std::exception&) { std::puts("Timing cache write failed"); }
    }
    static std::string_view field(std::string_view line,std::string_view tag) {
        auto pos=line.find(tag);
        if(pos==line.npos) return {};
        line.remove_prefix(pos+tag.size());
        return line.substr(0,line.find(' '));
    }
    // Require a completed, contiguous batch verification. Stop before the
    // first intervention even when an assisted run later finished successfully.
    size_t recover(const std::filesystem::path& log,const tas::Movie& m) {
        std::ifstream control(log);
        std::string line,drive;
        unsigned end=0, completed=0, limit=static_cast<unsigned>(m.frames.size());
        while(std::getline(control,line)) {
            unsigned a,b,n;
            if(line.starts_with("drive log pass=1 file=")) {
                auto file=line.substr(22);
                if(!file.starts_with("drive-") || !file.ends_with("-1.log") || file.size()<=12 ||
                   file.substr(6,file.size()-12).find_first_not_of("0123456789")!=file.npos ||
                   (!drive.empty() && drive!=file)) return 0;
                drive=file;
            } else if(line.starts_with("movie batch verification frames=")) {
                if(sscanf_s(line.c_str(),"movie batch verification frames=%u-%u: %u",&a,&b,&n)!=3 ||
                   !line.ends_with(" frames match") || a!=end+1 || b<a || b>m.frames.size() || n!=b-end) return 0;
                end=b;
            } else if(line.starts_with("drive complete pass=1 frames=") && line.ends_with(" error=0")) {
                if(sscanf_s(line.c_str(),"drive complete pass=1 frames=%u",&completed)!=1) return 0;
            } else if(line.starts_with("RECOVERY ") || line.starts_with("WORLD ") || line.starts_with("MENU ")) {
                if(sscanf_s(line.c_str(),"%*s frame=%u",&a)!=1 || !a) return 0;
                limit=(std::min)(limit,a-1);
            } else if(line.starts_with("drive failed") || line.find("DIAGNOSTIC ONLY")!=line.npos) return 0;
        }
        if(!control.eof() || drive.empty() || !end || completed!=end) return 0;
        limit=(std::min)(end,limit);
        auto folder=log.parent_path();
        std::ifstream rows(folder/drive);
        tas::Digest snapshot{};
        if(!std::getline(rows,line) || !line.starts_with("drive pass=1 mode=restore slotSha256=") ||
           !ReadDigest(field(line," slotSha256="),snapshot) || snapshot!=m.settings.snapshot) return 0;
        std::vector<Budget> pending(limit);
        unsigned i=0;
        while(i<limit && std::getline(rows,line)) {
            if(!line.starts_with("frame ")) continue;
            unsigned index;
            unsigned long long hash;
            DWORD rng;
            const auto& d=m.frames[i].gameplay;
            if(sscanf_s(line.c_str(),"frame %u %llx",&index,&hash)!=2 || index!=i ||
               std::memcmp(&hash,d.data(),8) || d[12]!=1 || !ReadHex(field(line," rngPost="),rng) ||
               std::memcmp(&rng,d.data()+8,4)) return 0;
            if(jp::HasWorldRng(d) && (!ReadHex(field(line," rngPre="),rng) || rng!=jp::WorldRngSeed(d))) return 0;
            auto branch=field(line," population=");
            if(branch=="1" || branch=="0") {
                Budget b{static_cast<BYTE>(branch=="1"?1:2),0};
                const auto pair=field(line," workload=");
                if(!pair.empty()) {
                    if(pair.size()!=2 || pair[0]!='0'+b.streaming || pair[1]<'0' || pair[1]>'2') return 0;
                    b.population=static_cast<BYTE>(pair[1]-'0');
                    if(b.streaming==2 && b.population) return 0;
                }
                pending[i]=b;
            }
            ++i;
        }
        if(i!=limit) return 0;
        size_t added=0;
        for(i=0;i<limit;++i) {
            if(recorded(m,i) || data[i].streaming || !pending[i].streaming) continue;
            data[i]=pending[i]; ++added;
        }
        if(added) std::printf("Timing reference %s prefix=%u recovered=%zu\n",drive.c_str(),limit,added);
        return added;
    }

    void open(const std::filesystem::path& moviePath,const tas::Movie& m) {
        const auto key=FingerprintSlot(moviePath);
        if(!key) return;
        for(auto byte:*key) {
            constexpr char hex[]="0123456789abcdef";
            name+=hex[byte>>4]; name+=hex[byte&15];
        }
        path=moviePath.parent_path().parent_path()/("timing-"+name+".v2");
        data.resize(m.frames.size());
        {
            std::ifstream in(path,std::ios::binary);
            std::string header;
            std::vector<Budget> tmp(data.size());
            if(in && std::getline(in,header) && header==name &&
               in.read(reinterpret_cast<char*>(tmp.data()),tmp.size()*sizeof(Budget)) && in.peek()==EOF &&
               std::all_of(tmp.begin(),tmp.end(),[](Budget b) {
                    return b.streaming==1 ? b.population<=2 : b.streaming<=2 && !b.population;
               })) data.swap(tmp);
        }
        std::ifstream candidates(moviePath.parent_path()/"timing-references.v1");
        std::string line;
        size_t recovered=0;
        while(std::getline(candidates,line)) {
            size_t i=0;
            while(i<data.size() && (recorded(m,i) || data[i].streaming)) ++i;
            if(i==data.size()) break;
            try {
                auto log=std::filesystem::path(std::u8string(line.begin(),line.end()));
                if(log.filename().wstring().starts_with(L"control-") && log.extension()==L".log" &&
                   FingerprintSlot(log.parent_path()/"movie-input.vctas")==key)
                    recovered+=recover(log,m);
            } catch(const std::exception&) { std::puts("Timing reference unavailable"); }
        }
        if(recovered) save();
    }
    void apply(jp::Report& dst,size_t offset,size_t count) const {
        if(data.empty()) return;
        size_t used=0;
        for(size_t i=0;i<count;++i) {
            auto& b=dst.inputs[i].budget;
            if(b==Budget{} && data.at(offset+i).streaming) {
                b=data[offset+i]; ++used;
            }
        }
        std::printf("Timing cache start=%zu applied=%zu\n",offset+1,used);
    }
    void learn(const jp::Report& result,size_t offset,size_t count) {
        if(data.empty()) return;
        size_t learned=0;
        for(size_t i=0;i<count;++i) {
            auto& b=data.at(offset+i);
            if(result.inputs[i].budget.streaming || b.population || b.streaming==2) continue;
            auto actual=jp::VerifiedBudget({},result.playerAfter[i].budget);
            if(actual.streaming && b.Matches(actual)) { b=actual; ++learned; }
        }
        if(learned) {
            save();
            std::printf("Timing cache verified start=%zu learned=%zu\n",offset+1,learned);
        }
    }
};
