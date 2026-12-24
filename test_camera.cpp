#include "camera_planner.h"
#include <cassert>
#include <cstdio>
using namespace cameraSearch;
int main(){
 for(bool driving:{true,false})for(unsigned d=1;d<=4;d++)for(bool repeat:{true,false}){
    Planner a,b;
    std::set<std::string> paths;
    unsigned deepest=0;
    for(auto* ptr:{&a,&b}){
        ptr->init(700,760,2000,d,driving);
        assert(ptr->record({},{0},0)==-1);
        assert(ptr->record({},{0},1)==0);
    }
    Plan p,q;
    while(a.next(p)){
        assert(b.next(q)&&describe(p)==describe(q));
        assert(paths.insert(describe(p)).second);
        if(!a.done)assert(describe(p)=="B700/1");
        assert(p.size()<=d);
        deepest=std::max(deepest,unsigned(p.size()));
        unsigned last=0;
        for(auto g:p){
            assert(g.start>=700&&g.last()<=760&&g.start>last+1);
            assert(!driving||g.key=='B');
            last=g.last();
        }
        for(auto* ptr:{&a,&b}){
            ++ptr->done;
            int hit=ptr->record(p,{repeat?0u:ptr->done},ptr->done+1);
            assert(hit==(repeat?0:-1));
        }
    }
    assert(a.done<=2000&&a.done>500);
    if(repeat)assert(a.parents.empty()&&a.repeated==a.done);
    assert(deepest==d);
    if(d>1)assert(a.done==2000);
 }
 Planner small;Plan p;
 small.init(2,2,25,4,false);
 assert(small.next(p)&&!small.next(p));
 assert(small.record(p,{1,3},2)==-1&&small.record(p,{2,3},3)==-1&&small.record(p,{1,3},4)==2);
 puts("Planner passed 16 configurations plus single-frame and equal-final-seed tests");
}
