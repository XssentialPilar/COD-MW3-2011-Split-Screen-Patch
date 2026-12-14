#pragma once

// IW5 stores one account in several opaque, encrypted files. Publish a whole
// generation with one rename. A locked file is an error, distinct from absence.
namespace split_profiles {
using U = unsigned;
using B = unsigned char;
using H = void*;
constexpr unsigned groups = 8;
struct Paths { char file[groups][128]; };
enum class Result { ok, absent, failed };
inline H badHandle() { return reinterpret_cast<H>(-1); }

// Game imports are checked at build time. The Win32 regression executable
// supplies the same API calls from its own import table.
template<class F> F imported(U address) {
#ifdef PROFILE_STORE_TEST
    extern void* testImport(U);
    return reinterpret_cast<F>(testImport(address));
#else
    return *reinterpret_cast<F*>(address);
#endif
}
using Open = H (__stdcall*)(const char*,U,U,H,U,U,H);
using Transfer = int (__stdcall*)(H,void*,U,U*,H);
using HandleOp = int (__stdcall*)(H);
using Delete = int (__stdcall*)(const char*);
using Error = U (__stdcall*)();
using Module = H (__stdcall*)(const wchar_t*);
using Symbol = H (__stdcall*)(H,const char*);
using Replace = int (__stdcall*)(const char*,const char*,U);
inline Result error() {
    const U code = imported<Error>(0x7E21C0)();
    return code == 2 || code == 3 ? Result::absent : Result::failed;
}
inline bool name(char (&out)[160], const char* path, const char* suffix) {
    U n = 0;
    const char* parts[2]={path,suffix};
    for (auto part : parts) {
        while (*part) {
            if (n == sizeof(out)-1) return false;
            out[n++] = *part++;
        }
    }
    out[n] = 0;
    return true;
}
struct File {
    H h;
    explicit File(const char* path, bool write = false) : h(imported<Open>(0x7E21D0)(
        path,write ? 0x40000000u : 0x80000000u,write ? 0u : 1u,nullptr,write ? 2u : 3u,0x80,nullptr)) {}
    bool valid() const { return h && h != badHandle(); }
    bool close() {
        if (!valid()) return true;
        H old=h; h=nullptr;
        return imported<HandleOp>(0x7E21F4)(old) != 0;
    }
    ~File() { close(); }
    File(const File&) = delete;
    bool read(void* data,U len,U& n) {
        return imported<Transfer>(0x7E2308)(h,data,len,&n,nullptr) != 0;
    }
    bool write(const void* data,U len) {
        U n=0;
        return imported<Transfer>(0x7E2228)(h,const_cast<void*>(data),len,&n,nullptr) && n==len;
    }
};
inline bool removeFile(const char* p) {
    return imported<Delete>(0x7E230C)(p) || error()==Result::absent;
}
inline bool publish(File& f,const char* tmp,const char* target) {
    const auto module = imported<Module>(0x7E211C)(L"kernel32.dll");
    const auto replace = reinterpret_cast<Replace>(imported<Symbol>(0x7E228C)(module,"MoveFileExA"));
    return replace && imported<HandleOp>(0x7E20A8)(f.h) && f.close() && replace(tmp,target,9);
}
inline bool writeAtomic(const char* p,const void* data,U len) {
    char tmp[160];
    if (!name(tmp,p,".new")) return false;
    File out(tmp,true);
    if (!out.valid()) return false;
    const bool ok=out.write(data,len) && publish(out,tmp,p);
    if (!ok) { out.close(); removeFile(tmp); }
    return ok;
}
inline Result exact(const char* path,void* data,U length) {
    File in(path);
    if (!in.valid()) return error();
    U n=0; B extra;
    return in.read(data,length,n) && n==length && in.read(&extra,1,n) && n==0
        ? Result::ok : Result::failed;
}
inline U hash(const B* b,U n,U h=2166136261u) {
    while(n--) h=(h^*b++)*16777619u;
    return h;
}
struct Stamp { U bytes, digest; };
inline Result copy(const char* src,const char* dst,Stamp& stamp,const Stamp* expected=nullptr) {
    File in(src);
    if (!in.valid()) return error();
    char tmp[160];
    if (!name(tmp,dst,".new")) return Result::failed;
    File out(tmp,true);
    if (!out.valid()) return Result::failed;
    B buf[2048]; U n=0;
    stamp={0,2166136261u};
    bool ok;
    while ((ok=in.read(buf,sizeof(buf),n)) && n) {
        if (stamp.bytes > ~0u-n || !out.write(buf,n)) { ok=false; break; }
        stamp.bytes+=n; stamp.digest=hash(buf,n,stamp.digest);
    }
    ok=ok && stamp.bytes && (!expected || (stamp.bytes==expected->bytes && stamp.digest==expected->digest))
        && publish(out,tmp,dst);
    if (!ok) { out.close(); removeFile(tmp); }
    return ok ? Result::ok : Result::failed;
}

struct Manifest { U magic,bank,mask; Stamp files[groups]; U checksum; };
inline Result manifest(const char* path,Manifest& m) {
    auto r=exact(path,&m,sizeof(m));
    if(r!=Result::ok) return r;
    return m.magic==0x3153504du && m.bank<3 && m.mask<256 &&
        m.checksum==hash(reinterpret_cast<const B*>(&m),sizeof(m)-4) ? Result::ok : Result::failed;
}
inline bool slotPath(char (&out)[160], const char* path,U bank,U slot) {
    const char suffix[]={'.',char('a'+bank),char('0'+slot),0};
    return name(out,path,suffix);
}
inline bool matches(const char* path, const Stamp& expected) {
    File file(path);
    if (!file.valid()) return false;
    B buffer[2048];
    Stamp actual{0,2166136261u};
    U count;
    do {
        if (!file.read(buffer,sizeof(buffer),count) || count > expected.bytes-actual.bytes) return false;
        actual.bytes += count;
        actual.digest = hash(buffer,count,actual.digest);
    } while (count);
    return actual.bytes == expected.bytes && actual.digest == expected.digest;
}
inline Result generation(const char* index,const char* path,Manifest& m) {
    Result r = manifest(index,m);
    if (r != Result::ok) return r;
    char slot[160];
    for (U i=0;i<groups;++i) {
        if ((m.mask & (1u<<i)) && (!slotPath(slot,path,m.bank,i) || !matches(slot,m.files[i])))
            return Result::failed;
    }
    return Result::ok;
}
inline bool sameNativeFiles(const Paths& native,const Manifest& saved) {
    for (U i=0;i<groups;++i) {
        if (saved.mask & (1u<<i)) {
            if (!matches(native.file[i],saved.files[i])) return false;
        } else {
            File source(native.file[i]);
            if (source.valid() || error()!=Result::absent) return false;
        }
    }
    return true;
}
inline bool capture(const char* path,const Paths& native,bool allowEmpty=false) {
    char bak[160],slot[160];
    if (!name(bak,path,".bak")) return false;
    Manifest prev{},next{};
    const Result primary=generation(path,path,prev);
    const Result previous=primary==Result::ok ? primary : generation(bak,path,prev);
    if (previous!=Result::ok && (previous!=Result::absent || primary!=Result::absent)) return false;
    if (primary==Result::ok && (prev.mask || allowEmpty) && sameNativeFiles(native,prev)) return true;
    next.magic=0x3153504du;
    // A failed capture must leave both published manifests readable. Older
    // profiles contain banks A and B; use C as a possible staging bank.
    Manifest backup{};
    const bool hasBackup = manifest(bak,backup)==Result::ok;
    while ((previous==Result::ok && next.bank==prev.bank) ||
           (hasBackup && next.bank==backup.bank)) ++next.bank;
    for (U i=0;i<groups;++i) {
        if (!slotPath(slot,path,next.bank,i)) return false;
        const Result r=copy(native.file[i],slot,next.files[i]);
        if (r==Result::failed) return false;
        if (r==Result::ok) next.mask|=1u<<i;
    }
    if ((!next.mask && !allowEmpty) || (prev.mask & ~next.mask)) return false;
    if (previous==Result::ok && !writeAtomic(bak,&prev,sizeof(prev))) return false;
    next.checksum=hash(reinterpret_cast<const B*>(&next),sizeof(next)-4);
    return writeAtomic(path,&next,sizeof(next));
}
inline bool restoreBank(const char* path,const Manifest& m,const Paths& native) {
    // Probe replacement permission on *every* existing destination before
    // changing the first file. MoveFileEx needs the handles closed again.
    // The switch journal covers races after this preflight.
    U pending=0;
    for (U i=0;i<groups;++i) {
        if ((m.mask & (1u<<i)) && matches(native.file[i],m.files[i])) continue;
        H h=imported<Open>(0x7E21D0)(native.file[i],0x10000u,7u,nullptr,3u,0x80u,nullptr);
        if (h && h!=badHandle()) {
            if (!imported<HandleOp>(0x7E21F4)(h)) return false;
        } else if (error()!=Result::absent) return false;
        else if (!(m.mask & (1u<<i))) continue;
        pending |= 1u<<i;
    }
    char slot[160]; Stamp actual;
    for (U i=0;i<groups;++i) {
        if (!(pending & (1u<<i))) continue;
        if (m.mask & (1u<<i)) {
            if (!slotPath(slot,path,m.bank,i) ||
                copy(slot,native.file[i],actual,&m.files[i])!=Result::ok) return false;
        } else if (!removeFile(native.file[i])) return false;
    }
    return true;
}
inline Result restore(const char* path,const Paths& native,bool* empty=nullptr) {
    Manifest m{}; char bak[160];
    const Result first=generation(path,path,m);
    if (first==Result::ok) {
        if (empty) *empty = m.mask == 0;
        return restoreBank(path,m,native) ? Result::ok : Result::failed;
    }
    if (!name(bak,path,".bak")) return Result::failed;
    const Result second=generation(bak,path,m);
    if (second==Result::ok) {
        if (empty) *empty = m.mask == 0;
        return restoreBank(path,m,native) ? Result::ok : Result::failed;
    }
    return first==Result::absent && second==Result::absent ? Result::absent : Result::failed;
}

inline bool erase(const char* path) {
    char file[160];
    if (!name(file,path,".bak") || !removeFile(file) || !removeFile(path)) return false;
    bool complete=true;
    for (U bank=0;bank<3;++bank) {
        for (U i=0;i<groups;++i) {
            if (!slotPath(file,path,bank,i) || !removeFile(file)) complete=false;
        }
    }
    return complete;
}
} // namespace split_profiles
