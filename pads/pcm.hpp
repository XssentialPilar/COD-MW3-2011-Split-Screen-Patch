#pragma once
#include <mmdeviceapi.h>
#include <audioclient.h>
#include "game_audio.hpp"
#include <cfgmgr32.h>
#include <initguid.h>
#include <devpkey.h>
#include <ks.h>
#include <ksmedia.h>

static bool nodeFor(const char* path,DEVINST& node) {
    wchar_t iface[1024],instance[MAX_DEVICE_ID_LEN];
    if (!path || !MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,path,-1,iface,1024)) return false;
    DEVPROPTYPE type=0;
    ULONG len=sizeof(instance);
    if (CM_Get_Device_Interface_PropertyW(iface,&DEVPKEY_Device_InstanceId,&type,
        (BYTE*)instance,&len,0)!=CR_SUCCESS || type!=DEVPROP_TYPE_STRING ||
        CM_Locate_DevNodeW(&node,instance,0)!=CR_SUCCESS) return false;
    return true;
}
// Only route to a *unique*, active quad endpoint in the HID device container.
// No changes to the default playback device, volume, mute or speaker format.
static bool containerFor(const char* path,GUID& id) {
    DEVINST node;
    if (!nodeFor(path,node)) return false;
    DEVPROPTYPE type=0;
    ULONG len=sizeof(id);
    return CM_Get_DevNode_PropertyW(node,&DEVPKEY_Device_ContainerId,&type,(BYTE*)&id,&len,0)
        ==CR_SUCCESS && type==DEVPROP_TYPE_GUID && id!=GUID_NULL;
}
static bool sameContainer(IMMDevice* endpoint,const GUID& id) {
    IPropertyStore* props=nullptr;
    if (FAILED(endpoint->OpenPropertyStore(STGM_READ,&props))) return false;
    PROPVARIANT value{};
    PROPERTYKEY key={DEVPKEY_Device_ContainerId.fmtid,DEVPKEY_Device_ContainerId.pid};
    bool ok=SUCCEEDED(props->GetValue(key,&value)) && value.vt==VT_CLSID &&
        value.puuid && *value.puuid==id;
    PropVariantClear(&value);
    props->Release();
    return ok;
}
static IMMDevice* quadCandidate(const GUID& id) {
    IMMDeviceEnumerator* manager=nullptr;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_INPROC_SERVER,
            IID_PPV_ARGS(&manager)))) return nullptr;
    IMMDeviceCollection* endpoints=nullptr;
    HRESULT hr=manager->EnumAudioEndpoints(eRender,DEVICE_STATE_ACTIVE,&endpoints);
    manager->Release();
    if (FAILED(hr)) return nullptr;
    UINT count=0;
    endpoints->GetCount(&count);
    IMMDevice* found=nullptr;
    for (UINT i=0;i<count;i++) {
        IMMDevice* item=nullptr;
        if (FAILED(endpoints->Item(i,&item))) continue;
        if (!sameContainer(item,id)) { item->Release(); continue; }
        if (found) { item->Release(); found->Release(); found=nullptr; break; }
        found=item;
    }
    endpoints->Release();
    return found;
}
struct Pcm {
    IAudioClient* audio;
    IAudioRenderClient* stream;
    UINT size;
    float phaseL,phaseR,gainL,gainR;
    int encoding;
    void close() {
        if (audio) audio->Stop();
        if (stream) stream->Release();
        if (audio) audio->Release();
        *this={};
    }
    static int format(const WAVEFORMATEX* w) {
        if (!w || w->wFormatTag!=WAVE_FORMAT_EXTENSIBLE || w->cbSize<22 ||
            w->nChannels!=4 || w->nSamplesPerSec!=48000 || w->nBlockAlign!=w->wBitsPerSample/2) return 0;
        auto f=reinterpret_cast<const WAVEFORMATEXTENSIBLE*>(w);
        if (f->dwChannelMask!=KSAUDIO_SPEAKER_QUAD) return 0;
        if (f->SubFormat==KSDATAFORMAT_SUBTYPE_IEEE_FLOAT && w->wBitsPerSample==32) return 1;
        if (f->SubFormat==KSDATAFORMAT_SUBTYPE_PCM && w->wBitsPerSample==16) return 2;
        return 0;
    }
    bool open(const char* path) {
        GUID id{};
        if (!containerFor(path,id)) return false;
        IMMDevice* endpoint=quadCandidate(id);
        if (!endpoint) return false;
        HRESULT hr=endpoint->Activate(__uuidof(IAudioClient),CLSCTX_INPROC_SERVER,nullptr,(void**)&audio);
        endpoint->Release();
        if (FAILED(hr)) return false;
        WAVEFORMATEX* mix=nullptr;
        if (SUCCEEDED(audio->GetMixFormat(&mix))) encoding=format(mix);
        bool ok=encoding && SUCCEEDED(audio->Initialize(AUDCLNT_SHAREMODE_SHARED,
            AUDCLNT_STREAMFLAGS_NOPERSIST,300000,0,mix,nullptr)) &&
            SUCCEEDED(audio->GetBufferSize(&size)) && size>=480 &&
            SUCCEEDED(audio->GetService(IID_PPV_ARGS(&stream))) && SUCCEEDED(audio->Start());
        CoTaskMemFree(mix);
        if (!ok) close();
        return ok;
    }
    void synth(BYTE* dst,UINT frames,unsigned motors) {
        float a=(motors&65535)*(.44f/65535),b=(motors>>16)*(.34f/65535);
        for (UINT i=0;i<frames;i++) {
            gainL+=(a-gainL)*.013f;
            gainR+=(b-gainR)*.013f;
            if (gainL<.00001f) gainL=0;
            if (gainR<.00001f) gainR=0;
            phaseL+=6.2831853f*68/48000;
            phaseR+=6.2831853f*155/48000;
            if (phaseL>=6.2831853f) phaseL-=6.2831853f;
            if (phaseR>=6.2831853f) phaseR-=6.2831853f;
            float l=sinf(phaseL)*gainL, r=sinf(phaseR)*gainR;
            if (encoding==1) {
                float* samples=(float*)dst+4*i;
                samples[0]=samples[1]=0;
                samples[2]=l+.22f*r; samples[3]=r+.22f*l;
            } else {
                short* samples=(short*)dst+4*i;
                samples[0]=samples[1]=0;
                samples[2]=(short)((l+.22f*r)*32767); samples[3]=(short)((r+.22f*l)*32767);
            }
        }
    }
    bool update(unsigned motors) {
        UINT filled=0;
        if (FAILED(audio->GetCurrentPadding(&filled))) return false;
        UINT target=size<720 ? size : 720;
        if (filled>=target) return true;
        BYTE* dst=nullptr;
        UINT frames=target-filled;
        if (FAILED(stream->GetBuffer(frames,&dst))) return false;
        synth(dst,frames,motors);
        return SUCCEEDED(stream->ReleaseBuffer(frames,0));
    }
};
