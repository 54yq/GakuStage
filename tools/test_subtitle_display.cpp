#include <d3d11.h>
#include <cassert>
#include <iostream>
#include "../src/SubtitleDisplay.hpp"
#include "../src/StageMovieOverlay.hpp"
#pragma comment(lib,"d3d11.lib")
using namespace GakuStage;
using winrt::com_ptr;

int main() {
    assert(SubtitleDisplayText("A\r\nB\nC\rD")=="A B C D");
    assert(SubtitleDisplayText("<size=40>A<br>B</size>")=="A B");
    assert(SubtitleDisplayText("A < B　♡")=="A < B　♡");
    assert(SubtitleDisplayText("A</size>")=="A");
    assert(SubtitleDisplayText("").empty());
    com_ptr<ID3D11Device> device;
    com_ptr<ID3D11DeviceContext> ctx;
    winrt::check_hresult(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,
        D3D11_CREATE_DEVICE_BGRA_SUPPORT,nullptr,0,D3D11_SDK_VERSION,device.put(),nullptr,ctx.put()));
    MovieOverlayRenderer renderer;
    MovieOverlay layer;
    layer.font=std::filesystem::absolute("data/fonts/gkamsZHFontMIX.otf");
    layer.jp.topAligned=true;
    layer.jp.alignment=258;
    layer.jp.y=7.593f;
    layer.zh.y=6;
    layer.zh.characterSpacing=2;
    layer.jp.size=layer.zh.size=42;
    layer.zh.color={0,1,0,1};
    auto check=[&](std::string jp,std::string zh,float width){
        layer.jp.width=layer.zh.width=width;
        layer.original=SubtitleDisplayText(jp);
        layer.chinese=SubtitleDisplayText(zh);
        assert(layer.original.find_first_of("<\r\n")==std::string::npos);
        assert(layer.chinese.find_first_of("<\r\n")==std::string::npos);
        renderer.Update(device.get(),1920,1080,layer);
        renderer.Bind(ctx.get(),true);
        com_ptr<ID3D11ShaderResourceView> view;
        ctx->CSGetShaderResources(1,1,view.put());
        com_ptr<ID3D11Resource> image;
        view->GetResource(image.put());
        D3D11_TEXTURE2D_DESC desc{};
        image.as<ID3D11Texture2D>()->GetDesc(&desc);
        desc.BindFlags=0;
        desc.Usage=D3D11_USAGE_STAGING;
        desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        com_ptr<ID3D11Texture2D> copy;
        winrt::check_hresult(device->CreateTexture2D(&desc,nullptr,copy.put()));
        ctx->CopyResource(copy.get(),image.get());
        D3D11_MAPPED_SUBRESOURCE map{};
        winrt::check_hresult(ctx->Map(copy.get(),0,D3D11_MAP_READ,0,&map));
        int bottom=-1,top=1080,left=1920,right=0;
        for(int y=0;y<1080;++y)for(int x=0;x<1920;++x){
            auto p=static_cast<unsigned char*>(map.pData)+y*map.RowPitch+x*4;
            if(p[1]<150)continue;
            if(p[2]>100)bottom=std::max(bottom,y);
            else top=std::min(top,y);
            left=std::min(left,x);
            right=std::max(right,x);
            assert(y<1079);
        }
        ctx->Unmap(copy.get(),0);
        renderer.Bind(ctx.get(),false);
        std::cout<<width<<"% x="<<left<<".."<<right<<" jpBottom="<<bottom<<" zhTop="<<top<<std::endl;
        assert(bottom>0 && top<1080 && bottom<top);
        assert(left>=960-width*9.6f-3 && right<=960+width*9.6f+3);
    };
    check("（しゅきしゅきだいしゅき～っ）<br>はい　よくできました　はーと",
          "（喜欢喜欢最喜欢～）<br>嗯　做得非常棒哦　♡",100);
    for(float width:{100.f,30.f,10.f})
        check("<size=37>（しゅき　しゅき　だいしゅき）<br>いいぞ！いいぞ！</size>",
              "（喜欢　喜欢　最喜欢！）<br>好耶！好耶！",width);
    check("いつも","一直",100);
}
