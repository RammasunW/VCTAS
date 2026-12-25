#pragma once
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
namespace shortcuts {
struct Binding { unsigned key, mods; std::string label; };
inline std::map<int,Binding> bindings;
inline bool load(bool defaults){
    bindings.clear();
    if(defaults)return true;
    wchar_t path[32768]{};
    if(!GetModuleFileNameW(nullptr,path,32768))return false;
    auto file=std::filesystem::path(path).parent_path()/L"tas-keys.txt";
    std::ifstream input(file);
    if(!input)return !std::filesystem::exists(file);
    std::map<int,Binding> parsed;
    int id;
    Binding b{};
    while(input>>id){
        if(!(input>>b.key>>b.mods>>b.label)||b.key>254||!b.key||b.mods>7||b.label.size()>32||
           !parsed.emplace(id,b).second)return false;
    }
    if(!input.eof()||parsed.size()!=33)return false;
    bindings.swap(parsed);
    return true;
}
inline Binding get(int id, unsigned vk=0,unsigned mods=0){
    auto i=bindings.find(id);
    return i==bindings.end()?Binding{vk,mods,{}}:i->second;
}
inline std::wstring name(int id,const wchar_t* fallback){
    auto s=get(id).label;
    return s.empty()?std::wstring(fallback):std::wstring(s.begin(),s.end());
}
inline BOOL reg(HWND hwnd,int id,UINT flags,UINT key){
    const int index=hwnd?300+id:id;
    if(!bindings.empty() && id>256 && id<=263){
        auto step=get(2);
        if(step.mods)return TRUE;
        key=step.key;
        for(auto& entry:bindings)
            if(entry.second.key==key && entry.second.mods==(flags&7))return TRUE;
    }else{
        auto b=get(index,key,flags&7);
        key=b.key;
        flags=(flags&MOD_NOREPEAT)|b.mods;
    }
    return RegisterHotKey(hwnd,id,flags,key);
}
}
