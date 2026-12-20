#define NOMINMAX
#include "aim.h"
#include <tlhelp32.h>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unordered_map>
#include <string>
#include <stdexcept>
#include <memory>
#include <shellapi.h>
#include <chrono>
using namespace std;
namespace fs=std::filesystem;
using V=aim::V;
V operator+(V a,V b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
float dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
V cross(V a,V b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
V unit(V a){return a*(1/max(.00001f,a.length()));}
string lower(string s){for(auto& c:s)c=char(tolower((unsigned char)c));return s;}
struct Face{V a,b,c;unsigned mat;};
using Mesh=vector<Face>;
void box(Mesh& out,V lo,V hi,unsigned mat){
    V p[8];for(int i=0;i<8;i++)p[i]={i&1?hi.x:lo.x,i&2?hi.y:lo.y,i&4?hi.z:lo.z};
    static constexpr int sides[][4]={{0,1,3,2},{4,5,7,6},{0,1,5,4},{2,3,7,6},{0,2,6,4},{1,3,7,5}}; for(auto& q:sides){
        out.push_back({p[q[0]],p[q[1]],p[q[2]],mat});out.push_back({p[q[0]],p[q[2]],p[q[3]],mat});
    }
}
struct Bytes{
    const char* p;size_t n;
    const char* take(size_t k){if(k>n)throw runtime_error("Invalid COL");auto a=p;p+=k;n-=k;return a;}
    template<class T>T get(){T x;memcpy(&x,take(sizeof(T)),sizeof(T));return x;}
    unsigned count(){return get<unsigned>()&65535;}
};
struct Model{Mesh mesh;V lo,hi;};
struct Part{V center;float radius;Mesh mesh;unsigned area=0;};
struct World{
    vector<Part> parts;
    unordered_map<int,Model> cars;
    unordered_map<int,string> names;
    unordered_map<string,Model> models;
    size_t tris=0;
    void loadCol(istream& file,size_t size){
        while(size>=32){
            unsigned head[2];
            if(!file.read((char*)head,8)||head[0]!=0x4c4c4f43||head[1]>size-8||head[1]>16000000)return;
            size-=8+head[1];vector<char> data(head[1]);
            if(!file.read(data.data(),head[1]))return;
            Bytes b{data.data(),data.size()};
            auto name=b.take(24);string key=lower(string(name,strnlen(name,24)));
            b.take(16);Model m{};m.lo=b.get<V>();m.hi=b.get<V>();
            auto spheres=b.count();
            for(unsigned i=0;i<spheres;++i){
                float r=b.get<float>();V c=b.get<V>();auto mat=b.get<unsigned>()&255;
                if(r>0&&r<50){V d{r*.73f,r*.73f,r*.73f};box(m.mesh,c-d,c+d,mat);}
            }
            b.take(b.count()*24);
            auto boxes=b.count();
            for(unsigned i=0;i<boxes;i++){
                V l=b.get<V>(),h=b.get<V>();box(m.mesh,l,h,b.get<unsigned>()&255);
            }
            vector<V> vertices(b.count());if(!vertices.empty())memcpy(vertices.data(),b.take(vertices.size()*12),vertices.size()*12);
            auto faces=b.count();
            for(unsigned i=0;i<faces;i++){
                auto a=b.get<unsigned>(),j=b.get<unsigned>(),k=b.get<unsigned>(),mat=b.get<unsigned>()&255;
                if(max({a,j,k})<vertices.size())m.mesh.push_back({vertices[a],vertices[j],vertices[k],mat});
            }
            models[key]=move(m);
        }
    }
    void load(fs::path root){
        auto coll=root/"models/coll";
        for(auto name:{"generic.col","vehicles.col"}){
            ifstream file(coll/name,ios::binary);loadCol(file,size_t(fs::file_size(coll/name)));
        }
        ifstream dir(root/"models/gta3.dir",ios::binary),img(root/"models/gta3.img",ios::binary);
        char item[32];
        while(dir.read(item,32)){
            string name=lower(string(item+8,strnlen(item+8,24)));
            if(!name.ends_with(".col"))continue;
            Bytes r{item,32};auto off=r.get<unsigned>(),n=r.get<unsigned>();
            img.clear();img.seekg(2048LL*off);loadCol(img,2048ULL*n);
        }
        string s;ifstream ide(root/"data/default.ide");
        while(getline(ide,s)){
            replace(s.begin(),s.end(),',',' ');istringstream row(s);int id;string name;
            if(row>>id>>name&&id>=130&&id<=236&&models.count(lower(name))){
                names[id]=name;cars[id]=models.at(lower(name));
            }
        }
        ifstream dat(root/"data/gta_vc.dat");
        while(getline(dat,s)){
            istringstream line(s);string kind,path;
            if(!(line>>kind>>path)||kind!="IPL"||!lower(path).ends_with(".ipl")||path.find("..")!=string::npos||fs::path(path).is_absolute())continue;
            ifstream f(root/path);bool inst=false;
            while(getline(f,s)){
                replace(s.begin(),s.end(),',',' ');istringstream row(s);string id,name;
                if(!(row>>id))continue;
                if(id=="inst"){inst=true;continue;}if(id=="end"){inst=false;continue;}
                if(!inst||!(row>>name))continue;
                auto it=models.find(lower(name));if(it==models.end()||it->second.mesh.empty())continue;
                float a[11];int n=0;while(n<11&&row>>a[n])n++;
                if(n<10||(n==11&&!(a[0]>=0&&a[0]<=255)))continue;
                auto v=a+n-10;V pos{v[0],v[1],v[2]},q{-v[6],-v[7],-v[8]};
                auto transform=[&](V x){return pos+x+cross(q,x*v[9]+cross(q,x))*2;};
                auto& model=it->second;
                Part part{transform((model.lo+model.hi)*.5f),(model.hi-model.lo).length()*.5f,{}};
                if(n==11)part.area=unsigned(a[0]);
                if(!part.center.valid()||!(part.radius<5000))continue;
                for(auto& t:model.mesh)part.mesh.push_back({transform(t.a),transform(t.b),transform(t.c),t.mat});
                tris+=part.mesh.size();parts.push_back(move(part));
            }
        }
        models.clear();if(parts.size()<100)throw runtime_error("No map. Check the Vice City game directory and original IMG, DIR, COL and IPL files.");
    }
};
