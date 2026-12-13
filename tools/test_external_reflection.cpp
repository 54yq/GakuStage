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
    struct V {float4 p:SV_Position;float2 uv:TEXCOORD0;float3 w:TEXCOORD1;float3 l:TEXCOORD2;};
    V main(uint id:SV_VertexID){
        V o;float2 xy=float2(id==1?3:-1,id==2?-3:1);o.p=float4(xy,.5,1);
        o.uv=xy;o.l=o.w=float3(xy.x,0,xy.y);return o;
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
    c->OMSetRenderTargets(1,rtv.GetAddressOf(),nullptr);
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
    auto render=[&](int mode,float x,float y,float z,float gain,float rough){
        data[0][8]=1;data[0][17]=float(mode);
        data[0][20]=data[0][21]=data[0][22]=1;
        data[0][23]=gain;data[0][25]=rough;
        data[1][16]=x;data[1][17]=y;data[1][18]=z;
        for(int i=0;i<3;i++)c->UpdateSubresource(buffers[i].Get(),0,nullptr,data[i],0,0);
        float blank[4]{};
        c->ClearRenderTargetView(rtv.Get(),blank);
        c->Draw(3,0);
        c->CopyResource(cpu.Get(),rt.Get());
        D3D11_MAPPED_SUBRESOURCE m{};
        ok(c->Map(cpu.Get(),0,D3D11_MAP_READ,0,&m));
        float result=*static_cast<float*>(m.pData);
        c->Unmap(cpu.Get(),0);
        std::cout<<result<<" ";
        return result;
    };
    const float a=render(0,-.25,.8,-.48,1,.1),b=render(0,.25,.8,.48,1,.1);
    assert(a>.3 && a>b+.2);
    assert(render(0,-.25,.8,-.48,1,.8)<a);
    assert(render(0,-.25,.8,-.48,0,.1)==0);
    assert(render(1,-41.25,34.92,-112.5,1,.2)>render(1,0,1,0,1,.2)+.1);
    assert(render(2,0,1,.1,1,.2)>.1);
    data[0][268]=data[0][269]=data[0][31]=1;
    assert(render(0,-.25,.8,-.48,1,.1)<.4*a);
    std::cout<<"WARP PASS\n";
}
