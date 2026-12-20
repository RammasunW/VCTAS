struct Reader{
    std::ifstream f;
    std::array<unsigned,65536> pages{};
    Reader(const wchar_t* name):f(name,std::ios::binary){
        unsigned h[34]{};if(!f.read((char*)h,sizeof h)||h[0]!=0x33535353||h[3]!=0x40758bc6)throw runtime_error("Unsupported snapshot");
        if(!(h[6]==0x680000&&h[8]==0x30000000&&h[10]<=65536))throw runtime_error("Invalid snapshot");
        unsigned pos=136+h[7]-h[6];
        f.seekg(pos);std::vector<unsigned char> flags((h[10]+7)/8);
        f.read((char*)flags.data(),flags.size());pos+=unsigned(flags.size());
        for(unsigned i=0;i<h[10];++i)if(flags[i/8]&(1<<(i%8))){pages[i]=pos;pos+=4096;}
    }
    bool operator()(DWORD addr,void* ptr,size_t n){
        unsigned off=0;
        if(addr>=0x680000&&addr+n<=0xa0e000)off=136+addr-0x680000;
        else if(addr>=0x30000000&&addr<0x40000000){
            off=pages[(addr-0x30000000)/4096];
            if(!off)return false;
            if(addr%4096+n>4096){
                size_t first=4096-addr%4096;
                return (*this)(addr,ptr,first)&&(*this)(addr+DWORD(first),(char*)ptr+first,n-first);
            }
            off+=addr%4096;
        }else return false;
        f.seekg(off);return bool(f.read((char*)ptr,n));
    }
    template<class T>bool operator()(DWORD addr,T& x){return (*this)(addr,&x,sizeof x);}
};
