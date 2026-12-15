#pragma once

// Only strings owned by the mod belong here. The UI holds onto token pointers
// across menu opens, so update text in place rather than rebinding a live tree.
#include "split_caption_rules.hpp"
namespace languages {
constexpr const char* catalog[][unknown]={
#include <menu_strings.inc>
};
constexpr U32 count=sizeof(catalog)/sizeof(catalog[0]);
constexpr Byte limits[]={
#include <menu_limits.inc>
};
static_assert(sizeof(limits)==count);
struct Key {
    U32 index;
    consteval Key(const char* key):index(0) {
        while (index<count && __builtin_strcmp(key,catalog[index][0])) ++index;
        if (index==count) __builtin_trap(); // no silent fallback for missing translations
    }
};
enum Channel : U32 { interfaceText=1, captions=2, voices=4 };
struct Record { U32 hash,key,source,translation; };
struct Cue {
    const Record* row;
    const Cue* next;
};
struct CueIndex { const Cue* buckets[1024]; };
struct Index {
    U32 magic,base,other,flags,rows,bytes,payload,digest;
    U32 banks[16];
};
struct State {
    bool ready,loaded,locked,temporary;
    Locale game,active;
    U32 available,selected;
    Locale choice[5]; // indexed by Channel
    Byte enabled[unknown];
    const Index* pack[unknown];
    const char** pointers[unknown];
    CueIndex* cues[unknown];
    char labels[count][64];
};
static_assert(sizeof(State)<=0x2000);
inline State& state() {
    return *reinterpret_cast<State*>(MENU_DATA_ADDRESS+SPLIT_ARMORY_OFFSET+0x217000);
}
// Extra tables are allocated only when present. Keep their addresses stable
// for native LocalizeEntry references cached by the UI across language changes.
void* allocate(U32 bytes) {
    using namespace split_profiles;
    using Alloc=void*(__stdcall*)(void*,U32,U32,U32);
    auto kernel=imported<split_profiles::Module>(0x7E211C)(L"kernel32.dll");
    auto fn=reinterpret_cast<Alloc>(imported<Symbol>(0x7E228C)(kernel,"VirtualAlloc"));
    return fn ? fn(nullptr,bytes,0x3000,4) : nullptr;
}
void discard(void* buffer) {
    using namespace split_profiles;
    using Free=int(__stdcall*)(void*,U32,U32);
    auto kernel=imported<split_profiles::Module>(0x7E211C)(L"kernel32.dll");
    auto fn=reinterpret_cast<Free>(imported<Symbol>(0x7E228C)(kernel,"VirtualFree"));
    if (fn) fn(buffer,0,0x8000);
}
constexpr const char* files[]={"mw3ss_english.bin","mw3ss_spanish.bin","mw3ss_russian.bin",
    "mw3ss_french.bin","mw3ss_german.bin","mw3ss_italian.bin","mw3ss_british.bin",
    "mw3ss_polish.bin","mw3ss_czech.bin","mw3ss_chinese.bin","mw3ss_taiwanese.bin",
    "mw3ss_japanese.bin","mw3ss_korean.bin","mw3ss_thai.bin"};
constexpr U32 engineIds[]={0,4,6,1,2,3,5,7,14,11,9,10,8,12};
static_assert(sizeof(files)/sizeof(*files)==unknown && sizeof(engineIds)/4==unknown);
constexpr U32 optionalText=8,extended=16;
bool fontAvailable(U32 digest);
constexpr char path[]="players2\\mw3ss_profiles\\languages.cfg";
Locale native() {
    auto* dvar=api<const Byte*>(0x1BF6938);
    if (!dvar || !textEquals(field<const char*>(dvar,0),"loc_language")) return unknown;
    for (U32 i=0;i<unknown;i++) if (field<U32>(dvar,12)==engineIds[i]) return Locale(i);
    return unknown;
}
inline const Record* records(const Index& ix) { return reinterpret_cast<const Record*>(&ix+1); }
inline const char* strings(const Index& ix) {
    return reinterpret_cast<const char*>(records(ix)+ix.rows);
}
bool verified(const Index& ix,U32 size,Locale game) {
    if (size<sizeof(Index) || ix.magic!=0x324c574d || ix.base!=game ||
        ix.other>=unknown || ix.other==ix.base || !(ix.flags&7) || ix.flags>31 || ix.rows>50000 ||
        ((ix.flags&optionalText) ? ((ix.flags&voices) || ix.other<=spanish) :
            ((ix.flags&extended) || ix.other>spanish || ix.base>spanish)) ||
        ix.payload!=size-32 || ix.rows>(size-sizeof(Index))/sizeof(Record) ||
        ix.bytes!=size-sizeof(Index)-sizeof(Record)*ix.rows ||
        ix.digest!=split_profiles::hash(reinterpret_cast<const Byte*>(ix.banks),ix.payload)) return false;
    auto* pool=strings(ix);
    U32 last=0,ui=0,subs=0;
    bool seen[count]={};
    for (U32 i=0;i<ix.rows;i++) {
        auto& row=records(ix)[i];
        auto valid=[&](U32 offset,U32 limit) {
            if (offset>=ix.bytes || !pool[offset] || (offset && pool[offset-1])) return false;
            for (U32 n=0;n<limit && offset+n<ix.bytes;n++) if (!pool[offset+n]) return true;
            return false;
        };
        if (row.hash<last || !valid(row.key,128) || !valid(row.source,4096) ||
            !valid(row.translation,4096)) return false;
        const auto* key=pool+row.key;
        U32 n=0;
        while (key[n]) ++n;
        if (row.hash!=split_profiles::hash(reinterpret_cast<const Byte*>(key),n)) return false;
        if (textEquals(key,"MW3SS_LABEL")) {
            U32 j=0;
            while (j<count && !textEquals(catalog[j][english],pool+row.source)) ++j;
            if (!(ix.flags&extended) || j==count || seen[j] || !valid(row.translation,limits[j]+1)) return false;
            seen[j]=true;
        } else if (startsWith(key,"SUBTITLE_") || startsWith(key,"VIDSUBTITLES_")) ++subs;
        else ++ui;
        last=row.hash;
    }
    if (((ix.flags&interfaceText) && ui<(ix.other==british ? 1u : 3000u)) ||
            ((ix.flags&captions) && subs<(ix.other==british ? 1u : 2500u))) return false;
    return ix.rows || (ix.flags&voices);
}
bool mounted(const Index& ix) {
    U32 need=0;
    for (U32 i=0;i<16;i++) if (ix.banks[i]) need|=1u<<i;
    if (!need) return false;
    auto* node=api<const Byte*>(0x1c2fe78);
    for (U32 i=0;node && i<256;i++,node=field<const Byte*>(node,0)) {
        auto* pack=field<const Byte*>(node,4);
        if (!pack || !field<U32>(node,12) || field<U32>(node,24)!=(ix.other==english ? 0u : 4u)) continue;
        auto* name=reinterpret_cast<const char*>(pack+0x100);
        if (!startsWith(name,ix.other==english ? "localized_english_iw" : "localized_spanish_iw")) continue;
        name+=20;
        if ((name[0]!='0' && name[0]!='1') || name[1]<'0' || name[1]>'9' || name[2]) continue;
        U32 slot=(name[0]-'0')*10+name[1]-'0';
        if (slot<16 && ix.banks[slot]==field<U32>(pack,0x308)) need&=~(1u<<slot);
    }
    return !need;
}
const char* const* lookup(Locale locale,const char* key,const char* original) {
    if (locale>=unknown || !state().pack[locale]) return nullptr;
    const auto& ix=*state().pack[locale];
    U32 n=0;
    while (n<128 && key[n]) ++n;
    const U32 hash=split_profiles::hash(reinterpret_cast<const Byte*>(key),n);
    auto* rows=records(ix);
    auto* pool=strings(ix);
    U32 lo=0,hi=ix.rows;
    while (lo<hi) {
        U32 mid=(lo+hi)/2;
        if (rows[mid].hash<hash) lo=mid+1;
        else hi=mid;
    }
    for (;lo<ix.rows && rows[lo].hash==hash;lo++) {
        const auto& r=rows[lo];
        if (textEquals(key,pool+r.key) && textEquals(original,pool+r.source))
            return state().pointers[locale]+lo;
    }
    return nullptr;
}
void load(Locale locale) {
    auto& s=state();
    split_profiles::File file(files[locale]);
    if (!file.valid()) return;
    U32 size=0,extra=0;
    Byte end;
    auto* ix=reinterpret_cast<Index*>(MENU_DATA_ADDRESS+SPLIT_ARMORY_OFFSET+0x230000);
    if (!file.read(ix,0x200000,size) || !file.read(&end,1,extra) || extra ||
        !verified(*ix,size,s.game) || ix->other!=locale) return;
    U32 channels=ix->flags&7;
    if ((channels&voices) && !mounted(*ix)) channels&=~voices;
    if (!channels || ((ix->flags&extended) && !fontAvailable(ix->banks[0]))) return;
    const U32 length=(size+3)&~3u;
    const bool subtitles=(channels&captions)!=0;
    const U32 storage=length+ix->rows*sizeof(const char*);
    auto* data=static_cast<Byte*>(allocate(storage+(subtitles ? sizeof(CueIndex)+ix->rows*sizeof(Cue) : 0)));
    if (!data) return;
    memcpy(data,ix,size);
    ix=reinterpret_cast<Index*>(data);
    auto** translated=reinterpret_cast<const char**>(data+length);
    // Some SP video tracks supply a pre-resolved string instead of a
    // LocalizeEntry. Index entire original cues before native line wrapping.
    auto* cues=subtitles ? reinterpret_cast<CueIndex*>(data+storage) : nullptr;
    auto* pool=strings(*ix);
    for (U32 i=0;i<ix->rows;i++) {
        auto& row=records(*ix)[i];
        translated[i]=pool+row.translation;
        if (!cues || (!startsWith(pool+row.key,"VIDSUBTITLES_") &&
                      !startsWith(pool+row.key,"SUBTITLE_"))) continue;
        U32 n=0;
        auto* raw=reinterpret_cast<const Byte*>(pool+row.source);
        while (raw[n]) ++n;
        auto& head=cues->buckets[split_profiles::hash(raw,n)&1023];
        auto* cue=reinterpret_cast<Cue*>(cues+1)+i;
        *cue={&row,head};
        head=cue;
    }
    s.cues[locale]=cues;
    s.pointers[locale]=translated;
    s.pack[locale]=ix;
    s.enabled[locale]=Byte(channels);
    s.available|=channels;
}

// LocalizeEntry pointers can outlive the draw (and even a language change).
// Intern formatted cues by their full source, language and key. Never use
// a rotating scratch string or alter the bytes used to recognize a movie.
struct FormattedCue {
    const char* text;
    const char* key;
    const char* source;
    FormattedCue* next;
    Locale lang;
};
struct CaptionCache {
    FormattedCue* buckets[2048];
    Byte* cursor;
    U32 left,blocks,busy;
};
const char* const* formatCue(const char* text,const char* key,Locale loc) {
    if (!text || !*text || !key || loc>=unknown) return nullptr;
    U32 n=0,k=0;
    while (n<subtitle::capacity && text[n]) ++n;
    while (k<128 && key[k]) ++k;
    if (n==subtitle::capacity || k==128) return nullptr;
    auto& c=*reinterpret_cast<CaptionCache*>(MENU_DATA_ADDRESS+SPLIT_ARMORY_OFFSET+0x431000);
    if (__atomic_exchange_n(&c.busy,1u,__ATOMIC_ACQUIRE)) return nullptr;
    struct Unlock {
        U32* busy;
        ~Unlock() { __atomic_store_n(busy,0u,__ATOMIC_RELEASE); }
    } unlock{&c.busy};
    auto& head=c.buckets[split_profiles::hash(reinterpret_cast<const Byte*>(text),n,2166136261u+loc)&2047];
    for (auto* e=head;e;e=e->next)
        if (e->lang==loc && textEquals(e->source,text) && textEquals(e->key,key)) return &e->text;
    char result[subtitle::capacity];
    if (!subtitle::format(text,loc,result) || textEquals(result,text)) return nullptr;
    U32 len=0;
    while (result[len]) ++len;
    const auto bytes=(sizeof(FormattedCue)+n+k+len+6u)&~3u;
    if (bytes>c.left) {
        if (c.blocks>=256) return nullptr;
        auto* block=static_cast<Byte*>(allocate(65536));
        if (!block) return nullptr;
        c.cursor=block;
        c.left=65536;
        ++c.blocks;
    }
    auto* entry=reinterpret_cast<FormattedCue*>(c.cursor);
    c.cursor+=bytes;
    c.left-=bytes;
    auto* copy=reinterpret_cast<char*>(entry+1);
    auto* name=copy+n+1;
    auto* value=name+k+1;
    memcpy(copy,text,n+1);
    memcpy(name,key,k+1);
    memcpy(value,result,len+1);
    *entry={value,name,copy,head,loc};
    head=entry;
    return &entry->text;
}

inline const char* cachedTranslation(const char* text) {
    auto& s=state();
    if (!text || !*text || !(s.selected&captions)) return text;
    const auto locale=s.choice[captions];
    auto* index=s.cues[locale];
    if (!index) return text;
    U32 n=0;
    while (n<4096 && text[n]) ++n;
    if (n==4096) return text;
    const U32 bucket=split_profiles::hash(reinterpret_cast<const Byte*>(text),n)&1023;
    auto* pool=strings(*s.pack[locale]);
    const char* result=nullptr;
    for (auto* node=index->buckets[bucket];node;node=node->next) {
        if (!textEquals(text,pool+node->row->source)) continue;
        const char* candidate=pool+node->row->translation;
        if (result && !textEquals(result,candidate)) return text;
        result=candidate;
    }
    return result ? result : text;
}

extern "C" const char* split_cached_caption(const char* text) {
    if (!text || !*text || !state().loaded) return text;
    const auto* result=cachedTranslation(text);
    // An unmatched line may already have been localized by key or may be
    // a fallback in the base language. Do not reinterpret its encoding.
    if (result==text && ((state().selected&captions) || !subtitle::speaker(text))) return text;
    if (const auto* cue=formatCue(result,"",state().choice[captions])) return *cue;
    return result;
}

constexpr U32 selectors[]={interfaceText,captions,voices};
void refresh() {
    auto& s=state();
    const auto target=!s.loaded ? english : s.choice[interfaceText];
    s.selected=0;
    for (U32 channel:selectors) if (s.loaded && s.choice[channel]!=s.game) s.selected|=channel;
    if (s.ready && s.active==target) return;
    for (U32 i=0;i<count;i++) {
        const auto* v=catalog[i][target];
        if (s.pack[target] && (s.pack[target]->flags&extended)) {
            const auto* custom=lookup(target,"MW3SS_LABEL",catalog[i][english]);
            v=custom ? *custom : catalog[i][english];
        }
        appendText(s.labels[i],v);
    }
    s.active=target;
    s.ready=true;
}
void initialize() {
    auto& s=state();
    if (s.loaded) return;
    s.game=native();
    if (s.game==unknown) { refresh(); return; }
    // Some distributions report English irrespective of the actual text.
    // Read untranslated stock entries before any override is active.
    auto matches=[](const char* key,const char* value) {
        auto** entry=reinterpret_cast<const char**(*)(U32,const char*,U32)>(0x4ff000)(27,key,0);
        return entry && textEquals(*entry,value);
    };
    if (s.game==english || s.game==spanish) {
        if (matches("MENU_AUDIO","Sonido") && matches("MENU_CONTROLS","Controles")) s.game=spanish;
        else if (matches("MENU_AUDIO","Audio") && matches("MENU_CONTROLS","Controls")) s.game=english;
    }
    s.loaded=true;
    s.enabled[s.game]=7;
    for (U32 channel:selectors) s.choice[channel]=s.game;
    for (U32 i=0;i<unknown;i++) if (i!=s.game) load(Locale(i));
    if (s.available) {
        Byte prefs[4]={};
        auto result=split_profiles::exact(path,prefs,sizeof(prefs));
        if (result==split_profiles::Result::ok && prefs[1]==s.game && prefs[0]==1 &&
                prefs[2]<unknown && prefs[3]<8) {
            for (U32 c:selectors) if (prefs[3]&s.enabled[prefs[2]]&c) s.choice[c]=Locale(prefs[2]);
        } else if (result==split_profiles::Result::ok && prefs[1]==s.game && prefs[0]==2) {
            U32 values[]={prefs[2]&15u,U32(prefs[2])>>4u,static_cast<U32>(prefs[3])};
            for (U32 j=0;j<3;j++) if (values[j]<unknown && (s.enabled[values[j]]&selectors[j]))
                s.choice[selectors[j]]=Locale(values[j]);
        } else if (result!=split_profiles::Result::absent) s.locked=true;
    }
    refresh();
}

extern "C" const char* const* split_translate(U32 type,const char* key,U32 create) {
    auto* stock=reinterpret_cast<const char* const*(*)(U32,const char*,U32)>(0x4ff000)(type,key,create);
    if (!stock || !*stock || !key || (!state().loaded && !(state().selected&3))) return stock;
    if (stock[1]) key=stock[1];
    const U32 channel=startsWith(key,"SUBTITLE_") || startsWith(key,"VIDSUBTITLES_") ? captions : interfaceText;
    const auto target=state().choice[channel];
    const auto* match=(state().selected&channel) ? lookup(target,key,*stock) : nullptr;
    if (channel==captions && state().loaded) {
        const char* resolved=match ? *match : *stock;
        if (auto* cue=formatCue(resolved,key,match ? target : state().game)) return cue;
    }
    return match ? match : stock;
}
extern "C" U32 split_voice_language(const char* name) {
    const auto original=reinterpret_cast<U32(*)()>(0x539500)();
    if (!(state().selected&voices)) return original;
    auto prefix=[&](const char* start) {
        auto* p=name;
        while (*start) {
            char c=*p++;
            if (c=='\\') c='/';
            if (c>='A' && c<='Z') c+=32;
            if (c!=*start++) return false;
        }
        return true;
    };
    if (prefix("sound/voiceovers/") || prefix("sound/battlechatter/") ||
        prefix("sound/shg/levels/intro/prolog_flashback") ||
        prefix("sound/shg/levels/berlin/berl_granite_deaths_radio_doorkick.wav"))
        return engineIds[state().choice[voices]];
    return original;
}
}
inline const char* tr(languages::Key key) {
    return languages::state().labels[key.index];
}
