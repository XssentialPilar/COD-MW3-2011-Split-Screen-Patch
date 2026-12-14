#pragma once
// Names belong to J2's local character, never to the platform account.
// IDs survive profile reordering. No string from the editor becomes a path.
namespace identity {
constexpr char alphabet[]="ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_ ";
struct Character { U32 id,body; char name[16]; };
struct Book {
    U32 version,hi,lo,last;
    Character rows[MAX_PROFILES];
    U32 checksum;
};
struct Panel {
    Byte *soldier,*editor,*accept;
    Book book;
    Character draft,temporary;
    U32 locked,letter,prevPad,inputBody;
    Byte down[128];
    char path[120],bodyText[48],aliasText[48],input[16],caption[64],hint[64],saveHint[64];
};
static_assert(sizeof(Panel)<0x800);
inline Panel& panel() { return *reinterpret_cast<Panel*>(SPLIT_PERSONAL+0x100); }
U32 hash(const Book& book) {
    return split_profiles::hash(reinterpret_cast<const Byte*>(&book),sizeof(book)-4);
}
bool valid(const Character& row) {
    if (row.body>1 || row.name[15]) return false;
    for (char c:row.name) {
        if (!c) return true;
        bool ok=c>='a' && c<='z';
        for (char a:alphabet) if (a==c) ok=true;
        if (!ok) return false;
    }
    return false;
}
U32 index(const MenuStorage& s,U32 id) {
    if (id && s.profLoaded) for (U32 i=0;i<s.profDb.count;i++)
        if (s.profDb.entries[i].id==id) return i+1;
    return 0;
}
Character lookup(U32 id) {
    if (!id) return panel().temporary;
    for (const auto& row:panel().book.rows) if (row.id==id) return row;
    return {id,0,{}};
}
void join(MenuStorage& s) {
    auto& p=panel();
    loadProfileDb(s);
    U32 hi,lo;
    getCurrentXuid(hi,lo);
    appendText(appendHex64(appendText(p.path,"players2\\mw3ss_profiles\\local_"),hi,lo),".j2ui");
    p.locked=(!hi && !lo) || !s.profLoaded;
    Book b{};
    auto result=p.locked ? FileResult::failed : split_profiles::exact(p.path,&b,sizeof(b));
    if (result==FileResult::ok) {
        if (b.version!=1 || b.hi!=hi || b.lo!=lo || hash(b)!=b.checksum) p.locked=1;
        for (const auto& r:b.rows) if (!valid(r)) p.locked=1;
    } else if (result==FileResult::failed) p.locked=1;
    if (p.locked || result!=FileResult::ok) {
        b={}; b.version=1; b.hi=hi; b.lo=lo;
        if (s.profLoaded) {
            b.last=s.profDb.activeId;
            for (U32 i=0;i<s.profDb.count;++i)
                if (s.profDb.entries[i].id!=b.last) { b.last=s.profDb.entries[i].id; break; }
        }
    }
    p.book=b;
    p.temporary={};
    s.guestId=index(s,b.last) ? b.last : 0;
    p.draft=lookup(s.guestId);
}
bool commit(MenuStorage& s) {
    auto& p=panel();
    if ((p.draft.id && !index(s,p.draft.id)) || !valid(p.draft)) return false;
    Book b=p.book;
    if (p.draft.id) {
        Character* slot=nullptr;
        for (auto& row:b.rows) {
            if (row.id==p.draft.id) { slot=&row; break; }
            if (!index(s,row.id)) slot=&row;
        }
        if (!slot) return false;
        *slot=p.draft;
    }
    b.last=p.draft.id;
    b.checksum=hash(b);
    if (!p.locked && !split_profiles::writeAtomic(p.path,&b,sizeof(b))) return false;
    p.book=b;
    if (!b.last) p.temporary=p.draft;
    s.guestId=b.last;
    return true;
}
void labels(MenuStorage& s) {
    auto& p=panel();
    const auto choice=index(s,p.draft.id);
    const char* name=choice ? s.profDb.entries[choice-1].name : tr("GUEST 2");
    appendText(appendText(s.guestChoiceText,p.locked ? tr("Use once - ") : tr("Use profile - ")),name);
    appendText(appendText(p.aliasText,tr("Name and soldier - ")),p.draft.name[0] ? p.draft.name : name);
    appendText(p.saveHint,!choice ? tr("Guest progress is temporary") :
        p.locked ? tr("Name and soldier for this session only") : tr("P2 saves progress separately"));
    auto** items=field<Byte**>(s.guestSelect,menuItems);
    for (U32 i=11;i<16;i+=2) field<Rect>(items[i],0xa4)={};
    field<Rect>(items[16],0xa4)={};
}
void choose(MenuStorage& s,bool next) {
    if (next && s.profLoaded) {
        s.guestChoice=(s.guestChoice+1)%(s.profDb.count+1);
        panel().draft=lookup(s.guestChoice ? s.profDb.entries[s.guestChoice-1].id : 0);
    } else {
        s.guestChoice=index(s,s.guestId);
        panel().draft=lookup(s.guestId);
    }
    labels(s);
}
void caption() {
    auto& p=panel();
    appendText(appendText(p.caption,tr("Accept - ")),*p.input ? p.input : tr("Profile name"));
    appendText(p.bodyText,p.inputBody ? tr("Soldier - Delta Bravo") : tr("Soldier - Delta Alpha"));
    char symbol[]={alphabet[p.letter],0};
    if (reinterpret_cast<const MenuStorage*>(MENU_DATA_ADDRESS)->joinedPad==5)
        appendText(p.hint,tr("A-Z  0-9   Backspace to delete"));
    else {
        const auto slot=reinterpret_cast<const MenuStorage*>(MENU_DATA_ADDRESS)->joinedPad;
        const auto family=pad_icons::family(pad_icons::mask(slot));
        appendText(appendText(appendText(p.hint,"< "),symbol),family>=pad_icons::ds3 ?
            tr(" >   Square add   Triangle delete") : tr(" >   X add   Y delete"));
    }
    auto** items=field<Byte**>(p.editor,menuItems);
    field<Rect>(items[11],0xa4)={};
    field<Rect>(items[13],0xa4)={};
    field<Rect>(items[14],0xa4)={};
}
void edit(MenuStorage& s,bool start) {
    auto& p=panel();
    if (start) {
        appendText(p.input,p.draft.name);
        p.inputBody=p.draft.body;
        p.prevPad=~0u;
        p.letter=0;
        for (auto& k:p.down) k=1;
        caption();
        return;
    }
    if (!s.getKeyState || !menuHasFocus(s)) return;
    U32 n=0;
    while (n<15 && p.input[n]) ++n;
    const auto buttons=local_menu::personal().editingButtons;
    const U32 press=buttons&~p.prevPad;
    p.prevPad=buttons;
    bool changed=press!=0;
    constexpr U32 count=sizeof(alphabet)-1;
    if (press&4) p.letter=(p.letter+count-1)%count;
    if (press&8) p.letter=(p.letter+1)%count;
    if ((press&0x8000) && n) p.input[--n]=0;
    if ((press&0x4000) && n<15 && (n || alphabet[p.letter]!=' ')) p.input[n++]=alphabet[p.letter];
    auto edge=[&](U32 key) {
        const bool held=s.getKeyState(key)<0;
        const bool fresh=held && !p.down[key];
        p.down[key]=held;
        return fresh;
    };
    if (edge(8) && n) { p.input[--n]=0; changed=true; }
    for (U32 key=32;key<='Z';key++) {
        if (!(key==32 || (key>='0' && key<='9') || key>='A')) continue;
        if (!edge(key) || n>=15 || (!n && key==32)) continue;
        const bool lower=key>='A' && s.getKeyState(16)<0;
        p.input[n++]=char(lower ? key+32 : key);
        changed=true;
    }
    p.input[n]=0;
    if (changed) caption();
}
}
