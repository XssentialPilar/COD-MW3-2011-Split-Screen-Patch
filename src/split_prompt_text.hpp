#pragma once
// PC menu shortcuts (PLATFORM_BACK_SHORTCUT etc.) bypass the key binding
// formatter. Work at final screen coordinates, only for the current owner.
// Never write to localized strings or a previous player's cached statement.
namespace prompt_text {
using pad_icons::tileCount;
struct Match { U32 start,end,id; bool right; };
inline Match find(const char* text,U32 n,bool sony) {
    constexpr const char* labels[]={"[A]","[B]","[X]","[Y]","[BACK]","[START]",
        "[LB]","[RB]","[LT]","[RT]","[LS]","[RS]","[D-PAD UP]","[D-PAD DOWN]",
        "[D-PAD LEFT]","[D-PAD RIGHT]","[LS UP]","[LS DOWN]","[LS LEFT]","[LS RIGHT]",
        "[RS UP]","[RS DOWN]","[RS LEFT]","[RS RIGHT]"};
    static_assert(sizeof(labels)/sizeof(labels[0])==pad_icons::actions);
    constexpr const char* ps[]={"[CROSS]","[CIRCLE]","[SQUARE]","[TRIANGLE]","[SELECT]","[OPTIONS]",
        "[L1]","[R1]","[L2]","[R2]","[L3]","[R3]","[SHARE]","[CREATE]"};
    if (startsWith(text,"Pulsa INTRO o haz CLIC ")) return {6,22,0,true};
    if (startsWith(text,"Press ENTER or CLICK ")) return {6,20,0,true};
    const bool friends=startsWith(text,"Amigos ") || startsWith(text,"Friends ");
    for (U32 i=0;i<n;++i) {
        if (text[i]=='[') {
            for (U32 k=0;k<pad_icons::actions+sizeof(ps)/sizeof(ps[0]);++k) {
                const bool alias=k>=pad_icons::actions;
                const U32 index=alias ? k-pad_icons::actions : k;
                const char* l=alias ? ps[index] : labels[index];
                U32 j=0;
                while (l[j] && i+j<n && l[j]==text[i+j]) ++j;
                if (!l[j]) return {i,i+j,alias && index>=12 ? 4u : index,false};
            }
            // Explicit PlayStation art in a local menu, e.g. a touch gesture.
            // Localized bindings above always use the current seat's family.
            if (sony && startsWith(text+i,"[PS:")) {
                const char* name=pad_icons::ps_names;
                for (U32 k=pad_icons::actions;k<tileCount;++k) {
                    U32 j=0;
                    while (name[j] && i+4+j<n && name[j]==text[i+4+j]) ++j;
                    if (!name[j] && i+4+j<n && text[i+4+j]==']') return {i,i+5+j,k,false};
                    while (*name) ++name;
                    ++name;
                }
            }
        }
        if (text[i]!='^' || i+2>=n || text[i+1]<'0' || text[i+1]>'9') continue;
        const char* name=text+i+2;
        const auto key=[&](const char* token)->bool {
            U32 j=0;
            while (token[j] && name[j]==token[j]) ++j;
            return !token[j] && (!name[j] || name[j]=='^' || name[j]==' ' || name[j]==':');
        };
        if (key("ESC") || key("Esc")) return {i,i+5,1,true};
        if (key("INTRO") || key("ENTER") || key("Enter")) return {i,i+7,0,true};
        if (friends && key("F")) return {i,i+3,3,true};
        if (key("G") && (startsWith(text,"Resumen de ") || startsWith(text,"Game Summary") ||
                startsWith(text,"Match Summary"))) return {i,i+3,4,true};
        if (key("F") || key("R")) return {i,i+3,2,false};
        if (key("Espacio") || key("ESPACIO")) return {i,i+9,0,false};
        if (key("Space") || key("SPACE")) return {i,i+7,0,false};
        if (key("F5")) return {i,i+4,12,false};
    }
    return {0,0,tileCount,false};
}

inline float pixel(float v) {return static_cast<float>(static_cast<int>(v+(v<0 ? -.5f : .5f)));}
struct Layout {
    struct Run { U32 start,id; float gap,side; Byte* mat; };
    Run runs[6];
    char buffer[384];
    U32 count,at;
    float middle;
    __attribute__((noinline)) bool measure(U32 target,const char* text,U32 maxChars,
                                           const Byte* font,float& x,float& y,float& sx,float& sy);
};
bool Layout::measure(U32 target,const char* text,U32 maxChars,const Byte* font,
                     float& x,float& y,float& sx,float& sy) {
    const bool hud=twoLocalClients() && armory::view() && !local_pause::state().seat && !armory::state().bound;
    if (hud || target==0x51b100 || target==0x446d40 || target==0x4e2370) {
        // A few HUD effects supply full-screen X and half-screen Y. Fit
        // the text to the row instead of inflating a second line over it.
        if (hud && sx>sy*1.12f && sx<=sy*2.5f) {
            const float old=sx;
            const float next=sx<sy*1.22f ? sx : sy*1.22f;
            const int units=reinterpret_cast<int(*)(const char*,int,const Byte*)>(
                0x444680)(text,int(maxChars),font);
            const float screen=field<float>(reinterpret_cast<const Byte*>(0xB4DC90),0x20);
            if (screen>0 && units>0) {
                const float center=x+old*units*.5f;
                const float anchor=center>screen*.64f ? 1.f : center<screen*.36f ? 0.f : .5f;
                x+=(old-next)*units*anchor;
            }
            y+=(next-sy)*field<U32>(font,4)*.4f;
            sx=sy=next;
        }
        x=pixel(x);
        y=pixel(y);
    }
    if (hud && (startsWith(text,"Mant") || startsWith(text,"Hold ")) &&
        (startsWith(text,"Mant\xe9n ") || startsWith(text,"Mant\xc3\xa9n ") || startsWith(text,"Hold ")))
        y=pixel(y-sy*field<U32>(font,4)*1.30f);
    const auto family=split_pad_family();
    if (!family) return false;
    const bool sony=family>=pad_icons::ds3;
    U32 n=0;
    while (n<384 && text[n] && text[n]!='\n' && text[n]!='\r') ++n;
    if (!n || n==384 || text[n] || (maxChars && maxChars<n)) return false;
    Match hit=find(text,n,sony);
    const bool reload=hit.id>=tileCount && hud && (textEquals(text,"Recargar") || textEquals(text,"RECARGAR") ||
        textEquals(text,"Reload") || textEquals(text,"RELOAD"));
    if (reload) hit={n,n,2,false};
    const auto* ctx=reinterpret_cast<const Byte*>(contextAddress);
    const auto depth=field<U32>(ctx,menuStackCount);
    const auto* menu=depth && depth<=16 ? field<const Byte*>(ctx,menuStack+(depth-1)*4) : nullptr;
    const bool exitHint=hit.id>=tileCount && !hud && menu &&
        (textEquals(text,"Salir") || textEquals(text,"Quit") || textEquals(text,"Exit")) &&
        textEquals(field<const char*>(menu,4),"main_selection");
    const bool continueHint=hit.id>=tileCount && !hud && menu &&
        (textEquals(text,"Continuar") || textEquals(text,"Continue")) &&
        (textEquals(field<const char*>(menu,4),"popup_summary_so") ||
         textEquals(field<const char*>(menu,4),"popup_summary_so_ss"));
    if (exitHint || continueHint) hit={n,n,exitHint ? 1u : 0u,true};
    if (hit.id>=tileCount) return false;
    const U32 height=field<U32>(font,4);
    if (height<4 || height>256) return false;
    const auto width=[&](const char* s) {
        return sx*reinterpret_cast<int(*)(const char*,int,const Byte*)>(0x444680)(s,0x7fffffff,font);
    };
    const float line=sy*height;
    // Measure the complete replacement before queuing anything so the
    // center stays put even in prompts with two or more bindings.
    const bool right=hit.right;
    copyBytes(reinterpret_cast<Byte*>(buffer),reinterpret_cast<const Byte*>(text),n+1);
    count=at=0;
    float total=0;
    while (hit.id<tileCount) {
        if (count==6) return false;
        const auto icon=hit.id<pad_icons::actions ? pad_icons::tile(family,hit.id) : hit.id;
        auto* mat=pad_icons::material(icon);
        if (!mat) return false;
        const bool hint=hud && (startsWith(text,"Pulsa ") || startsWith(text,"Press "));
        const float d=pixel(line*(hit.id>=12 && hit.id<16 ? 1.23f :
            hint ? 1.05f : hit.right ? 1.15f : 1.36f));
        const U32 end=at+hit.end;
        buffer[at+hit.start]=0;
        const float gap=width(buffer+at)+((reload || exitHint || continueHint) ? line*.18f : 0.f);
        runs[count++]={at,icon,gap,d,mat};
        total+=d+gap;
        at=end;
        hit=find(text+at,n-at,sony);
    }
    const float suffixWidth=width(buffer+at);
    if (!suffixWidth) buffer[at]=0;
    total+=suffixWidth;
    // Native binding columns are left anchored. Center every stand-alone
    // glyph on the same axis irrespective of the token's printable width.
    if (count==1 && !reload && runs[0].gap==0 && !suffixWidth) {
        runs[0].side=pixel(line*1.02f);
        x=pixel(x);
    } else x=pixel(x+(width(text)-total)*(right ? 1.f : .5f));
    y=pixel(y);
    // IW5 uses a baseline and two cap heights for hints and menus.
    middle=y-line*(height==24 ? .405f : .45f);
    return true;
}

template<class... Tail>
void submit(U32 target,const char* text,U32 maxChars,const Byte* font,float x,float y,
            float sx,float sy,float rotation,const float* color,Tail... tail) {
    const auto native=reinterpret_cast<void(*)(const char*,U32,const Byte*,float,float,float,float,
        float,const float*,Tail...)>(target);
    // The stock back hint can be cached before the first menu opens.
    if (languages::state().ready && (textEquals(text,"Volver ^2ESC^7") || textEquals(text,"Back ^2ESC^7")))
        text=tr("Back ^2ESC^7");
    const auto* originalFont=font;
    font=languages::forText(font,text);
    if (font!=originalFont && color && target==0x446d40 && rotation==0 && maxChars>=64) {
        if (const U32 length=languages::speakerPrefix(text)) {
            x+=languages::speakerRun(text,length,originalFont,x,y,sx,sy,color,3);
            text+=length;
        }
    }
    Layout layout;
    if (!text || !font || !color || rotation!=0 || sx<=0 || sy<=0 ||
        !layout.measure(target,text,maxChars,font,x,y,sx,sy))
        return native(text,maxChars,font,x,y,sx,sy,rotation,color,tail...);
    float white[4]={1,1,1,color[3]};
    using Pic=void(*)(float,float,float,float,float,float,float,float,const float*,Byte*);
    const auto* buffer=layout.buffer;
    for (U32 i=0;i<layout.count;++i) {
        const auto& r=layout.runs[i];
        if (r.gap>0 && buffer[r.start])
            native(buffer+r.start,maxChars,font,pixel(x),y,sx,sy,rotation,color,tail...);
        x+=r.gap;
        reinterpret_cast<Pic>(0x4343a0)(pixel(x),pixel(layout.middle-r.side*.5f),r.side,r.side,0,0,1,1,white,r.mat);
        ++pad_icons::cache().draws[r.id];
        x+=r.side;
    }
    if (buffer[layout.at])
        native(buffer+layout.at,maxChars,font,pixel(x),y,sx,sy,rotation,color,tail...);
}
}
extern "C" void split_prompt_fx(const char* text,U32 maxChars,const Byte* font,float x,float y,
    float sx,float sy,float rotation,const float* color,U32 style,U32 a,U32 b,U32 c,U32 d,U32 e,U32 f,U32 g) {
    prompt_text::submit(0x4e2370,text,maxChars,font,x,y,sx,sy,rotation,color,style,a,b,c,d,e,f,g);
}
extern "C" void split_prompt_plain(const char* text,U32 maxChars,const Byte* font,float x,float y,
    float sx,float sy,float rotation,const float* color,U32 style,U32 cursor,U32 cursorChar) {
    prompt_text::submit(0x446d40,text,maxChars,font,x,y,sx,sy,rotation,color,style,cursor,cursorChar);
}
extern "C" void split_prompt_ui(const char* text,U32 maxChars,const Byte* font,float x,float y,
    float sx,float sy,float rotation,const float* color,U32 style) {
    prompt_text::submit(0x51b100,text,maxChars,font,x,y,sx,sy,rotation,color,style);
}
extern "C" void split_prompt_cursor(const char* text,U32 maxChars,const Byte* font,float x,float y,
    float sx,float sy,float rotation,const float* color,U32 style,U32 cursor,U32 cursorChar) {
    prompt_text::submit(0x6824f0,text,maxChars,font,x,y,sx,sy,rotation,color,style,cursor,cursorChar);
}
