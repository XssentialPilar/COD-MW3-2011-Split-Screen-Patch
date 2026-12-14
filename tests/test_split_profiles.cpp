// Run in a fresh temporary working directory. Exercises the same Win32 file
// operations used by the game's freestanding profile module.
#include <windows.h>
#include <array>
#include <cstdio>
#include <stdexcept>
#define PROFILE_STORE_TEST
#include "../src/split_profile_store.hpp"

namespace split_profiles {
void* testImport(U address) {
    switch (address) {
    case 0x7E21D0: return reinterpret_cast<void*>(CreateFileA);
    case 0x7E21F4: return reinterpret_cast<void*>(CloseHandle);
    case 0x7E21C0: return reinterpret_cast<void*>(GetLastError);
    case 0x7E2308: return reinterpret_cast<void*>(ReadFile);
    case 0x7E2228: return reinterpret_cast<void*>(WriteFile);
    case 0x7E230C: return reinterpret_cast<void*>(DeleteFileA);
    case 0x7E211C: return reinterpret_cast<void*>(GetModuleHandleW);
    case 0x7E228C: return reinterpret_cast<void*>(GetProcAddress);
    case 0x7E20A8: return reinterpret_cast<void*>(FlushFileBuffers);
    default: throw std::runtime_error("unexpected import");
    }
}
}

static void require(bool pass,const char* operation) {
    if (!pass) throw std::runtime_error(operation);
}
using Payload = std::array<unsigned char, 33013>;

int main() {
    using namespace split_profiles;
    try {
        if (!CreateDirectoryA("profile-fixture",nullptr) || !SetCurrentDirectoryA("profile-fixture"))
            throw std::runtime_error("fixture directory already exists or cannot be created");
        Paths io{};
        for (unsigned i=0;i<groups;++i) std::snprintf(io.file[i],sizeof(io.file[i]),"native-%u.stat",i);
        Payload a{},b{},actual{};
        for (unsigned i=0;i<a.size();++i) { a[i]=static_cast<B>(i); b[i]=static_cast<B>(~i); }
        for (unsigned i=0;i<groups;++i)
            require(writeAtomic(io.file[i],a.data(),a.size()),"seed native group");
        require(capture("profile1",io),"first generation");
        require(writeAtomic(io.file[6],b.data(),b.size()),"change group 0_6");
        require(capture("profile1",io),"second generation");
        require(removeFile(io.file[7]),"temporarily remove native group backup");
        require(!capture("profile1",io),"partial native save replaced a complete generation");
        Manifest fallback{};
        require(generation("profile1.bak","profile1",fallback)==Result::ok,
                "failed capture damaged the published backup bank");
        require(restore("profile1",io)==Result::ok,"recover temporarily missing group backup");
        require(writeAtomic(io.file[0],b.data(),b.size()),"seed different active profile");
        require(writeAtomic(io.file[6],a.data(),a.size()),"seed different late group");
        File lock(io.file[6],false);
        require(lock.valid(),"lock native group");
        require(restore("profile1",io)==Result::failed,"locked destination must block switching");
        require(exact(io.file[0],actual.data(),actual.size())==Result::ok && actual==b,
                "late locked group caused partial restoration of another profile");
        require(lock.close(),"unlock native group");
        require(restore("profile1",io)==Result::ok,"retry restore");
        require(exact(io.file[6],actual.data(),actual.size())==Result::ok && actual==b,"full group restored");
        File unchanged(io.file[6]);
        require(unchanged.valid() && restore("profile1",io)==Result::ok,"unchanged readable group needs no replacement");
        require(unchanged.close(),"release matching group");
        Manifest m{};
        require(manifest("profile1",m)==Result::ok,"read latest generation");
        char slot[160];
        require(slotPath(slot,"profile1",m.bank,6) && writeAtomic(slot,"x",1),"corrupt latest payload");
        require(restore("profile1",io)==Result::ok,"use backup generation");
        for (unsigned i=0;i<groups;++i)
            require(exact(io.file[i],actual.data(),actual.size())==Result::ok && actual==a,"intact backup contents");
        Paths empty{};
        for (unsigned i=0;i<groups;++i) std::snprintf(empty.file[i],sizeof(empty.file[i]),"missing-%u",i);
        require(!capture("profile1",empty),"missing native data must not supersede a saved profile");
        require(!capture("profile1",empty,true),"missing native data must preserve a previously nonempty bank");
        require(capture("newprofile",empty,true),"create empty profile");
        bool fresh=false;
        require(restore("newprofile",io,&fresh)==Result::ok && fresh,"activate new profile");
        require(restore("profile1",io)==Result::ok,"switch back to saved profile");
        require(erase("profile1"),"delete inactive profile generations");
        require(restore("profile1",io)==Result::absent,"deleted profile has no restorable bank");
        require(exact(io.file[6],actual.data(),actual.size())==Result::ok && actual==a,
                "deleting an inactive profile must preserve active native data");
        std::puts("PASS: eight files, partial save, late lock, unchanged live data, backup integrity, retry and new profile");
    } catch (const std::exception& e) {
        std::fprintf(stderr,"%s\n",e.what()); return 1;
    }
}
