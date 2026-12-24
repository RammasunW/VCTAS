#include "world.h"
struct Entity{
    DWORD vtable;V side;DWORD pad1;V front;DWORD pad2;V up;DWORD pad3;V pos;DWORD tail[7];WORD model;
    bool valid()const{return pos.valid()&&abs(front.length()-1)<.1f&&abs(side.length()-1)<.1f&&abs(up.length()-1)<.1f;}
    V transform(V a)const{return pos+side*a.x+front*a.y+up*a.z;}
};
static_assert(offsetof(Entity,model)==0x5c);
struct Frame{
    Entity player{},body{};bool driving=false;
    DWORD area=0,tick=0;V speed{};
    vector<Entity> traffic;
    vector<pair<int,V>> peds;
    aim::Scene skeleton;
    template<class Read>bool capture(Read& read,const Layout& layout=jpLayout){
        DWORD p=0,vehicle=0;BYTE index=0,seated=0;
        if(!read(layout.tick,tick)||!read(layout.playerIndex,index)||index>1||!read(layout.players+index*368,p)||!p||
           !read(p,player)||!player.valid()||!read(p+0x3ac,seated))return false;
        if(!read(layout.area,area)||area>255)return false;
        driving=seated!=0;body=player;
        if(driving&&(!read(p+0x3a8,vehicle)||!vehicle||!read(vehicle,body)||!body.valid()))return false;
        read((driving?vehicle:p)+0x70,speed);
        for(int type=0;type<2;type++){
            DWORD addr=0,h[3]{};BYTE flags[1024];
            if(!read(type?layout.peds:layout.vehicles,addr)||!read(addr,h)||!h[2]||h[2]>1024||!read(h[1],flags,h[2]))continue;
            for(unsigned i=0;i<h[2];++i){
                DWORD slot=h[0]+i*(type?0x6d8:0x5dc);Entity e{};
                if((flags[i]&128)||slot==p||slot==vehicle||!read(slot,e)||!e.valid()||(e.pos-body.pos).length()>400)continue;
                if(type)peds.emplace_back(int(i),e.pos);else traffic.push_back(e);
            }
        }
        skeleton.scan(ref(read),layout);
        DWORD end=0,areaEnd=0;return read(layout.area,areaEnd)&&areaEnd==area&&read(layout.tick,end)&&end==tick;
    }
};
using Color=unsigned;
Color blend(Color a,Color b,float f){
    int t=clamp(int(f*256),0,256);
    return ((((a&0xff00ff)*(256-t)+(b&0xff00ff)*t)>>8)&0xff00ff)|
        ((((a&0xff00)*(256-t)+(b&0xff00)*t)>>8)&0xff00);
}
Color faceColor(Face t,Color tint){
        auto n=unit(cross(t.b-t.a,t.c-t.a));
        static constexpr Color palette[]={0x869ca8,0x394e63,0x448577,0x857a6d,0x916d59,0x9aaeb8};
        Color base=tint?tint:t.mat<6?palette[t.mat]:t.mat==19?0x177497:t.mat==25?0x306355:t.mat==18||t.mat==33?0xe2c797:0x728895;
        float shade=.57f+.33f*abs(n.z)+.17f*abs(n.x*.8f-n.y*.6f);
        Color col=blend(0,base,shade);
    return col;
}
#include "gpu.h"
struct Canvas{
    Gpu gpu; bool hardware=false; fs::path log;
    int w=960,h=540;float focal=0;
    vector<Color> rgb;vector<float> z;
    V eye,right,up,fwd;
    bool overhead=false,outline=true;
    float zoom=1,clip=.25f;
    V cam(V p)const{V a=p-eye;return {dot(a,right),-dot(a,up),dot(a,fwd)};}
    V project(V p)const{return {w*.5f+focal*p.x/p.z,h*.5f+focal*p.y/p.z,1/p.z};}
    void triangle(V a,V b,V c,Color col){
        a=project(a);b=project(b);c=project(c);
        int x0=max(0,int(min({a.x,b.x,c.x}))),x1=min(w-1,int(max({a.x,b.x,c.x})));
        int y0=max(0,int(min({a.y,b.y,c.y}))),y1=min(h-1,int(max({a.y,b.y,c.y})));
        if(x1<x0||y1<y0)return;
        V u=b-a,v=c-a;float det=u.x*v.y-u.y*v.x;
        if(abs(det)<.001f)return;
        float ux=v.y/det,uy=-v.x/det,vx=-u.y/det,vy=u.x/det;
        for(int y=y0;y<=y1;y++){
            float da=(x0+.5f-a.x)*ux+(y+.5f-a.y)*uy,db=(x0+.5f-a.x)*vx+(y+.5f-a.y)*vy;
            for(int x=x0;x<=x1;x++,da+=ux,db+=vx){
                if(da<-.000002f||db<-.000002f||da+db>1.000002f)continue;
                int i=y*w+x;float d=a.z+da*u.z+db*v.z;
                if(d>z[i]){z[i]=d;rgb[i]=col;}
            }
        }
    }
    void draw(Face t,Color tint=0){
        if(hardware){Gpu::append(gpu.moving,t,faceColor(t,tint));return;}
        V p[3]={cam(t.a),cam(t.b),cam(t.c)};
        if(max({p[0].z,p[1].z,p[2].z})<clip)return;
        Color col=faceColor(t,tint);
        if(!tint)col=blend(col,0xa4cbda,clamp((p[0].z+p[1].z+p[2].z-75)/620.f,0.f,.88f));
        V poly[5];int count=0;
        for(int i=0;i<3;i++){
            auto a=p[i],b=p[(i+1)%3];
            if(a.z>=clip)poly[count++]=a;
            if((a.z>=clip)!=(b.z>=clip))poly[count++]=a+(b-a)*((clip-a.z)/(b.z-a.z));
        }
        for(int i=2;i<count;i++)triangle(poly[0],poly[i-1],poly[i],col);
    }
    void line(V a,V b,Color col,int r=1){
        a=cam(a);b=cam(b);if(min(a.z,b.z)<.25f)return;
        a=project(a);b=project(b);
        int steps=clamp(int(max(abs(a.x-b.x),abs(a.y-b.y)))+1,1,2000);
        for(int k=0;k<=steps;k++){
            V p=a+(b-a)*(float(k)/steps);
            for(int y=int(p.y)-r;y<=int(p.y)+r;y++)for(int x=int(p.x)-r;x<=int(p.x)+r;x++)
                if(x>=0&&x<w&&y>=0&&y<h)rgb[y*w+x]=col;
        }
    }
    void bones(const aim::Target& t,Color color,int thickness,int headRadius){
            constexpr int edges[][2]={{5,4},{4,3},{3,2},{2,1},{3,31},{31,32},{32,33},{33,34},{3,21},{21,22},{22,23},{23,24},{1,41},{41,42},{42,43},{1,51},{51,52},{52,53}};
        for(auto& edge:edges)if(t.known[edge[0]]&&t.known[edge[1]])
            line(t.pose[edge[0]],t.pose[edge[1]],color,thickness);
        line(t.head,t.head,color,headRadius);
    }
    unsigned areaParts=0;
    void render(const World& world,const Frame& frame){
        hardware=!gpu.failed;
        try { renderPath(world,frame); }
        catch(const exception& e){
            if(!hardware)throw;
            ofstream(log,ios::app)<<"Software fallback: "<<e.what()<<endl;
            gpu=Gpu{};gpu.failed=true;hardware=false;
            renderPath(world,frame);
        }
    }
    void renderPath(const World& world,const Frame& frame){
        V center=frame.body.pos;
        V heading=frame.body.front;heading.z=0;
        if(heading.length()<.01f)heading={0,1,0};
        heading=unit(heading);right={heading.y,-heading.x,0};
        const V vertical{0,0,1};
        const WORD model=frame.body.model;
        bool flying=frame.driving&&(model==155||model==165||model==177||model==190||model==199||model==217||model==218||model==227);
        float back=flying?24.f:frame.driving?9.f:5.f;
        float rise=flying?9.f:frame.driving?3.65f:2.4f;
        eye=overhead?center+vertical*(38*zoom):center-heading*(back*zoom)+vertical*(rise*zoom);
        fwd=overhead?V{0,0,-1}:unit(heading-vertical*(flying?.29f:.28f));
        up=cross(right,fwd);focal=w*.69f;
        rgb.resize(w*h);if(!hardware){z.assign(w*h,0);
        for(int y=0;y<h;y++)fill_n(rgb.data()+y*w,w,blend(0x548aba,0xd3e9eb,min(1.f,y/(h*.38f))));
        }
        // Slice away geometry between the third-person camera and the player.
        clip=max(.25f,cam(center).z-(overhead?(frame.area?1.7f:2.5f):frame.driving?2.8f:frame.area?.5f:1.45f));
        auto camera=[&](float fog){return Gpu::Camera{eye,clip,right,2*focal/w,up,2*focal/h,fwd,fog};};
        if(hardware)gpu.begin(world,camera(1),w,h);
        // During transitions the area may change before the player is teleported.
        unsigned visibleArea=frame.area;
        if(visibleArea && none_of(world.parts.begin(),world.parts.end(),[&](const Part& part){
            return part.area==frame.area && (part.center-center).length()<part.radius+35.f;
        }))visibleArea=0;
        size_t i=0;areaParts=0;
        for(auto& part:world.parts){
            size_t index=i++;
            if(part.area!=visibleArea&&part.area!=13)continue;
            V a=cam(part.center);float r=part.radius;
            if(a.z< -r||a.z>260+r||abs(a.x)>a.z*.73f+1.3f*r||abs(a.y)>a.z*h/(2*focal)+2*r)continue;
            if(part.area==visibleArea)++areaParts;
            if(hardware)gpu.ctx->Draw(gpu.starts[index+1]-gpu.starts[index],gpu.starts[index]);
            else for(auto& t:part.mesh)draw(t);
        }
        clip=.25f;auto vehicle=[&](const Entity& e,Color color){
            auto it=world.cars.find(e.model);
            Mesh basic;
            if(it==world.cars.end()||it->second.mesh.empty())box(basic,{-.88f,-2,-.5f},{.88f,2,.8f},0);
            auto& mesh=basic.empty()?it->second.mesh:basic;
            for(auto& t:mesh)draw({e.transform(t.a),e.transform(t.b),e.transform(t.c),0},color);
        };
        for(auto& e:frame.traffic)vehicle(e,0xff935c);
        // Keep the player visible against tall collision shells.
        UINT playerStart=UINT(gpu.moving.size());
        if(!hardware)fill(z.begin(),z.end(),0.f);
        if(frame.driving)vehicle(frame.body,0x2ae6c2);
        else if(!frame.skeleton.playerPose){
            Mesh m;box(m,{-.25f,-.16f,-.92f},{.25f,.16f,.57f},0);box(m,{-.14f,-.14f,.57f},{.14f,.14f,.88f},0);
            for(auto& t:m)draw({frame.player.transform(t.a),frame.player.transform(t.b),frame.player.transform(t.c),0},0x39edc0);
        }
        if(hardware)gpu.finish(camera(0),playerStart,rgb);
        V pivot=center+vertical*.4f;
        if(frame.driving){
            const V slip{frame.speed.x,frame.speed.y,0};
            if(slip.length()>.025f)line(pivot,pivot+slip*12.5f,0x61d2ff);
        }
        line(pivot,pivot+heading*2,0xffffff);
        line(pivot+heading*2,pivot+heading*1.45f+right*.33f,0xffffff);
        line(pivot+heading*2,pivot+heading*1.45f-right*.33f,0xffffff);
        if(outline)for(auto& [slot,pos]:frame.peds){
            auto& list=frame.skeleton.list;
            auto it=find_if(list.begin(),list.end(),[&](auto& t){return t.slot==slot;});
            if(it==list.end()){line(pos-vertical*.7f,pos+vertical*.7f,0xa18591);continue;}
            auto& t=*it;Color color=t.candidate?0xffdf55:0xff6992;
            bones(t,color,0,t.candidate?4:2);
        }
        // Draw after both backends have composited the vehicle, independent of NPC outlines.
        if(frame.skeleton.playerPose){
            bones(frame.skeleton.tommy,0x092b38,3,7);
            bones(frame.skeleton.tommy,0x30ffcc,1,5);
        }else if(frame.driving){
            // No valid animation matrices. Mark the player origin without inventing a pose.
            line(frame.player.pos,frame.player.pos,0x092b38,5);
            line(frame.player.pos,frame.player.pos,0x30ffcc,3);
        }
    }
};
