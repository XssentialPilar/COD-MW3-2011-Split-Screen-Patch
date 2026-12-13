#pragma once
// Capture only this game's render stream. A desktop mix, microphone or default
// device change is never a fallback for a missing process loopback endpoint.
namespace game_audio {
struct Activation final : IActivateAudioInterfaceCompletionHandler, IAgileObject {
    LONG refs=1, ready=0;
    IAudioClient* client=nullptr;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** dst) override {
        if (!dst) return E_POINTER;
        *dst=nullptr;
        if (id==IID_IUnknown || id==__uuidof(IActivateAudioInterfaceCompletionHandler))
            *dst=static_cast<IActivateAudioInterfaceCompletionHandler*>(this);
        else if (id==__uuidof(IAgileObject)) *dst=static_cast<IAgileObject*>(this);
        else return E_NOINTERFACE;
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override {return InterlockedIncrement(&refs);}
    ULONG STDMETHODCALLTYPE Release() override {
        LONG n=InterlockedDecrement(&refs);
        if (!n) { if (client) client->Release(); delete this; }
        return n;
    }
    HRESULT STDMETHODCALLTYPE ActivateCompleted(IActivateAudioInterfaceAsyncOperation* op) override {
        IUnknown* device=nullptr;
        HRESULT result=E_FAIL;
        if (SUCCEEDED(op->GetActivateResult(&result,&device)) && device) {
            if (SUCCEEDED(result)) device->QueryInterface(IID_PPV_ARGS(&client));
            device->Release();
        }
        InterlockedExchange(&ready,1);
        return S_OK;
    }
};
struct Mix {
    Activation* pending;
    IAudioClient* client;
    IAudioCaptureClient* stream;
    // The cursors of each pad advance independently.
    short ring[8192*2];
    unsigned head;
    DWORD nextTry;
    void close() {
        if (client) client->Stop();
        if (stream) stream->Release();
        if (client) client->Release();
        if (pending) pending->Release();
        stream=nullptr; client=nullptr; pending=nullptr;
        head=0;
    }
    bool activate() {
        static HMODULE mm=LoadLibraryExW(L"Mmdevapi.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        using Begin=HRESULT (WINAPI*)(LPCWSTR,REFIID,PROPVARIANT*,IActivateAudioInterfaceCompletionHandler*,IActivateAudioInterfaceAsyncOperation**);
        auto begin=mm ? reinterpret_cast<Begin>(GetProcAddress(mm,"ActivateAudioInterfaceAsync")) : nullptr;
        if (!begin) return false;
        // AUDIOCLIENT_ACTIVATION_PARAMS, PROCESS_LOOPBACK, INCLUDE_TARGET_PROCESS_TREE.
        DWORD params[]={1,GetCurrentProcessId(),0};
        PROPVARIANT blob{};
        blob.vt=VT_BLOB; blob.blob={sizeof(params),reinterpret_cast<BYTE*>(params)};
        pending=new Activation;
        IActivateAudioInterfaceAsyncOperation* async=nullptr;
        HRESULT hr=begin(L"VAD\\Process_Loopback",__uuidof(IAudioClient),&blob,pending,&async);
        if (async) async->Release();
        return SUCCEEDED(hr);
    }
    bool poll() {
        if (!stream) {
            if (!pending) return activate();
            if (!InterlockedCompareExchange(&pending->ready,0,0)) return true;
            client=pending->client; pending->client=nullptr;
            pending->Release(); pending=nullptr;
            WAVEFORMATEX w={WAVE_FORMAT_PCM,2,48000,192000,4,16,0};
            if (!client || FAILED(client->Initialize(AUDCLNT_SHAREMODE_SHARED,
                 AUDCLNT_STREAMFLAGS_LOOPBACK|AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM|AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY,
                 300000,0,&w,nullptr)) || FAILED(client->GetService(IID_PPV_ARGS(&stream))) ||
                 FAILED(client->Start())) return false;
        }
        for (int k=0;k<8;k++) {
            BYTE* bytes=nullptr;
            UINT n=0; DWORD flags=0;
            HRESULT hr=stream->GetBuffer(&bytes,&n,&flags,nullptr,nullptr);
            if (hr==AUDCLNT_S_BUFFER_EMPTY) break;
            if (FAILED(hr)) return false;
            auto* src=(const short*)bytes;
            for (UINT i=0;i<n;i++,head++) for (int ear=0;ear<2;ear++)
                ring[2*(head&8191)+ear]=(!src || (flags&AUDCLNT_BUFFERFLAGS_SILENT)) ? 0 : src[2*i+ear];
            if (FAILED(stream->ReleaseBuffer(n))) return false;
        }
        return true;
    }
    bool read(unsigned& pos,short* dst,unsigned frames) const {
        if (head-pos>3072) pos=head>1024 ? head-1024 : 0;
        if (head-pos<frames) { memset(dst,0,4*frames); return false; }
        for (unsigned i=0;i<frames;i++,pos++) for (unsigned ear=0;ear<2;ear++)
            dst[2*i+ear]=ring[2*(pos&8191)+ear]/2;
        return true;
    }
};
static Mix mix;
}
