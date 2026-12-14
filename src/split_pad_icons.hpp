#pragma once
// Private, immutable UI materials cloned from IW5's resident white material.
// Never register them in the DB or patch a shared texture table.
namespace pad_icons {
enum Family : U32 { pc, xbox, ds3, ds4, dualSense };
constexpr U32 actions=24, playStationCount=136, fullSize=actions+28, tileCount=actions+playStationCount;
extern "C" const Byte xbox_tiles[];
extern "C" const Byte ps_tiles[];
extern "C" const char ps_names[];
inline U32 mask(U32 slot) {
    return slot>=1 && slot<=4 ? 1u<<(slot-1) : slot>=6 && slot<=9 ? 1u<<(slot-2) : 0;
}
// The active slot identifies the prompt family even with mixed controllers.
inline Family family(U32 bits) {
    if (!bits) return pc;
#ifdef GUEST_INPUT_STATE_ADDRESS
    const auto* input=reinterpret_cast<const U32*>(GUEST_INPUT_STATE_ADDRESS);
    const U32 bit=__builtin_ctz(bits);
    if (bit>=4 && bit<8 && (input[88/4]&(1u<<(bit-4)))) {
        const U32 pid=input[128/4+bit-4];
        if (pid==0x0268 || pid==2) return ds3;
        if (pid==0x0ce6 || pid==0x0df2) return dualSense;
        return ds4;
    }
#endif
    return xbox;
}
inline U32 tile(Family device,U32 key) {
    if (device==pc || key>=actions) return tileCount;
    if (device==xbox) return key;
    if (device>=ds4 && (key==4 || key==5)) key=24+2*(device-ds4)+(key-4);
    return actions+key;
}
struct Tile {
    Byte material[104],table[12],image[32];
    void* texture;
    U32 failed;
};
struct Cache {
    void* device;
    const Byte* white;
    const Byte* source;
    Tile tiles[tileCount];
    U32 draws[tileCount];
    Tile compass;
};
// tileCount remains the sentinel for an unmapped button.
constexpr U32 compassId=tileCount+1;
static_assert(sizeof(Cache)<=0x7000);
inline Cache& cache() {
    return *reinterpret_cast<Cache*>(MENU_DATA_ADDRESS+SPLIT_ARMORY_OFFSET+0x208000);
}
template<class T> inline T method(void* p,U32 i) {
    return reinterpret_cast<T>((*static_cast<void***>(p))[i]);
}
inline void release(void* p) {
    if (p) method<U32(__stdcall*)(void*)>(p,2)(p);
}
// Draw the neutral D-pad at each mip size, once per device. Keep the
// inexpensive inventory/button atlas and its indices unchanged.
inline void compassRow(Byte* pixels,U32 side,U32 y) {
    const int v=int((2*y+1)*64/side)-64;
    for (U32 x=0;x<side;x++,pixels+=4) {
        const int u=int((2*x+1)*64/side)-64;
        const int r=u*u+v*v, ax=u<0 ? -u : u, ay=v<0 ? -v : v;
        const int edge=ax<ay ? ax : ay;
        const bool cross=edge<19;
        int l=35,alpha=130;
        if (r>=4096) { l=0; alpha=0; }
        else if (r>3600) { l=12; alpha=210; }
        else if (r>3249 || (edge<23 && !cross)) { l=170; alpha=188; }
        else if (cross) { l=85-v/5; alpha=190; }
        pixels[0]=Byte(l+6); pixels[1]=Byte(l+4); pixels[2]=Byte(l);
        pixels[3]=Byte(v>12 ? alpha*(76-v)/64 : alpha);
    }
}
inline void* upload(void* dev,U32 id) {
    using Create=int(__stdcall*)(void*,U32,U32,U32,U32,U32,U32,void**,void*);
    struct Locked { int pitch; Byte* bits; };
    using Lock=int(__stdcall*)(void*,U32,Locked*,void*,U32);
    using Unlock=int(__stdcall*)(void*,U32);
    void* tex=nullptr;
    // A8R8G8B8, D3DPOOL_MANAGED. The driver retains it across a normal Reset.
    const U32 width=id<fullSize ? 128 : 64, levels=id<fullSize ? 4 : 3;
    if (method<Create>(dev,23)(dev,width,width,levels,0,21,1,&tex,nullptr)<0 || !tex) return nullptr;
    const Byte* data=id==compassId ? nullptr : id<actions ? xbox_tiles+id*87040 :
        id<fullSize ? ps_tiles+(id-actions)*87040 : ps_tiles+28*87040+(id-fullSize)*21504;
    for (U32 level=0;level<levels;++level) {
        const U32 side=width>>level;
        Locked lock{};
        if (method<Lock>(tex,19)(tex,level,&lock,nullptr,0)<0) { release(tex); return nullptr; }
        const bool valid=lock.bits && lock.pitch>=static_cast<int>(side*4);
        if (valid) for (U32 y=0;y<side;++y) {
            auto* row=lock.bits+lock.pitch*y;
            if (data) copyBytes(row,data+y*side*4,side*4);
            else compassRow(row,side,y);
        }
        if (method<Unlock>(tex,20)(tex,level)<0 || !valid) { release(tex); return nullptr; }
        if (data) data+=side*side*4;
    }
    return tex;
}
inline bool prepare() {
    auto& c=cache();
    auto* dev=*reinterpret_cast<void**>(0x21cd928);
    auto* white=*reinterpret_cast<const Byte**>(0x21d2c34);
    if (!dev || !white || white[0x4e]!=1) return false;
    auto* table=field<const Byte*>(white,0x58);
    auto* image=table ? field<const Byte*>(table,8) : nullptr;
    if (!image || !field<void*>(image,0)) return false;
    if (c.device!=dev || c.white!=white || c.source!=image) {
        for (auto& tile:c.tiles) {
            release(tile.texture);
            tile.texture=nullptr;
            tile.failed=0;
        }
        release(c.compass.texture);
        c.compass.texture=nullptr;
        c.compass.failed=0;
        c.device=dev;
        c.white=white;
        c.source=image;
        return true;
    }
    return false;
}
inline Byte* material(U32 id) {
    if (id>=tileCount && id!=compassId) return nullptr;
    prepare();
    auto& c=cache();
    if (!c.device || c.device!=*reinterpret_cast<void**>(0x21cd928) ||
        c.white!=*reinterpret_cast<const Byte**>(0x21d2c34)) return nullptr;
    auto& t=id==compassId ? c.compass : c.tiles[id];
    if (t.failed) return nullptr;
    if (!t.texture) {
        t.texture=upload(c.device,id);
        if (!t.texture) { t.failed=1; return nullptr; }
        copyBytes(t.material,c.white,sizeof(t.material));
        copyBytes(t.table,field<const Byte*>(c.white,0x58),sizeof(t.table));
        copyBytes(t.image,c.source,sizeof(t.image));
        field<Byte*>(t.material,0x58)=t.table;
        field<Byte*>(t.table,8)=t.image;
        t.table[6]=0x12; // linear filtering with mip levels
        field<void*>(t.image,0)=t.texture;
        field<U32>(t.image,12)=field<U32>(t.image,16)=id<fullSize ? 87040 : 21504;
        field<U32>(t.image,20)=id<fullSize ? 0x00800080 : 0x00400040;
    }
    return t.material;
}
}
