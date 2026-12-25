struct BindingSession {
    using Table=std::array<unsigned char,1408>;
    HANDLE reader;
    DWORD pid;
    Table local{};
    DWORD address=0;
    bool enabled=false,editing=false;
    Table read() const {
        Table now{}; SIZE_T n=0;
        if(!ReadProcessMemory(reader,reinterpret_cast<void*>(address),now.data(),now.size(),&n)||n!=now.size())
            throw std::runtime_error("Cannot read VC controls");
        return now;
    }
    void capture(const std::filesystem::path& dir){
        if(!enabled||address)return;
        std::ifstream f(dir/L"local-controls.bin",std::ios::binary);
        if(!f.read(reinterpret_cast<char*>(local.data()),local.size())||f.peek()!=EOF)throw std::runtime_error("Invalid local controls");
        // JP 0x40758bc6 -> 0x009B2924, INTL 0x504d6947 -> 0x009B5914. Require all 176 live slots to match the local profile.
        address=vc::ControlsTable();
        if(read()!=local){address=0;throw std::runtime_error("VC controls differ from local settings before restore");}
        observe("before");
    }
    void handoff(jp::Report& report){
        if(!enabled)return;
        if(!address||!Parked(report))throw std::runtime_error("Binding handoff requires a frozen boundary");
        const auto saved=read();
        if(saved!=local){
            std::unique_ptr<void,decltype(&CloseHandle)> writer(
                OpenProcess(PROCESS_VM_OPERATION|PROCESS_VM_WRITE,FALSE,pid),CloseHandle);
            auto put=[&](const Table& data){
                SIZE_T written=0;
                return writer && WriteProcessMemory(writer.get(),reinterpret_cast<void*>(address),data.data(),data.size(),&written)&&written==data.size();
            };
            if(!put(local)||read()!=local){
                put(saved);
                throw std::runtime_error("Could not apply local controls");
            }
        }
        observe(editing?"reload-local":"retake-local");
        editing=true;
    }
    void observe(const char* stage){
        if(!enabled)return;
        if(!address)throw std::runtime_error("Missing controls capture");
        auto now=read();
        unsigned diff=0,hash=2166136261u;
        for(size_t i=0;i<now.size();++i){diff+=now[i]!=local[i];hash=(hash^now[i])*16777619u;}
        std::printf("Bindings %s address=%08lx hash=%08x differingBytes=%u jump=%u sprint=%u\n",stage,address,hash,diff,
            unsigned(now[352])+256u*now[353],unsigned(now[384])+256u*now[385]);std::fflush(stdout);
    }
};
