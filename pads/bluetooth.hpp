#pragma once
#include <opus.h>
namespace sony {
enum Bus { None, Wired, Bluetooth };
// Trust a matching real ancestor, never a forced mapping, display name or
// SDL virtual pad. Virtual HID buses do not have the Sony USB / BT parent.
static Bus busFor(const char* path,unsigned product) {
    DEVINST node;
    if ((product!=0x0ce6 && product!=0x0df2) || !nodeFor(path,node)) return None;
    wchar_t match[48];
    swprintf(match,48,L"USB\\VID_054C&PID_%04X",product);
    bool usb=false,bt=false;
    for (unsigned depth=0;depth<12;depth++) {
        wchar_t id[MAX_DEVICE_ID_LEN]={};
        if (CM_Get_Device_IDW(node,id,MAX_DEVICE_ID_LEN,0)!=CR_SUCCESS) break;
        if (!_wcsnicmp(id,match,wcslen(match))) usb=true;
        if (!_wcsnicmp(id,L"BTHENUM\\",8) || !_wcsnicmp(id,L"BTHLEDEVICE\\",12)) bt=true;
        if (!_wcsnicmp(id,L"ROOT\\",5) || !_wcsnicmp(id,L"SWD\\",4)) return None;
        if (!_wcsnicmp(id,L"PCI\\",4) || !_wcsnicmp(id,L"USB\\ROOT_HUB",12) || !_wcsnicmp(id,L"ACPI\\",5))
            return bt ? Bluetooth : usb ? Wired : None;
        DEVINST parent;
        if (CM_Get_Parent(&parent,node,0)!=CR_SUCCESS) break;
        node=parent;
    }
    return None;
}
static unsigned crc(const BYTE* src,unsigned count) {
    unsigned c=~0xeada2d49u; // CRC32 after HID output prefix A2
    while (count--) {
        c^=*src++;
        for (int b=0;b<8;b++) c=(c>>1)^(0xedb88320u & (0u-(c&1u)));
    }
    return ~c;
}
struct Packet {
    BYTE bytes[334];
    unsigned size;
    void seal() {
        unsigned c=crc(bytes,size-4);
        memcpy(bytes+size-4,&c,4);
    }
    void init(BYTE type,BYTE seq) {
        size=type==0x35 ? 334 : 142;
        memset(bytes,0,size);
        bytes[0]=type; bytes[1]=seq<<4;
    }
    void route(BYTE seq,bool headset) {
        init(0x32,seq);
        bytes[2]=0x90; bytes[3]=63;
        bytes[4]=0xb0; bytes[5]=0x80;
        bytes[8]=bytes[9]=44;
        bytes[11]=headset ? 0x20 : 0;
        bytes[41]=3;
        seal();
    }
    void stream(BYTE seq,BYTE tick,BYTE type) {
        init(type==0x92 ? 0x32 : 0x35,seq);
        bytes[2]=0x91; bytes[3]=7; bytes[4]=0xfe;
        bytes[9]=255; bytes[10]=tick; bytes[11]=type;
        bytes[12]=type==0x92 ? 64 : 200;
    }
};
struct Transfer {
    OVERLAPPED io;
    Packet packet;
    bool waiting;
    bool send(HANDLE handle,const Packet& p) {
        DWORD done=0;
        if (waiting && (!GetOverlappedResult(handle,&io,&done,FALSE) || done!=packet.size)) return false;
        waiting=false;
        packet=p;
        if (!io.hEvent) io.hEvent=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        if (!io.hEvent) return false;
        ResetEvent(io.hEvent);
        if (WriteFile(handle,packet.bytes,packet.size,&done,&io)) return done==packet.size;
        waiting=GetLastError()==ERROR_IO_PENDING;
        return waiting;
    }
    void close(HANDLE handle) {
        if (waiting) {
            CancelIoEx(handle,&io);
            DWORD n;
            GetOverlappedResult(handle,&io,&n,TRUE);
        }
        if (io.hEvent) CloseHandle(io.hEvent);
        *this={};
    }
};
struct Wireless {
    static constexpr Uint64 interval=10666667; // 32 stereo frames at 3000 Hz
    HANDLE file;
    Transfer control,pcm,sound;
    OpusEncoder* encoder;
    Uint64 next;
    unsigned cursor,route,tail;
    BYTE seq,audioCount,pcmCount;
    float phase[2],gain[2];
    bool open(const char* path) {
        wchar_t name[1024];
        if (!path || !MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,path,-1,name,1024)) return false;
        file=CreateFileW(name,GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,FILE_FLAG_OVERLAPPED,nullptr);
        if (file==INVALID_HANDLE_VALUE) file=nullptr;
        return file!=nullptr;
    }
    void close() {
        if (file) {
            control.close(file); pcm.close(file); sound.close(file);
            CloseHandle(file);
        }
        if (encoder) opus_encoder_destroy(encoder);
        *this={};
    }
    bool encode(Packet& p,const short* samples,bool headset) {
        if (!encoder) {
            int err;
            encoder=opus_encoder_create(48000,2,OPUS_APPLICATION_AUDIO,&err);
            if (!encoder || opus_encoder_ctl(encoder,OPUS_SET_BITRATE(160000)) ||
                opus_encoder_ctl(encoder,OPUS_SET_VBR(0)) || opus_encoder_ctl(encoder,OPUS_SET_COMPLEXITY(3))) return false;
        }
        short block[960];
        for (unsigned i=0;i<480;i++) {
            unsigned k=i*16/15,frac=i*16%15;
            for (int ear=0;ear<2;ear++) block[i*2+ear]=
                (samples[k*2+ear]*(15-frac)+samples[(k+1)*2+ear]*frac)/15;
        }
        p.stream(seq++,audioCount++,headset ? 0x96 : 0x93);
        if (opus_encode(encoder,block,480,p.bytes+13,200)!=200) return false;
        p.seal();
        return true;
    }
    void render(Packet& p,unsigned motors) {
        p.stream(seq++,pcmCount++,0x92);
        for (int i=0;i<64;i++) {
            int ch=i&1;
            float target=((motors>>(16*ch))&65535)*(ch ? 48.f : 60.f)/65535;
            gain[ch]+=.19f*(target-gain[ch]);
            phase[ch]+=6.2831853f*(ch ? 155 : 68)/3000;
            if (phase[ch]>=6.2831853f) phase[ch]-=6.2831853f;
            p.bytes[13+i]=(BYTE)(int)(gain[ch]*sinf(phase[ch]));
        }
        p.seal();
    }
    bool update(unsigned motors,unsigned target,Uint64 now) {
        if (motors) tail=3;
        if (!target && !tail) { next=route=0; return true; }
        if (now<next) return true;
        next=(now-next>interval ? now : next)+interval;
        Packet p{};
        if (target && target!=route) {
            p.route(seq++,target==pad_api::Headset);
            if (!control.send(file,p)) return false;
            cursor=0;
        }
        route=target;
        if (tail) {
            render(p,motors);
            if (!pcm.send(file,p)) return false;
            if (!motors) --tail;
        }
        if (route) {
            short samples[1024];
            game_audio::mix.read(cursor,samples,512);
            if (!encode(p,samples,route==pad_api::Headset) || !sound.send(file,p)) return false;
        }
        return true;
    }
};
}
