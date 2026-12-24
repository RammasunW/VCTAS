#define NOMINMAX
#include "jp_movie.h"
#include <fstream>
#include <filesystem>
#include <cstdio>
int wmain(int argc,wchar_t** argv){
 if(argc!=2)return 1;
 try{
 std::ifstream in(std::filesystem::path(argv[1]),std::ios::binary);
 tas::MovieReader reader(in);
 unsigned shift=0,cross=0,space=0,square=0;
 for(size_t i=0;i<reader.FrameCount();++i){
    auto f=reader.ReadFrame();
    jp::InputSample sample{};
    jp::RetailClockFrame clock{};jp::MissionAudioStep m{};jp::EngineAudioStep e{};
    if(!jp::DecodeMovieInput(f,sample,reader.GetSettings().adapterSchema,&clock,&m,&e))return 2;
    auto& k=sample.input.keyboardNew;auto& pad=sample.input.controllerNew;
    if(k[0x25c]||k[0x25e]||k[0x260]){shift++;if(pad[32])cross++;}
    if(k[0x58]){space++;if(pad[28])square++;}
 }
 reader.Finish();
 std::printf("frames=%zu Shift=%u ShiftCross=%u Space=%u SpaceSquare=%u\n",reader.FrameCount(),shift,cross,space,square);
 return reader.FrameCount()?0:3;
 }catch(...){return 4;}
}
