#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#pragma comment(lib,"d3d11.lib")
#pragma comment(lib,"d3dcompiler.lib")
using Microsoft::WRL::ComPtr;
struct Gpu {
    struct Vertex { V pos; Color color; V center; };
    struct Camera { V eye; float clip; V side; float sx; V up; float sy; V forward; float fog; };
    ComPtr<ID3D11Device> dev;
    ComPtr<ID3D11DeviceContext> ctx;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11InputLayout> layout;
    ComPtr<ID3D11Buffer> terrain, dynamicVB, constants;
    ComPtr<ID3D11Texture2D> image, staging;
    ComPtr<ID3D11RenderTargetView> target;
    ComPtr<ID3D11DepthStencilView> depth;
    ComPtr<ID3D11DepthStencilState> ds;
    ComPtr<ID3D11RasterizerState> rs;
    vector<unsigned> starts;
    vector<Vertex> moving;
    int width=0,height=0;
    bool failed=false;
    static void check(HRESULT hr){
        if(FAILED(hr)){char s[64];sprintf_s(s,"D3D11 HRESULT 0x%08lx",hr);throw runtime_error(s);}
    }
    static void append(vector<Vertex>& v,Face t,Color col){
        V c=(t.a+t.b+t.c)*(1.f/3);
        for(V p:{t.a,t.b,t.c})v.push_back({p,col,c});
    }
    void init(const World& world){
        D3D_FEATURE_LEVEL fl=D3D_FEATURE_LEVEL_11_0;
        check(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,&fl,1,D3D11_SDK_VERSION,&dev,nullptr,&ctx));
        const char* src=R"(
cbuffer Camera {float3 eye;float nearZ;float3 side;float sx;float3 up;float sy;float3 forward;float fog;};
struct Output {float4 pos:SV_Position; nointerpolation float3 color:COLOR; float clip:SV_ClipDistance0;};
Output VS(float3 p:POSITION,uint col:COLOR,float3 center:TEXCOORD){
    Output o;
    float3 v=p-eye;
    float z=dot(v,forward);
    o.pos=float4(dot(v,side)*sx,dot(v,up)*sy,0.25,z);
    o.clip=z-nearZ;
    float3 rgb=float3((col>>16)&255,(col>>8)&255,col&255);
    float f=floor(256*clamp((dot(center-eye,forward)*3-75)/620,0,0.88))*fog/256;
    o.color=floor(lerp(rgb,float3(164,203,218),f))/255;
    return o;
}
float4 PS(Output i):SV_Target{return float4(i.color,1);}
)";
        auto compile=[&](const char* name,const char* profile){
            ComPtr<ID3DBlob> blob,err;
            HRESULT hr=D3DCompile(src,strlen(src),nullptr,nullptr,nullptr,name,profile,D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&blob,&err);
            if(FAILED(hr)&&err)throw runtime_error((char*)err->GetBufferPointer());
            check(hr);return blob;
        };
        auto v=compile("VS","vs_5_0"),p=compile("PS","ps_5_0");
        check(dev->CreateVertexShader(v->GetBufferPointer(),v->GetBufferSize(),nullptr,&vs));
        check(dev->CreatePixelShader(p->GetBufferPointer(),p->GetBufferSize(),nullptr,&ps));
        D3D11_INPUT_ELEMENT_DESC elements[]={
            {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0},
            {"COLOR",0,DXGI_FORMAT_R32_UINT,0,12},
            {"TEXCOORD",0,DXGI_FORMAT_R32G32B32_FLOAT,0,16}};
        check(dev->CreateInputLayout(elements,3,v->GetBufferPointer(),v->GetBufferSize(),&layout));
        D3D11_RASTERIZER_DESC r{};r.FillMode=D3D11_FILL_SOLID;r.CullMode=D3D11_CULL_NONE;r.DepthClipEnable=TRUE;
        check(dev->CreateRasterizerState(&r,&rs));
        D3D11_DEPTH_STENCIL_DESC d{};d.DepthEnable=TRUE;d.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ALL;d.DepthFunc=D3D11_COMPARISON_GREATER;
        check(dev->CreateDepthStencilState(&d,&ds));
        vector<Vertex> data;data.reserve(world.tris*3);
        for(auto& part:world.parts){
            starts.push_back(UINT(data.size()));
            for(auto& t:part.mesh)append(data,t,faceColor(t,0));
        }
        starts.push_back(UINT(data.size()));
        D3D11_BUFFER_DESC b{UINT(data.size()*sizeof(Vertex)),D3D11_USAGE_IMMUTABLE,D3D11_BIND_VERTEX_BUFFER};
        D3D11_SUBRESOURCE_DATA initial{data.data()};
        check(dev->CreateBuffer(&b,&initial,&terrain));
        b={sizeof(Camera),D3D11_USAGE_DEFAULT,D3D11_BIND_CONSTANT_BUFFER};
        check(dev->CreateBuffer(&b,nullptr,&constants));
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ctx->IASetInputLayout(layout.Get());ctx->VSSetShader(vs.Get(),nullptr,0);ctx->PSSetShader(ps.Get(),nullptr,0);
        ctx->VSSetConstantBuffers(0,1,constants.GetAddressOf());ctx->RSSetState(rs.Get());ctx->OMSetDepthStencilState(ds.Get(),0);
    }
    void resize(int w,int h){
        if(w==width&&h==height)return;
        ctx->OMSetRenderTargets(0,nullptr,nullptr);
        D3D11_TEXTURE2D_DESC desc{UINT(w),UINT(h),1,1,DXGI_FORMAT_B8G8R8A8_UNORM,{1,0},D3D11_USAGE_DEFAULT,D3D11_BIND_RENDER_TARGET};
        check(dev->CreateTexture2D(&desc,nullptr,&image));check(dev->CreateRenderTargetView(image.Get(),nullptr,&target));
        desc.Format=DXGI_FORMAT_D32_FLOAT;desc.BindFlags=D3D11_BIND_DEPTH_STENCIL;
        ComPtr<ID3D11Texture2D> z;check(dev->CreateTexture2D(&desc,nullptr,&z));check(dev->CreateDepthStencilView(z.Get(),nullptr,&depth));
        desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;desc.Usage=D3D11_USAGE_STAGING;desc.BindFlags=0;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        check(dev->CreateTexture2D(&desc,nullptr,&staging));
        D3D11_VIEWPORT vp{0,0,float(w),float(h),0,1};ctx->RSSetViewports(1,&vp);
        width=w;height=h;
    }
    void bind(ID3D11Buffer* buf){
        UINT stride=sizeof(Vertex),offset=0;ctx->IASetVertexBuffers(0,1,&buf,&stride,&offset);
    }
    void begin(const World& world,Camera cam,int w,int h){
        if(!dev)init(world);
        resize(w,h);
        ctx->OMSetRenderTargets(1,target.GetAddressOf(),depth.Get());
        float black[4]{};ctx->ClearRenderTargetView(target.Get(),black);ctx->ClearDepthStencilView(depth.Get(),D3D11_CLEAR_DEPTH,0,0);
        ctx->UpdateSubresource(constants.Get(),0,nullptr,&cam,0,0);bind(terrain.Get());
        moving.clear();
    }
    void finish(Camera cam,UINT player,vector<Color>& rgb){
        if(!moving.empty()){
            UINT bytes=UINT(moving.size()*sizeof(Vertex));
            D3D11_BUFFER_DESC b{};if(dynamicVB)dynamicVB->GetDesc(&b);
            if(b.ByteWidth<bytes){
                b={bytes*2,D3D11_USAGE_DYNAMIC,D3D11_BIND_VERTEX_BUFFER,D3D11_CPU_ACCESS_WRITE};
                check(dev->CreateBuffer(&b,nullptr,&dynamicVB));
            }
            D3D11_MAPPED_SUBRESOURCE m{};check(ctx->Map(dynamicVB.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&m));
            memcpy(m.pData,moving.data(),bytes);ctx->Unmap(dynamicVB.Get(),0);
            bind(dynamicVB.Get());ctx->UpdateSubresource(constants.Get(),0,nullptr,&cam,0,0);
            if(player)ctx->Draw(player,0);
            ctx->ClearDepthStencilView(depth.Get(),D3D11_CLEAR_DEPTH,0,0);
            ctx->Draw(UINT(moving.size())-player,player);
        }
        ctx->OMSetRenderTargets(0,nullptr,nullptr);
        ctx->CopyResource(staging.Get(),image.Get());
        D3D11_MAPPED_SUBRESOURCE m{};check(ctx->Map(staging.Get(),0,D3D11_MAP_READ,0,&m));
        for(int y=0;y<height;++y){
            auto row=(Color*)((BYTE*)m.pData+y*m.RowPitch);
            Color sky=blend(0x548aba,0xd3e9eb,min(1.f,y/(height*.38f)));
            for(int x=0;x<width;++x)rgb[y*width+x]=row[x]?row[x]&0xffffff:sky;
        }
        ctx->Unmap(staging.Get(),0);
    }
};
