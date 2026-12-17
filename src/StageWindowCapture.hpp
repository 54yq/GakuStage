#pragma once
#include "WindowSearch.hpp"
#include <d3d11.h>
#include <dwmapi.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>
#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#pragma comment(lib,"windowsapp.lib")
#pragma comment(lib,"dwmapi.lib")
#pragma comment(lib,"d3d11.lib")

namespace GakuStage {
// Only the encoder worker touches the capture pool and its independent D3D device.
class StageWindowCapture {
    using Pool=winrt::Windows::Graphics::Capture::Direct3D11CaptureFramePool;
    using Item=winrt::Windows::Graphics::Capture::GraphicsCaptureItem;
    using Capture=winrt::Windows::Graphics::Capture::GraphicsCaptureSession;
    HWND hwnd{};
    winrt::com_ptr<ID3D11Device> device;
    winrt::com_ptr<ID3D11DeviceContext> context;
    winrt::com_ptr<ID3D11Texture2D> staging;
    Pool pool{nullptr};
    Capture capture{nullptr};
    bool initialized{};
public:
    // DWM and WGC return physical pixels even for a DPI-virtualized host.
    struct PhysicalPixels {
        DPI_AWARENESS_CONTEXT prior=SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        ~PhysicalPixels(){if(prior)SetThreadDpiAwarenessContext(prior);}
    };
    ~StageWindowCapture(){
        try {if(capture)capture.Close();} catch(...){}
        try {if(pool)pool.Close();} catch(...){}
        capture=nullptr;pool=nullptr;
        staging=nullptr;context=nullptr;device=nullptr;
        if(initialized)winrt::uninit_apartment();
    }
    winrt::com_ptr<ID3D11Texture2D> gpuCrop;
    int64_t intervalTicks=-1;
    void Start(HWND window,unsigned w,unsigned h,unsigned fps=60){
        hwnd=window;
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
        initialized=true;
        if(!Capture::IsSupported())throw winrt::hresult_error(E_NOTIMPL);
        auto interop=winrt::get_activation_factory<Item,IGraphicsCaptureItemInterop>();
        Item item{nullptr};
        winrt::check_hresult(interop->CreateForWindow(hwnd,winrt::guid_of<Item>(),winrt::put_abi(item)));
        winrt::check_hresult(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,
            D3D11_CREATE_DEVICE_BGRA_SUPPORT,nullptr,0,D3D11_SDK_VERSION,device.put(),nullptr,context.put()));
        winrt::Windows::Graphics::DirectX::Direct3D11::IDirect3DDevice gpu{nullptr};
        winrt::check_hresult(CreateDirect3D11DeviceFromDXGIDevice(device.as<IDXGIDevice>().get(),
            reinterpret_cast<IInspectable**>(winrt::put_abi(gpu))));
        D3D11_TEXTURE2D_DESC desc{w,h,1,1,DXGI_FORMAT_B8G8R8A8_UNORM,{1,0},
            D3D11_USAGE_STAGING,0,D3D11_CPU_ACCESS_READ,0};
        desc.Usage=D3D11_USAGE_DEFAULT;desc.CPUAccessFlags=0;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        if(FAILED(device->CreateTexture2D(&desc,nullptr,gpuCrop.put())))gpuCrop=nullptr;
        pool=Pool::CreateFreeThreaded(gpu,winrt::Windows::Graphics::DirectX::DirectXPixelFormat::B8G8R8A8UIntNormalized,3,item.Size());
        capture=pool.CreateCaptureSession(item);
        // Let high-refresh windows deliver every presentation. Index() still caps output.
        if(auto timing=capture.try_as<winrt::Windows::Graphics::Capture::IGraphicsCaptureSession5>()){
            try{
                if(fps>60)timing.MinUpdateInterval(winrt::Windows::Foundation::TimeSpan{10000});
                intervalTicks=timing.MinUpdateInterval().count();
            }catch(const winrt::hresult_error&){intervalTicks=-2;}
        }
        if(auto cursor=capture.try_as<winrt::Windows::Graphics::Capture::IGraphicsCaptureSession2>())
            cursor.IsCursorCaptureEnabled(false);
        // Closing a short recording can release the last MTA reference while
        // Windows still has capture callbacks queued in GraphicsCapture.dll.
        // Keep the loaded system runtime resident, never the session or textures.
        HMODULE runtime{};
        if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN,L"GraphicsCapture.dll",&runtime))
            winrt::throw_last_error();
        capture.StartCapture();
    }
    template<class Accept>
    bool Read(unsigned w,unsigned h,Accept accept,bool direct=false){
        auto frame=pool.TryGetNextFrame();
        if(!frame)return false;
        const auto stamp=frame.SystemRelativeTime().count();
        auto* dst=accept(stamp);
        if(!dst)return false;
        PhysicalPixels physical;
        RECT client{},bounds{};
        POINT origin{};
        auto size=frame.ContentSize();
        if(!GetClientRect(hwnd,&client) || client.right!=w || client.bottom!=h ||
           !ClientToScreen(hwnd,&origin) || IsIconic(hwnd))throw winrt::hresult_error(E_BOUNDS);
        if(FAILED(DwmGetWindowAttribute(hwnd,DWMWA_EXTENDED_FRAME_BOUNDS,&bounds,sizeof(bounds))) ||
           bounds.right-bounds.left!=size.Width || bounds.bottom-bounds.top!=size.Height)
            if(!GetWindowRect(hwnd,&bounds))throw winrt::hresult_error(E_BOUNDS);
        LONG x=size.Width==w?0:origin.x-bounds.left,y=size.Height==h?0:origin.y-bounds.top;
        auto access=frame.Surface().as<Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess>();
        winrt::com_ptr<ID3D11Texture2D> texture;
        winrt::check_hresult(access->GetInterface(__uuidof(ID3D11Texture2D),texture.put_void()));
        D3D11_TEXTURE2D_DESC desc{};
        texture->GetDesc(&desc);
        if(x<0 || y<0 || x+LONG(w)>size.Width || y+LONG(h)>size.Height || x+w>desc.Width || y+h>desc.Height)
            throw winrt::hresult_error(E_BOUNDS);
        D3D11_BOX box{UINT(x),UINT(y),0,UINT(x)+w,UINT(y)+h,1};
        if(direct){
            context->CopySubresourceRegion(gpuCrop.get(),0,0,0,0,texture.get(),0,&box);
            frame.Close();
            return true;
        }
        if(!staging){
            D3D11_TEXTURE2D_DESC cpu{w,h,1,1,DXGI_FORMAT_B8G8R8A8_UNORM,{1,0},
                D3D11_USAGE_STAGING,0,D3D11_CPU_ACCESS_READ,0};
            winrt::check_hresult(device->CreateTexture2D(&cpu,nullptr,staging.put()));
        }
        context->CopySubresourceRegion(staging.get(),0,0,0,0,texture.get(),0,&box);
        frame.Close();
        D3D11_MAPPED_SUBRESOURCE map{};
        winrt::check_hresult(context->Map(staging.get(),0,D3D11_MAP_READ,0,&map));
        for(unsigned row=0;row<h;++row)
            memcpy(dst+size_t(row)*w*4,static_cast<BYTE*>(map.pData)+size_t(row)*map.RowPitch,w*4);
        context->Unmap(staging.get(),0);
        return true;
    }
};
}
