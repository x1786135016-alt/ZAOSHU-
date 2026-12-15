#pragma once
#include <cmath>
#include <set>

extern "C" int tone_type(const Byte*);
extern "C" int tone_adjust(Byte*, size_t, float, float, int);

struct Curve {
    float gamma = 2.2f, scale = 1.f;
    bool alpha = true;
    Mode mode() const {
        if (scale==1.f) {
            if (gamma==2.2f) return Mode::Gamma22;
            if (gamma==2.4f) return Mode::Gamma24;
            if (gamma==1.f) return Mode::Gamma10;
            if (gamma==2.6f) return Mode::LegacyGamma26;
        }
        return Mode::Custom;
    }
};

namespace dwmShaders {
struct Blob { DWORD offset, size; int kind; };
struct Library { DWORD offset,size; std::vector<Blob> items; };

// Work on verified on-disk DXBC containers only. Keep the library boundaries
// so that the upstream verification and rollback logic remain unchanged.
inline std::vector<Library> libraries(const std::vector<Byte>& disk) {
    const auto sec=readOnlyData(disk);
    const DWORD n=std::min(sec.SizeOfRawData,sec.Misc.VirtualSize);
    const auto* b=disk.data()+sec.PointerToRawData;
    std::vector<Library> out;
    for (DWORD i=0; i+32<=n; ++i) {
        const Byte* src=b+i;
        if (memcmp(src,"DXBC",4) || read<DWORD>(src+20)!=1) continue;
        const DWORD size=read<DWORD>(src+24);
        if(size<32 || size>n-i || !validChecksum(src,size)) continue;
        Library lib{i,size,{}};
        for (DWORD j=32;j+32<=size;++j) {
            auto part=src+j;
            if(memcmp(part,"DXBC",4) || read<DWORD>(part+20)!=1) continue;
            const DWORD len=read<DWORD>(part+24);
            if(len<32 || len>size-j || !validChecksum(part,len)) continue;
            lib.items.push_back({j,len,tone_type(part+4)});
            j+=len-1;
        }
        if(lib.items.empty()) lib.items.push_back({0,size,tone_type(src+4)});
        out.emplace_back(std::move(lib));
        i+=size-1;
    }
    return out;
}

inline Plan combined(const std::vector<Byte>& disk,const Sha256& sha,Curve want,Curve old) {
    // Retain the exact six original SHA-256 matches. A Rust checksum match
    // alone is never enough for an SDR transfer shader.
    const auto reference=locate(disk,sha);
    const auto sec=readOnlyData(disk);
    const Byte* b=disk.data()+sec.PointerToRawData;
    const Curve curves[]={{},{2.2f},{2.4f},{1.f},{2.6f},want,old};
    static_assert(ARRAYSIZE(curves)==modeCount);
    bool needAlpha=(want.scale>1 && want.alpha)||(old.scale>1 && old.alpha);
    size_t rgb=0, alpha=0;
    Plan plan;
    for(const auto& lib:libraries(disk)) {
        auto src=b+lib.offset;
        const auto verified=matchLibrary(src,lib.size,sha);
        std::vector<Blob> parts;
        for(auto part:lib.items) {
            if(part.kind==1) {
                if(std::none_of(verified.begin(),verified.end(),[&](Target t){return t.offset==part.offset;}))
                    fail(L"SDR shader hash mismatch",ERROR_INVALID_DATA);
                ++rgb;
            } else if(needAlpha && part.kind==2) ++alpha;
            else continue;
            parts.push_back(part);
        }
        if(parts.empty()) continue;
        Region region{sec.VirtualAddress+lib.offset,lib.size,{}};
        std::array<std::vector<Byte>,modeCount> variants;
        for(unsigned k=0;k<modeCount;++k) {
            auto& data=variants[k];
            data.assign(src,src+lib.size);
            if(k!=0) {
                for(auto p:parts) {
                    Byte* dst=data.data()+p.offset;
                    auto c=curves[k];
                    const int kind=tone_adjust(dst,p.size,c.gamma,c.scale,c.alpha);
                    if(kind<0 || (p.kind==1 && kind!=1))
                        fail(L"Invalid correction parameters",ERROR_INVALID_DATA);
                    if(kind) refreshChecksum(dst,p.size);
                }
                refreshChecksum(data.data(),data.size());
            }
            region.hash[k]=sha(data);
        }
        // The two implementations must produce bit-identical standard curves.
        for(const auto& ref:reference.regions) if(ref.offset==region.offset) {
            for(unsigned k=0;k<selectableCount;++k)
                if(region.hash[k]!=ref.hash[k]) fail(L"Curve self-check failed",ERROR_CRC);
        }
        plan.regions.push_back(region);
        for(DWORD j=0;j<lib.size;++j) {
            Edit e{region.offset+j,{}};
            bool changed=false;
            for(unsigned k=0;k<modeCount;++k) {
                e.value[k]=variants[k][j];
                changed|=e.value[k]!=src[j];
            }
            if(changed) plan.edits.push_back(e);
        }
    }
    if(rgb!=6 || plan.regions.empty() || plan.edits.empty())
        fail(L"Six SDR curves required",ERROR_REVISION_MISMATCH);
    if(needAlpha && alpha==0) fail(L"No compatible alpha shaders",ERROR_REVISION_MISMATCH);
    return plan;
}
}

