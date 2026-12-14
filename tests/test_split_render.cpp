#include <windows.h>
#include <d3d9.h>
#include <cstdio>
#include <initializer_list>
#include <stdexcept>
#include <wrl/client.h>
#include "../src/split_view_present.cpp"

using Microsoft::WRL::ComPtr;
static void check(HRESULT hr) {
    if (FAILED(hr)) { std::fprintf(stderr,"HRESULT %08lx\n",static_cast<unsigned long>(hr)); throw std::runtime_error("D3D9"); }
}

static void verify(IDirect3D9* api, HWND window, D3DMULTISAMPLE_TYPE msaa) {
    constexpr unsigned w = 641, h = 481;
    D3DPRESENT_PARAMETERS pp{};
    pp.Windowed = TRUE; pp.hDeviceWindow = window; pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    pp.BackBufferWidth = w; pp.BackBufferHeight = h; pp.BackBufferFormat = D3DFMT_X8R8G8B8;
    pp.MultiSampleType = msaa; pp.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
    ComPtr<IDirect3DDevice9> d;
    check(api->CreateDevice(0,D3DDEVTYPE_HAL,window,D3DCREATE_SOFTWARE_VERTEXPROCESSING,&pp,&d));
    ComPtr<IDirect3DSwapChain9> chain;
    ComPtr<IDirect3DSurface9> back, read, resolved;
    check(d->GetSwapChain(0,&chain));
    check(chain->GetBackBuffer(0,D3DBACKBUFFER_TYPE_MONO,&back));
    check(d->CreateRenderTarget(w,h,pp.BackBufferFormat,D3DMULTISAMPLE_NONE,0,FALSE,&resolved,nullptr));
    check(d->CreateOffscreenPlainSurface(w,h,pp.BackBufferFormat,D3DPOOL_SYSTEMMEM,&read,nullptr));
    FrameTrace t{};
    const RECT topRows{0,0,w,h/2};
    const RECT bottomRows{0,0,w,h-h/2};
    check(d->ColorFill(back.Get(),nullptr,0xff00ff00u));
    check(d->ColorFill(back.Get(),&topRows,0xffff0000u));
    compose_split_view(chain.Get(),d.Get(),1,&t);
    if (t.status != 2) throw std::runtime_error("top capture");
    check(d->ColorFill(back.Get(),nullptr,0xff00ff00u));
    check(d->ColorFill(back.Get(),&bottomRows,0xff0000ffu));
    compose_split_view(chain.Get(),d.Get(),2,&t);
    check(t.status);
    if (!t.cache.images[0] || !t.cache.images[1] || t.cache.images[0] == t.cache.images[1])
        throw std::runtime_error("seat color targets alias");
    if (t.composed != 1) throw std::runtime_error("missing pair");
    check(d->StretchRect(back.Get(),nullptr,resolved.Get(),nullptr,D3DTEXF_NONE));
    check(d->GetRenderTargetData(resolved.Get(),read.Get()));
    D3DLOCKED_RECT lock{};
    check(read->LockRect(&lock,nullptr,D3DLOCK_READONLY));
    unsigned wrong = 0;
    for (unsigned y=0; y<h; ++y) {
        auto* row = reinterpret_cast<const unsigned*>(static_cast<const char*>(lock.pBits)+y*lock.Pitch);
        for (unsigned x=0; x<w; ++x)
            wrong += (row[x] & 0xffffffu) != (y < h/2 ? 0xff0000u : 0x0000ffu);
    }
    read->UnlockRect();
    compose_split_view(nullptr,nullptr,0,&t);
    if (wrong) { std::fprintf(stderr,"%u incorrect pixels\n",wrong); throw std::runtime_error("composite"); }
    std::printf("PASS: HAL 641 x 481, samples=%u, all %u pixels verified\n",unsigned(msaa),w*h);
}

int main() {
    try {
        HWND window = CreateWindowW(L"STATIC",L"Split renderer test",WS_POPUP,0,0,641,481,
                                    nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        if (!window) return 2;
        ComPtr<IDirect3D9> api;
        api.Attach(Direct3DCreate9(D3D_SDK_VERSION));
        if (!api) return 3;
        verify(api.Get(),window,D3DMULTISAMPLE_NONE);
        for (auto n : {D3DMULTISAMPLE_2_SAMPLES,D3DMULTISAMPLE_4_SAMPLES}) {
            if (SUCCEEDED(api->CheckDeviceMultiSampleType(0,D3DDEVTYPE_HAL,D3DFMT_X8R8G8B8,TRUE,n,nullptr)))
                verify(api.Get(),window,n);
            else std::printf("SKIP: device does not expose samples=%u\n",unsigned(n));
        }
        DestroyWindow(window);
    } catch (const std::exception& e) { std::fprintf(stderr,"%s\n",e.what()); return 1; }
}
