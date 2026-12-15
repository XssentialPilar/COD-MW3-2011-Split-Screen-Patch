#pragma once
// Optional private glyph page for translated text on a Western SP installation.
// Stock fonts and materials are immutable. Metrics use the calling font's height.
namespace languages {
struct Cell {
    signed char left,top;
    Byte advance,w,h,pad;
    U16 x,y;
};
static_assert(sizeof(Cell)==10);
struct Glyph {
    U16 code;
    signed char left,top;
    Byte advance,w,h,pad;
    float u,v,s,t;
};
static_assert(sizeof(Glyph)==24);
struct Typeface {
    const char* name;
    U32 height,size;
    Byte* material;
    Byte* glow;
    Glyph* glyphs;
};
struct Atlas {
    Cell* cells;
    U32 digest,extra;
    void* device;
    const Byte* source;
    pad_icons::Tile tile;
    Typeface fonts[24];
};
inline Atlas& atlas() {
    static_assert(sizeof(Atlas)<0x1000);
    return *reinterpret_cast<Atlas*>(MENU_DATA_ADDRESS+SPLIT_ARMORY_OFFSET+0x430000);
}
constexpr U32 pixels=4096*2048;
bool fontAvailable(U32 digest) {
    auto& a=atlas();
    if (a.cells) return digest==a.digest;
    split_profiles::File file("mw3ss_font.bin");
    U32 head[3],n=0,extra=0;
    if (!file.valid() || !file.read(head,12,n) || n!=12 || head[0]!=0x3154464d ||
        !head[1] || head[1]>5000 || !digest || head[2]!=digest) return false;
    U32 bytes=(96+head[1])*sizeof(Cell)+pixels;
    auto* data=static_cast<Cell*>(allocate(bytes));
    if (!data) return false;
    Byte end;
    bool valid=file.read(data,bytes,n) && bytes==n && file.read(&end,1,extra) && !extra &&
        split_profiles::hash(reinterpret_cast<const Byte*>(data),bytes)==digest;
    for (U32 i=0;valid && i<96+head[1];i++) {
        const auto& c=data[i];
        valid=c.x+c.w<=4096 && c.y+c.h<=2048 && c.w<=36 && c.h<=36 && c.advance<=64;
    }
    if (!valid) { discard(data); return false; }
    a.cells=data;
    a.extra=head[1];
    a.digest=digest;
    return true;
}
inline bool extendedActive() {
    const auto& s=state();
    return s.loaded && atlas().cells &&
           ((s.pack[s.choice[interfaceText]] && (s.pack[s.choice[interfaceText]]->flags&extended)) ||
            (s.pack[s.choice[captions]] && (s.pack[s.choice[captions]]->flags&extended)));
}
inline U32 codeFor(Byte hi,Byte lo) {
    if (hi<0x81 || lo<0x80 || !extendedActive()) return 0;
    U32 i=(hi-0x81)*128u+lo-128;
    // The game's message queue writes the high and low bytes back to a
    // string after wrapping. Both must remain non-ASCII and nonzero.
    return i<atlas().extra ? (U32(hi)<<8)|lo : 0;
}
extern "C" U32 split_read_pair(U32 hi,U32 lo,U32* length,U32 flags) {
    if (const U32 code=codeFor(Byte(hi),Byte(lo))) {
        *length=2;
        return code;
    }
    return reinterpret_cast<U32(*)(U32,U32,U32*,U32)>(0x5323c0)(hi,lo,length,flags);
}
inline bool texture() {
    using namespace pad_icons;
    auto& a=atlas();
    prepare();
    auto& c=cache();
    if (!a.cells || !c.device || !c.source || !c.white || c.device!=*reinterpret_cast<void**>(0x21cd928))
        return false;
    auto& t=a.tile;
    if (a.device==c.device && a.source==c.source && t.texture) return true;
    release(t.texture);
    t.texture=nullptr;
    a.device=c.device;
    a.source=c.source;
    using Create=int(__stdcall*)(void*,U32,U32,U32,U32,U32,U32,void**,void*);
    struct Locked { int pitch; U32* data; } lock;
    using Lock=int(__stdcall*)(void*,U32,Locked*,void*,U32);
    using Unlock=int(__stdcall*)(void*,U32);
    void* tex=nullptr;
    if (method<Create>(c.device,23)(c.device,4096,2048,1,0,21,1,&tex,nullptr)<0 || !tex) return false;
    if (method<Lock>(tex,19)(tex,0,&lock,nullptr,0)<0) { release(tex); return false; }
    auto* bytes=reinterpret_cast<Byte*>(a.cells+96+a.extra);
    const bool valid=lock.data && lock.pitch>=4096*4;
    if (valid) for (U32 y=0;y<2048;y++) {
        U32* dst=lock.data+y*(lock.pitch/4);
        for (U32 x=0;x<4096;x++) dst[x]=0xffffffu|(U32(*bytes++)<<24);
    }
    if (method<Unlock>(tex,20)(tex,0)<0 || !valid) { release(tex); return false; }
    t.texture=tex;
    copyBytes(t.material,c.white,sizeof(t.material));
    copyBytes(t.table,field<const Byte*>(c.white,0x58),sizeof(t.table));
    copyBytes(t.image,c.source,sizeof(t.image));
    field<Byte*>(t.material,0x58)=t.table;
    field<Byte*>(t.table,8)=t.image;
    t.table[6]=0x12;
    field<void*>(t.image,0)=tex;
    field<U32>(t.image,12)=field<U32>(t.image,16)=pixels*4;
    field<U32>(t.image,20)=0x08001000;
    return true;
}
const Typeface* pageFor(const Typeface* font) {
    auto& a=atlas();
    const U32 h=font->height;
    if (!a.cells || h<4 || h>96) return nullptr;
    for (auto& f:a.fonts) {
        if (f.height==h) return &f;
        if (f.height) continue;
        auto* g=static_cast<Glyph*>(allocate((96+a.extra)*sizeof(Glyph)));
        if (!g) return nullptr;
        auto scale=[&](int x){return (x*int(h)+(x<0 ? -16 : 16))/32;};
        for (U32 i=0;i<96+a.extra;i++) {
            const auto& b=a.cells[i];
            const U16 code=U16(i<96 ? i+32 : 0x8180+((i-96)>>7)*256+((i-96)&127));
            g[i]={code,static_cast<signed char>(scale(b.left)),
                  static_cast<signed char>(scale(b.top)),Byte(scale(b.advance)),Byte(scale(b.w)),
                  Byte(scale(b.h)),0,b.x/4096.f,b.y/2048.f,(b.x+b.w)/4096.f,(b.y+b.h)/2048.f};
        }
        f={"mw3ss_local",h,96+a.extra,a.tile.material,a.tile.material,g};
        return &f;
    }
    return nullptr;
}
extern "C" const Glyph* split_measure_glyph(const Typeface* font,U32 code) {
    if (code>=0x8180 && code<=0xffff && codeFor(Byte(code>>8),Byte(code)))
        if (auto* f=pageFor(font)) return &f->glyphs[96+((code>>8)-0x81)*128+(code&127)];
    return reinterpret_cast<const Glyph*(*)(const Typeface*,U32)>(0x47dfa0)(font,code);
}
inline const Byte* forText(const Byte* font,const char* text,bool draw=true,int limit=0x7fffffff) {
    if (!font || !text || !extendedActive()) return font;
    for (auto* p=reinterpret_cast<const Byte*>(text);limit>0 && *p;p++,--limit) {
        if (*p<0x81 || !codeFor(p[0],p[1])) continue;
        if (!draw || texture()) if (auto* page=pageFor(reinterpret_cast<const Typeface*>(font)))
            return reinterpret_cast<const Byte*>(page);
        break;
    }
    return font;
}
inline U32 speakerPrefix(const char* text);
// Measure ASCII, digits and spaces on the same page as the extended
// characters in a mixed run. Measurement must never initialize D3D.
extern "C" int split_string_width(const char* text,int limit,const Byte* font,U32 flags) {
    using Width=int(*)(const char*,int,const Byte*,U32);
    const auto width=reinterpret_cast<Width>(0x4e9350);
    const auto* page=forText(font,text,false,limit>0 ? limit : 0x7fffffff);
    if (page!=font && (limit<=0 || limit>=64)) {
        // The draw path retains the original material for an ASCII speaker.
        // Use its actual advance and apply it to the first line only.
        if (const U32 prefix=speakerPrefix(text)) {
            U32 end=prefix;
            while (end<subtitle::capacity && text[end] && text[end]!='\n' && text[end]!='\r') ++end;
            if (end<subtitle::capacity && (!text[end] || limit<=0 || limit>=0x7fffffff)) {
                char line[subtitle::capacity];
                memcpy(line,text+prefix,end-prefix);
                line[end-prefix]=0;
                const auto visible=int(prefix)-2; // skip the initial color
                const int first=width(text,visible,font,flags)+
                    width(line,limit<=0 ? limit : limit-visible,page,flags);
                const int other=text[end] ? width(text+end+1,limit,page,flags) : 0;
                return first>other ? first : other;
            }
        }
    }
    return width(text,limit,page,flags);
}

// Keep colored speaker names on the native glow material. Only an ASCII
// prefix ending in the game's reset token can be drawn independently.
inline U32 speakerPrefix(const char* text) {
    if (text[0]!='^' || text[1]<'1' || text[1]>'6') return 0;
    for (U32 i=2;i<63 && text[i] && Byte(text[i])<128;i++)
        if (text[i]=='^') return text[i+1]=='7' && text[i-1]==' ' ? i : 0;
    return 0;
}
inline float speakerRun(const char* text,U32 length,const Byte* font,float x,float y,
                        float sx,float sy,const float* color,U32 style) {
    char name[64];
    memcpy(name,text,length);
    name[length]=0;
    using Draw=void(*)(const char*,U32,const Byte*,float,float,float,float,float,const float*,U32,U32,U32);
    reinterpret_cast<Draw>(0x446d40)(name,0x7fffffff,font,x,y+field<U32>(font,4)*sy*.13f,
                                    sx,sy,0,color,style,0,0);
    return sx*reinterpret_cast<int(*)(const char*,int,const Byte*)>(0x444680)(name,0x7fffffff,font);
}
// Live dialogue uses the console's circular message buffer instead of the
// UI text callbacks. Only the completed command has a contiguous string.
extern "C" void split_message_font(Byte* command) {
    auto* text=reinterpret_cast<char*>(command+0x50);
    auto& font=field<const Byte*>(command,0x10);
    const auto* original=font;
    font=forText(font,text);
    if (font==original) return;
    if (const U32 length=speakerPrefix(text)) {
        auto& x=field<float>(command,4);
        const float rgba[]={1,1,1,command[0x1f]/255.f};
        x+=speakerRun(text,length,original,x,field<float>(command,8),field<float>(command,0x14),
                      field<float>(command,0x18),rgba,3);
        for (U32 i=0;;++i) if (!(text[i]=text[i+length])) break;
    }
}
}
