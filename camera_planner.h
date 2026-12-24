#pragma once
#include <algorithm>
#include <vector>
#include <set>
#include <string>
#include <random>
#include <cstdint>
#include <map>

namespace cameraSearch {
struct Gesture {
    unsigned start,length;
    char key;
    unsigned last()const{return start+length-(key=='B'||key=='C'?1u:0u);}
};
using Plan=std::vector<Gesture>;
inline std::string describe(const Plan& p){
    std::string s;
    for(auto g:p){
        if(!s.empty())s+='+';
        s+=g.key;s+=std::to_string(g.start)+"/"+std::to_string(g.length);
    }
    return s;
}
// Exact, ordered per-update values. No equality test based on the final seed alone.
using Outcome=std::vector<std::uint64_t>;
struct Planner {
    std::vector<Gesture> pool;
    std::vector<Plan> parents;
    std::set<std::string> seen;
    std::map<Outcome,unsigned> observed;
    std::mt19937 random{732};
    unsigned depth=1,limit=0,done=0,repeated=0,conflicts=0;
    size_t cursor=0;
    void init(unsigned first,unsigned last,unsigned budget,unsigned levels,bool driving){
        depth=levels;limit=budget;
        std::vector<unsigned> order;
        for(unsigned i=first;i<=last;++i)order.push_back(i);
        for(size_t n=order.size();n>2;--n)std::swap(order[n-1],order[1+random()%(n-1)]);
        for(auto len:{1u,5u,2u,9u,3u,12u,7u,4u,6u,8u,10u,11u,13u,14u,15u,16u}){
            for(auto at:order){
                if(at+len-1<=last)pool.push_back({at,len,'B'});
                const unsigned delay=len==1?2:len==2?1:len;
                if(!driving && at+delay<=last){
                    pool.push_back({at,delay,'U'});pool.push_back({at,delay,'D'});
                }
            }
        }
    }
    int record(const Plan& p,Outcome state,unsigned index){
        auto pair=observed.emplace(std::move(state),index);
        if(!pair.second){if(index>1)++repeated;return int(pair.first->second);}
        if(index>1 && p.size()<depth)parents.push_back(p);
        return -1;
    }
    bool next(Plan& p){
        if(done>=limit||pool.empty())return false;
        for(unsigned attempt=0;attempt<512;++attempt){
            p.clear();
            if(depth>1 && (cursor>=pool.size() || (done>=3 && done%3!=0 && attempt<64))){
                // Keep exploring pairs even if every single gesture gave the same trace.
                if(!parents.empty() && attempt%4!=3)p=parents[random()%parents.size()];
                else p.push_back(pool[random()%pool.size()]);
                // Sample deeper combinations independently when single gestures have no effect.
                const unsigned goal=parents.empty() || attempt%4==3 ? 2+random()%(depth-1) : unsigned(p.size()+1);
                while(p.size()<goal){
                auto g=pool[random()%pool.size()];
                if(std::any_of(p.begin(),p.end(),[&](Gesture a){
                    return a.start<=g.last()+1 && g.start<=a.last()+1;
                }))break;
                p.push_back(g);
                }
                if(p.size()!=goal)continue;
                std::sort(p.begin(),p.end(),[](Gesture a,Gesture b){return a.start<b.start;});
            }else if(cursor<pool.size())p.push_back(pool[cursor++]);
            else return false;
            if(seen.insert(describe(p)).second)return true;
        }
        return false;
    }
};
}
