#pragma once

namespace split_render {
using U = unsigned;
struct Rect { int left, top, right, bottom; };
struct Desc { U format, type, usage, pool, samples, quality, width, height; };
struct Cache {
    void* device;
    void* images[2]; // One private color surface (or resolve texture) per seat.
    void* savedState;
    U width, height, format;
    U samples : 16;
    U ready : 16;
};
constexpr int invalid = static_cast<int>(0x8876086cu);
template<U slot, typename... A> int call(void* object, A... args) {
    using Fn = int (__stdcall *)(void*, A...);
    return reinterpret_cast<Fn>((*static_cast<void***>(object))[slot])(object, args...);
}
inline void release(void*& p) {
    if (p) { call<2>(p); p = nullptr; }
}
inline void clear(Cache& c) {
    release(c.images[0]); release(c.images[1]); release(c.savedState);
    c.device = nullptr;
    c.ready = 0;
}
struct Vertex { float x, y, z, rhw, u, v; };
inline int drawHalf(void* d, void* texture, U w, U h, U y0, U y1) {
    const float right = static_cast<float>(w) - 0.5f;
    const float top = static_cast<float>(y0) - 0.5f;
    const float bottom = static_cast<float>(y1) - 0.5f;
    const float lastV = static_cast<float>(y1 - y0) / static_cast<float>(h);
    const Vertex verts[] = {{-0.5f,top,0,1,0,0},{right,top,0,1,1,0},
                            {-0.5f,bottom,0,1,0,lastV},{right,bottom,0,1,1,lastV}};
    int hr = call<65>(d, 0u, texture);
    return hr < 0 ? hr : call<83>(d, 5u, 2u, verts, U(sizeof(Vertex)));
}
inline int setupQuad(void* d) {
    struct Setting { U key, value; };
    constexpr Setting render[] = {{7,0},{8,3},{14,0},{15,0},{22,1},{27,0},{28,0},
                                  {52,0},{137,0},{152,0},{168,15},{174,0},{194,0}};
    constexpr Setting stage[] = {{1,2},{2,2},{4,2},{5,2},{11,0},{24,0}};
    constexpr Setting sampler[] = {{1,3},{2,3},{5,2},{6,2},{7,0},{11,0}};
    if (call<92>(d, nullptr) < 0 || call<107>(d, nullptr) < 0 || call<89>(d, 0x104u) < 0)
        return invalid;
    for (auto v : render) if (call<57>(d,v.key,v.value) < 0) return invalid;
    for (auto v : stage) if (call<67>(d,0u,v.key,v.value) < 0) return invalid;
    for (auto v : sampler) if (call<69>(d,0u,v.key,v.value) < 0) return invalid;
    return call<67>(d,1u,1u,1u);
}
// Multisampled back buffers cannot receive the single-sample atlas via a
// portable StretchRect. Resolve each view once and draw both directly to it.
inline int presentMsaa(Cache& c, void* back) {
    void *d = c.device, *target = nullptr, *depth = nullptr;
    int hr = c.savedState ? call<4>(c.savedState) : call<59>(d,1u,&c.savedState);
    if (hr >= 0) hr = call<38>(d, 0u, &target);
    if (hr >= 0) {
        hr = call<40>(d, &depth);
        if (static_cast<U>(hr) == 0x88760866u) hr = 0; // D3DERR_NOTFOUND, depth already unbound.
    }
    if (hr >= 0) {
        hr = call<39>(d, nullptr);
        if (hr >= 0) hr = call<37>(d, 0u, back);
        if (hr >= 0) hr = call<41>(d);
        if (hr >= 0) {
            struct Viewport { U x, y, w, h; float minZ, maxZ; };
            const Viewport viewport{0,0,c.width,c.height,0,1};
            hr = call<47>(d,&viewport);
            if (hr >= 0) hr = setupQuad(d);
            if (hr >= 0) hr = drawHalf(d,c.images[0],c.width,c.height,0,c.height/2);
            if (hr >= 0) hr = drawHalf(d,c.images[1],c.width,c.height,c.height/2,c.height);
            const int end = call<42>(d);
            if (hr >= 0) hr = end;
        }
        const int rt = call<37>(d,0u,target);
        const int ds = call<39>(d,depth);
        const int restore = call<5>(c.savedState);
        if (hr >= 0) hr = rt < 0 ? rt : ds < 0 ? ds : restore;
    }
    release(depth); release(target);
    return hr;
}
inline int presentSurfaces(Cache& c, void* back) {
    const int width = static_cast<int>(c.width), height = static_cast<int>(c.height);
    const Rect top{0,0,width,height/2}, bottom{0,height/2,width,height};
    int hr = call<34>(c.device,c.images[0],nullptr,back,&top,0u);
    if (hr >= 0) hr = call<34>(c.device,c.images[1],nullptr,back,&bottom,0u);
    return hr;
}
inline int capture(Cache& c, void* back, U seat) {
    void* d = c.device;
    if (!c.samples) {
        void*& image = c.images[seat];
        const U rows = seat ? c.height - c.height/2 : c.height/2;
        if (!image) {
            int hr = call<28>(d,c.width,rows,c.format,0u,0u,0,&image,nullptr);
            if (hr < 0) return hr;
        }
        const Rect source{0,0,static_cast<int>(c.width),static_cast<int>(rows)};
        return call<34>(d,back,&source,image,nullptr,0u);
    }
    void*& texture = c.images[seat];
    if (!texture) {
        int hr = call<23>(d,c.width,c.height,1u,1u,c.format,0u,&texture,nullptr);
        if (hr < 0) return hr;
    }
    void* surface = nullptr;
    int hr = call<18>(texture,0u,&surface);
    if (hr >= 0) hr = call<34>(d,back,nullptr,surface,nullptr,0u);
    release(surface);
    return hr;
}
} // namespace split_render
