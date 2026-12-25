// JP 4374B0 nearest non-boat node and 437DA0 route cost under 150.
int NearestRoad(float x,float y,float z,int n){
    float best=1e8f;
    int found=-1;
    for(int i=0;i<n;i++){
        DWORD u=vc::A(0x9b3e6c)+20*i;
        if(ReadGlobal<BYTE>(u+17)&1)continue;
        float cost=std::abs(x-ReadGlobal<short>(u+4)*.125f)+std::abs(y-ReadGlobal<short>(u+6)*.125f)+3*std::abs(z-ReadGlobal<short>(u+8)*.125f);
        if(cost<best){best=cost;found=i;}
    }
    return found;
}
int Route(int src,int dst,int n){
    if(src<0||dst<0)return -1;
    // Local scratch instead of retail node flags. Only visit improved costs.
    thread_local BYTE cost[9600];
    thread_local int todo[9600];
    thread_local bool queued[9600];
    std::fill_n(cost,n,BYTE(150));
    std::fill_n(queued,n,false);
    int top=0;
    todo[top++]=src;
    cost[src]=0;
    while(top){
        int a=todo[--top];
        queued[a]=false;
        DWORD u=vc::A(0x9b3e6c)+20*a;
        for(int j=0;j<(ReadGlobal<BYTE>(u+16)&15);j++){
            int k=ReadGlobal<short>(u+12)+j;
            if(k<0||k>=20400)continue;
            int b=ReadGlobal<WORD>(vc::A(0x9ee7ec)+2*k)&16383;
            int c=cost[a]+ReadGlobal<BYTE>(vc::A(0x9b3e6c)+0x448e0+k);
            if(b>=n||c>=cost[b])continue;
            cost[b]=BYTE(c);
            if(!queued[b]){queued[b]=true;todo[top++]=b;}
        }
    }
    return cost[dst];
}
// JP 438610. Sample the most recent query of each timer phase.
// Never call retail pathfinding, which uses mutable search scratch space.
struct RoadQuery {float x,y,dx,dy,radius,angle; DWORD front,allow,tick;};
thread_local RoadQuery roadQuery[4];
void CaptureQuery(const BYTE* p) {
    DWORD t=ReadGlobal<DWORD>(vc::A(jp::frameCounter));
    auto& q=roadQuery[t%4];
    std::memcpy(&q,p,24);
    q.front=p[24]; q.allow=p[44]; q.tick=t;
}
const BYTE* GetPlayer();
const BYTE* GetOccupiedVehicle(const BYTE*);
void PredictPlacement(DWORD tick,DWORD seed,int d,int start) {
    auto q=roadQuery[tick%4];
    if(!q.tick || tick-q.tick>8 || !(q.radius>0))return;
    auto player=GetPlayer();
    if(!player)return;
    auto body=GetOccupiedVehicle(player);
    if(!body)body=player;
    float x=ReadField<float>(body,52),y=ReadField<float>(body,56),z=ReadField<float>(body,60);
    if(std::abs(x-q.x)>25 || std::abs(y-q.y)>25)return;
    int n=ReadGlobal<int>(vc::A(0x9b3e6c)+0x537f4);
    if(n<=0||n>9600)return;
    while(d-->0)RollCopy(seed);
    for(int attempt=1;attempt<=500;attempt++){
        int a=int(RollCopy(seed)>>3)%n;
        DWORD u=vc::A(0x9b3e6c)+20*a;
        int flags=ReadGlobal<BYTE>(u+16);
        if(!q.allow && (flags&32))continue;
        float ax=ReadGlobal<short>(u+4)*.125f,ay=ReadGlobal<short>(u+6)*.125f;
        float da=std::hypot(ax-x,ay-y);
        if(da>=(std::max)(1.7f*q.radius,q.radius+70))continue;
        bool boat=(ReadGlobal<BYTE>(u+17)&1)!=0;
        float sa=da-q.radius*(boat?1.5f:1.f);
        for(int j=0;j<(flags&15);j++){
            int k=ReadGlobal<short>(u+12)+j;
            if(k<0||k>=20400)continue;
            int b=ReadGlobal<WORD>(vc::A(0x9ee7ec)+2*k)&16383;
            if(b>=n)continue;
            DWORD v=vc::A(0x9b3e6c)+20*b;
            if(!q.allow && (ReadGlobal<BYTE>(v+16)&32))continue;
            float bx=ReadGlobal<short>(v+4)*.125f,by=ReadGlobal<short>(v+6)*.125f;
            float sb=std::hypot(bx-x,by-y)-q.radius*(boat?1.5f:1.f);
            if(sa*sb>=0)continue;
            float t=sa/(sa-sb),px=ax+t*(bx-ax),py=ay+t*(by-ay);
            float dist=std::hypot(px-x,py-y);
            if(!dist || (((px-x)*q.dx+(py-y)*q.dy>q.angle*dist)!=bool(q.front)))continue;
            float dz=z-(ReadGlobal<short>(u+8)*(1-t)+ReadGlobal<short>(v+8)*t)*.125f;
            int cap=(std::min)(ReadGlobal<BYTE>(u+18)&15,ReadGlobal<BYTE>(v+18)&15);
            int link=ReadGlobal<short>(vc::A(0x9fd6fc)+2*k);
            int lanes=-1;
            if(link>=0 && link<3600){
                DWORD l=vc::A(0x9e3058)+link*12;
                lanes=(ReadGlobal<BYTE>(l+4)>>(ReadGlobal<short>(l)==b?0:3))&7;
            }
            int route=boat?-1:Route(NearestRoad(x,y,z,n),NearestRoad(px,py,z-dz,n),n);
            TrafficNote(11,start,route,a,px,py);
            DWORD reason=(RollCopy(seed)&15)>DWORD(cap)?5:boat?6:!lanes?7:route>=150?8:9;
            TrafficNote(reason,start,attempt,a,px,py);
            TrafficNote(10,start,lanes,b,dz,q.radius);
            return;
        }
    }
    TrafficNote(4,start);
}
