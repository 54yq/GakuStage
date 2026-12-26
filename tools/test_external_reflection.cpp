#ifdef NDEBUG
#undef NDEBUG
#endif
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <cassert>
#include <iostream>
#include <fstream>
#include <vector>
#include <cmath>
using Microsoft::WRL::ComPtr;
void ok(HRESULT hr){if(FAILED(hr)){std::cerr<<std::hex<<hr;exit(1);}}
int main(){
    ComPtr<ID3D11Device> d;
    ComPtr<ID3D11DeviceContext> c;
    ok(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&d,nullptr,&c));
    const char* vs=R"(
    cbuffer Plane : register(b0){float width; float vertical;};
    struct V {float4 p:SV_Position;float2 uv:TEXCOORD0;float3 w:TEXCOORD1;float3 l:TEXCOORD2;};
    V main(uint id:SV_VertexID){
        V o;float2 xy=float2(id==1?3:-1,id==2?-3:1);o.p=float4(xy,.5,1);
        o.uv=xy;o.l=o.w=float3(xy.x,xy.y*vertical,xy.y*(1-vertical))*width;return o;
    })";
    ComPtr<ID3DBlob> bc;
    ok(D3DCompile(vs,strlen(vs),nullptr,nullptr,nullptr,"main","vs_4_0",0,0,&bc,nullptr));
    ComPtr<ID3D11VertexShader> vert;
    ok(d->CreateVertexShader(bc->GetBufferPointer(),bc->GetBufferSize(),nullptr,&vert));
    c->VSSetShader(vert.Get(),nullptr,0);
    std::ifstream file("overlay.dxbc",std::ios::binary);
    std::vector<char> bytes((std::istreambuf_iterator<char>(file)),{});
    ComPtr<ID3D11PixelShader> ps;
    ok(d->CreatePixelShader(bytes.data(),bytes.size(),nullptr,&ps));
    c->PSSetShader(ps.Get(),nullptr,0);
    D3D11_TEXTURE2D_DESC desc={1,1,1,1,DXGI_FORMAT_R32G32B32A32_FLOAT,{1,0},D3D11_USAGE_DEFAULT,D3D11_BIND_RENDER_TARGET};
    ComPtr<ID3D11Texture2D> rt,cpu,tex;
    ComPtr<ID3D11RenderTargetView> rtv;
    ok(d->CreateTexture2D(&desc,nullptr,&rt));
    ok(d->CreateRenderTargetView(rt.Get(),nullptr,&rtv));
    auto depthDesc=desc;
    depthDesc.Format=DXGI_FORMAT_D32_FLOAT;
    depthDesc.BindFlags=D3D11_BIND_DEPTH_STENCIL;
    ComPtr<ID3D11Texture2D> depth;
    ComPtr<ID3D11DepthStencilView> dsv;
    ok(d->CreateTexture2D(&depthDesc,nullptr,&depth));
    ok(d->CreateDepthStencilView(depth.Get(),nullptr,&dsv));
    c->OMSetRenderTargets(1,rtv.GetAddressOf(),dsv.Get());
    D3D11_DEPTH_STENCIL_DESC depthState{};
    depthState.DepthEnable=TRUE;
    depthState.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ZERO;
    depthState.DepthFunc=D3D11_COMPARISON_EQUAL;
    ComPtr<ID3D11DepthStencilState> equal;
    ok(d->CreateDepthStencilState(&depthState,&equal));
    c->OMSetDepthStencilState(equal.Get(),0);
    auto blendState=[&](D3D11_BLEND src,D3D11_BLEND dst){
        D3D11_BLEND_DESC b{};
        auto& rt=b.RenderTarget[0];
        rt.BlendEnable=TRUE;
        rt.SrcBlend=src;rt.DestBlend=dst;rt.BlendOp=D3D11_BLEND_OP_ADD;
        rt.SrcBlendAlpha=D3D11_BLEND_ZERO;rt.DestBlendAlpha=D3D11_BLEND_ONE;rt.BlendOpAlpha=D3D11_BLEND_OP_ADD;
        rt.RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_RED|D3D11_COLOR_WRITE_ENABLE_GREEN|D3D11_COLOR_WRITE_ENABLE_BLUE;
        ComPtr<ID3D11BlendState> state;
        ok(d->CreateBlendState(&b,&state));
        return state;
    };
    auto overlay=blendState(D3D11_BLEND_ONE,D3D11_BLEND_INV_SRC_ALPHA);
    auto tint=blendState(D3D11_BLEND_DEST_COLOR,D3D11_BLEND_ZERO);
    desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;desc.BindFlags=0;
    ok(d->CreateTexture2D(&desc,nullptr,&cpu));
    desc.Usage=D3D11_USAGE_DEFAULT;desc.CPUAccessFlags=0;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    float pixel[]{.5f,.4f,.3f,1};
    D3D11_SUBRESOURCE_DATA initial{pixel,16};
    ok(d->CreateTexture2D(&desc,&initial,&tex));
    ComPtr<ID3D11ShaderResourceView> srv;
    ok(d->CreateShaderResourceView(tex.Get(),nullptr,&srv));
    D3D11_SAMPLER_DESC sam={D3D11_FILTER_MIN_MAG_MIP_LINEAR,D3D11_TEXTURE_ADDRESS_CLAMP,D3D11_TEXTURE_ADDRESS_CLAMP,D3D11_TEXTURE_ADDRESS_CLAMP};
    sam.MaxLOD=10;sam.MaxAnisotropy=1;sam.ComparisonFunc=D3D11_COMPARISON_NEVER;
    ComPtr<ID3D11SamplerState> sampler;
    ok(d->CreateSamplerState(&sam,&sampler));
    for(int i=0;i<2;i++){
        c->PSSetSamplers(i,1,sampler.GetAddressOf());
        c->PSSetShaderResources(i,1,srv.GetAddressOf());
    }
    D3D11_VIEWPORT viewport{0,0,1,1,0,1};
    c->RSSetViewports(1,&viewport);
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    float data[3][272]{};
    ComPtr<ID3D11Buffer> buffers[3];
    for(int i=0;i<3;i++){
        D3D11_BUFFER_DESC b{1088,D3D11_USAGE_DEFAULT,D3D11_BIND_CONSTANT_BUFFER};
        ok(d->CreateBuffer(&b,nullptr,&buffers[i]));
        c->PSSetConstantBuffers(i,1,buffers[i].GetAddressOf());
    }
    data[2][0]=data[2][5]=data[2][10]=data[2][15]=1;
    c->VSSetConstantBuffers(0,1,buffers[1].GetAddressOf());
    data[1][0]=.001f;
    data[0][20]=data[0][21]=data[0][22]=1;
    float base=0, surface=.5f;
    auto render=[&](int mode,float x,float y,float z,float gain,float rough,bool clear=true){
        data[0][8]=1;data[0][17]=float(mode);
        data[0][23]=gain;data[0][25]=rough;
        data[1][16]=x;data[1][17]=y;data[1][18]=z;
        for(int i=0;i<3;i++)c->UpdateSubresource(buffers[i].Get(),0,nullptr,data[i],0,0);
        c->OMSetBlendState(mode==-2?tint.Get():overlay.Get(),nullptr,0xffffffff);
        float blank[4]{base,.25f,.75f,.625f};
        if(clear)c->ClearRenderTargetView(rtv.Get(),blank);
        c->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,surface,0);
        c->Draw(3,0);
        c->CopyResource(cpu.Get(),rt.Get());
        D3D11_MAPPED_SUBRESOURCE m{};
        ok(c->Map(cpu.Get(),0,D3D11_MAP_READ,0,&m));
        auto* rgba=static_cast<float*>(m.pData);
        float result=rgba[0];
        assert(std::isfinite(result) && std::isfinite(rgba[1]) && std::isfinite(rgba[2]));
        assert(rgba[3]==blank[3]);
        if(mode==-2 && surface==.5f){
            assert(std::abs(rgba[1]-blank[1]*data[0][21]*gain)<1e-5f);
            assert(std::abs(rgba[2]-blank[2]*data[0][22]*gain)<1e-5f);
        }
        c->Unmap(cpu.Get(),0);
        std::cout<<result<<" ";
        return result;
    };
    auto expectNear=[](float a,float b){assert(std::abs(a-b)<1e-4f);};
    auto studio=[&](float rough=.1f){return render(0,-.25f,.8f,-.48f,1,rough);};
    auto shadow=[&](){return render(-1,0,1,0,1,.1f);};
    const float a=studio(),b=render(0,.25f,.8f,.48f,1,.1f);
    assert(a>.3 && a>b+.2);
    assert(studio(.8f)<a);
    assert(render(0,-.25f,.8f,-.48f,0,.1f)==0);
    assert(render(1,-41.25f,34.92f,-112.5f,1,.2f)>render(1,0,1,0,1,.2f)+.1f);
    assert(render(2,0,1,.1f,1,.2f)>.1f);
    assert(render(2,0,1,0,1,.1f)>render(2,0,1,0,1,.95f));
    // A subpixel highlight averages down instead of producing an isolated flash.
    data[1][0]=.2f;
    assert(studio()<a*.5f);
    data[1][0]=.001f;
    base=.5f;
    data[0][20]=.5f;data[0][21]=.8f;
    expectNear(render(-2,0,1,0,1.2f,0),.3f);
    data[0][20]=data[0][21]=1;
    data[0][268]=data[0][269]=data[0][31]=1;
    data[0][26]=.25f;
    expectNear(render(-1,0,1,0,1,0,false),.3f*.3f); // tint then shadow, no clear
    expectNear(shadow(),base*.3f);
    expectNear(studio(),(base+a)*.3f);
    expectNear(render(0,0,1,0,0,0),base*.3f); // zero gloss keeps the shadow
    data[0][26]=.125f;
    expectNear(shadow(),base*.65f);
    data[0][26]=-1;
    expectNear(studio(),base+a*.3f); // Meni handles the base shadow itself
    expectNear(shadow(),base);
    data[0][26]=0;
    expectNear(studio(),base+a); // non-receivers ignore contacts
    data[0][26]=.25f;
    data[1][1]=1;
    expectNear(shadow(),base); // no projection on a wall
    data[1][1]=0;
    data[0][29]=.15f;
    expectNear(shadow(),base); // off the floor
    data[0][29]=0;
    data[0][28]=.18f;
    const float edge=shadow();
    assert(edge>base*.3f && edge<base);
    data[0][269]=2;
    assert(shadow()<edge);
    data[0][268]=0;
    expectNear(shadow(),base);
    data[0][268]=61;data[0][267]=-1; // last valid slot, bounded at 60
    expectNear(shadow(),base*.3f);
    surface=.25f;
    expectNear(studio(),base);
    expectNear(shadow(),base);
    expectNear(render(-2,0,1,0,.5f,0),base);
    std::cout<<"WARP PASS\n";
}
