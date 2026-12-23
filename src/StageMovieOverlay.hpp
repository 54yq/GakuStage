#pragma once
#include "SubtitleLineStyle.hpp"
#include <d2d1.h>
#include <dwrite_3.h>
#include <filesystem>
#include <cmath>
#include <winrt/base.h>
#pragma comment(lib,"d2d1.lib")
#pragma comment(lib,"dwrite.lib")

namespace GakuStage {
// Immutable per-slot snapshot. The encoder can trail the live clock by several frames.
struct MovieOverlay {
    float aspect{};
    std::string original,chinese;
    SubtitleLineStyle jp,zh;
    std::filesystem::path font;
    bool operator==(const MovieOverlay&)const=default;
};

class MovieOverlayRenderer {
    template<class T> using Ptr=winrt::com_ptr<T>;
    Ptr<IDWriteFactory5> writer;
    Ptr<ID2D1RenderTarget> target;
    Ptr<ID3D11ShaderResourceView> view;
    Ptr<ID3D11Buffer> gate;
    MovieOverlay previous;
    struct Font {
        std::filesystem::path path;
        Ptr<IDWriteFontCollection1> collection;
        std::wstring family;
    } fonts[2];

    void Load(Font& font,const std::filesystem::path& path){
        if(font.collection && font.path==path)return;
        Ptr<IDWriteFontFile> file;
        winrt::check_hresult(writer->CreateFontFileReference(path.c_str(),nullptr,file.put()));
        Ptr<IDWriteFontSetBuilder1> builder;
        winrt::check_hresult(writer->CreateFontSetBuilder(builder.put()));
        winrt::check_hresult(builder->AddFontFile(file.get()));
        Ptr<IDWriteFontSet> set;
        winrt::check_hresult(builder->CreateFontSet(set.put()));
        Font result;
        winrt::check_hresult(writer->CreateFontCollectionFromFontSet(set.get(),result.collection.put()));
        Ptr<IDWriteFontFamily> family;
        winrt::check_hresult(result.collection->GetFontFamily(0,family.put()));
        Ptr<IDWriteLocalizedStrings> names;
        winrt::check_hresult(family->GetFamilyNames(names.put()));
        UINT32 length{};
        winrt::check_hresult(names->GetStringLength(0,&length));
        result.family.resize(length+1);
        winrt::check_hresult(names->GetString(0,result.family.data(),length+1));
        result.path=path;
        font=std::move(result);
    }

    void Draw(Font& font,const std::string& text,const SubtitleLineStyle& s,const std::filesystem::path& fallback){
        if(text.empty() || s.color[3]<=0)return;
        auto path=fallback;
        wchar_t root[MAX_PATH]{};
        if(!s.font.empty() && s.font!="native" && GetWindowsDirectoryW(root,MAX_PATH)){
            auto candidate=std::filesystem::path(root)/L"Fonts"/s.font;
            if(std::filesystem::is_regular_file(candidate))path=candidate;
        }
        Load(font,path);
        Ptr<IDWriteTextFormat> format;
        winrt::check_hresult(writer->CreateTextFormat(font.family.c_str(),font.collection.get(),
            (s.fontStyle&1)?DWRITE_FONT_WEIGHT_BOLD:DWRITE_FONT_WEIGHT_NORMAL,
            (s.fontStyle&2)?DWRITE_FONT_STYLE_ITALIC:DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL,s.size,L"ja-JP",format.put()));
        auto size=target->GetSize();
        const auto box=s.Layout();
        const float scale=size.width/1920.f,width=(box.right-box.left)*1920.f,height=box.height;
        auto line=winrt::to_hstring(text);
        Ptr<IDWriteTextLayout> layout;
        winrt::check_hresult(writer->CreateTextLayout(line.c_str(),line.size(),format.get(),width,height,layout.put()));
        layout->SetTextAlignment((s.alignment&1)?DWRITE_TEXT_ALIGNMENT_LEADING:
            (s.alignment&4)?DWRITE_TEXT_ALIGNMENT_TRAILING:DWRITE_TEXT_ALIGNMENT_CENTER);
        layout->SetParagraphAlignment(s.topAligned?DWRITE_PARAGRAPH_ALIGNMENT_NEAR:DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        if(s.characterSpacing)layout.as<IDWriteTextLayout1>()->SetCharacterSpacing(0,s.characterSpacing*s.size/100.f,0,{0,line.size()});
        if(s.lineSpacing)layout->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM,
            std::max(1.f,s.size*(1.2f+s.lineSpacing/100.f)),s.size);
        winrt::check_hresult(layout->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP));
        DWRITE_TEXT_METRICS metrics{};
        winrt::check_hresult(layout->GetMetrics(&metrics));
        const float fit=metrics.width>width ? width/metrics.width : 1.f;
        // Measure after shaping and alignment. Font ascenders and extra leading
        // can otherwise push the original line down into the translated line.
        DWRITE_OVERHANG_METRICS ink{};
        winrt::check_hresult(layout->GetOverhangMetrics(&ink));
        const float x=box.left*1920.f;
        const float anchorY=size.height/scale*(1-box.anchorY);
        const float inkTop=-ink.top,inkBottom=height+ink.bottom;
        const float y=anchorY-(s.topAligned ? height*.5f+inkTop : (inkTop+inkBottom)*.5f);
        // Scale around the alignment anchor so short cues and custom positions stay put.
        const float pivotX=x+((s.alignment&1)?0.f:(s.alignment&4)?width:width*.5f);
        const float pivotY=s.topAligned ? anchorY-height*.5f : anchorY;
        target->SetTransform(D2D1::Matrix3x2F::Scale(fit,fit,{pivotX,pivotY}) *
                             D2D1::Matrix3x2F::Scale(scale,scale));
        Ptr<ID2D1SolidColorBrush> brush;
        winrt::check_hresult(target->CreateSolidColorBrush(D2D1::ColorF(0u),brush.put()));
        auto paint=[&](float dx,float dy){
            target->DrawTextLayout({x+dx,y+dy},layout.get(),brush.get(),D2D1_DRAW_TEXT_OPTIONS_NO_SNAP);
        };
        auto ring=[&](float dx,float dy,float radius){
            for(int i=0;i<12;i++){
                float a=i*.52359878f;
                paint(dx+radius*std::cos(a),dy+radius*std::sin(a));
            }
        };
        // Approximate TMP distance-field effects in the transparent DirectWrite layer.
        if(s.shadowEnabled){
            auto c=s.shadowColor;
            brush->SetColor({c[0],c[1],c[2],c[3]*s.color[3]*(1-.85f*s.shadowSoftness)});
            float r=s.size*.1f,dx=s.shadowOffsetX*r,dy=-s.shadowOffsetY*r;
            paint(dx,dy);
            float spread=r*(s.shadowDilate+s.shadowSoftness)*.5f;
            if(spread>0)ring(dx,dy,spread);
        }
        if(s.outlineWidth>0){
            brush->SetColor({s.outline[0]/255.f,s.outline[1]/255.f,s.outline[2]/255.f,s.color[3]});
            ring(0,0,s.outlineWidth*s.size*.1f);
        }
        brush->SetColor({s.color[0],s.color[1],s.color[2],s.color[3]});
        paint(0,0);
    }
    void Init(ID3D11Device* device,unsigned w,unsigned h){
        winrt::check_hresult(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory5),
            reinterpret_cast<IUnknown**>(writer.put())));
        Ptr<ID2D1Factory> factory;
        winrt::check_hresult(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,factory.put()));
        D3D11_TEXTURE2D_DESC d{};
        d.Width=w;d.Height=h;d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;
        d.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
        d.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_RENDER_TARGET;
        Ptr<ID3D11Texture2D> image;
        winrt::check_hresult(device->CreateTexture2D(&d,nullptr,image.put()));
        winrt::check_hresult(device->CreateShaderResourceView(image.get(),nullptr,view.put()));
        auto props=D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
            D2D1::PixelFormat(d.Format,D2D1_ALPHA_MODE_PREMULTIPLIED),96,96);
        winrt::check_hresult(factory->CreateDxgiSurfaceRenderTarget(image.as<IDXGISurface>().get(),props,target.put()));
        target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    }
public:
    void Update(ID3D11Device* device,unsigned w,unsigned h,const MovieOverlay& layer){
        if(layer==previous)return;
        if(layer.aspect!=previous.aspect){
            gate=nullptr;
            if(layer.aspect>0){
                float values[4]{layer.aspect};
                D3D11_BUFFER_DESC desc{16,D3D11_USAGE_IMMUTABLE,D3D11_BIND_CONSTANT_BUFFER};
                D3D11_SUBRESOURCE_DATA data{values};
                winrt::check_hresult(device->CreateBuffer(&desc,&data,gate.put()));
            }
        }
        if(!layer.original.empty() || !layer.chinese.empty()){
            if(!target)Init(device,w,h);
            target->BeginDraw();
            target->Clear(D2D1::ColorF(0,0,0,0));
            try{
                Draw(fonts[0],layer.original,layer.jp,layer.font);
                Draw(fonts[1],layer.chinese,layer.zh,layer.font);
            }catch(...){target->EndDraw();throw;}
            winrt::check_hresult(target->EndDraw());
        }
        previous=layer;
    }
    void Bind(ID3D11DeviceContext* ctx,bool active){
        auto* image=active && (!previous.original.empty() || !previous.chinese.empty())?view.get():nullptr;
        auto* params=active?gate.get():nullptr;
        ctx->CSSetShaderResources(1,1,&image);
        ctx->CSSetConstantBuffers(0,1,&params);
    }
};
}
