// Camera images stay on the D3D9 device. The engine's render-target shutdown
// calls this compositor with tag zero before resetting or releasing the device.
// Performance-optimized: Camera 0 captures into its offscreen target and skips
// intermediate Present() (removing the blocking VSync half-frame stall & 2-3 GPU
// StretchRect copies); Camera 1 captures, composites both halves, and Presents once.
namespace {

struct Rect {
    int left, top, right, bottom;
};

struct SurfaceDesc {
    unsigned format, type, usage, pool, samples, quality, width, height;
};

struct ViewCache {
    void* device;
    void* images[2];
    void* resolved;
    unsigned width, height, format, ready;
};

struct FrameTrace {
    int status;
    unsigned updated[2];
    unsigned composed;
    unsigned presented;
    ViewCache cache;
};

constexpr int no_pair = 1;
constexpr int skip_present = 2;
constexpr int invalid_frame = -2147467259;
constexpr unsigned linear_filter = 2;
static_assert(sizeof(FrameTrace) <= 176 - 124);

template<class Method>
Method method(void* object, unsigned slot) {
    return reinterpret_cast<Method>((*static_cast<void***>(object))[slot]);
}

void release(void*& object) {
    if (object) {
        method<unsigned (__stdcall *)(void*)>(object, 2)(object);
        object = nullptr;
    }
}

void clear(ViewCache& cache) {
    release(cache.images[0]);
    release(cache.images[1]);
    release(cache.resolved);
    cache.device = nullptr;
    cache.ready = 0;
}

int stretch(void* device, void* source, void* target, const Rect* destination, unsigned filter) {
    using StretchRect = int (__stdcall *)(void*, void*, const Rect*, void*, const Rect*, unsigned);
    return method<StretchRect>(device, 34)(device, source, nullptr, target, destination, filter);
}

int create_target(void* device, unsigned width, unsigned height, unsigned format, void** output) {
    using CreateRenderTarget = int (__stdcall *)(void*, unsigned, unsigned, unsigned, unsigned,
                                                  unsigned, int, void**, void*);
    return method<CreateRenderTarget>(device, 28)(device, width, height, format, 0, 0, 0, output, nullptr);
}

int compose(FrameTrace& trace, void* device, void* back_buffer, unsigned camera) {
    SurfaceDesc desc;
    using GetDesc = int (__stdcall *)(void*, SurfaceDesc*);
    int status = method<GetDesc>(back_buffer, 12)(back_buffer, &desc);
    if (status < 0)
        return status;
    if (!desc.width || desc.height < 2)
        return invalid_frame;

    ViewCache& cache = trace.cache;
    const unsigned top_height = desc.height / 2;
    const unsigned height = camera == 0 ? top_height : desc.height - top_height;
    if (cache.device != device || cache.width != desc.width || cache.height != desc.height
        || cache.format != desc.format) {
        clear(cache);
        cache.device = device;
        cache.width = desc.width;
        cache.height = desc.height;
        cache.format = desc.format;
    }

    void* capture_source = back_buffer;
    if (desc.samples) {
        if (!cache.resolved) {
            status = create_target(device, desc.width, desc.height, desc.format, &cache.resolved);
            if (status < 0)
                return status;
        }
        status = stretch(device, back_buffer, cache.resolved, nullptr, 0);
        if (status < 0) {
            cache.ready &= ~(1u << camera);
            return status;
        }
        capture_source = cache.resolved;
    } else if (cache.resolved) {
        release(cache.resolved);
    }

    void*& image = cache.images[camera];
    if (!image) {
        status = create_target(device, desc.width, height, desc.format, &image);
        if (status < 0)
            return status;
    }

    status = stretch(device, capture_source, image, nullptr, linear_filter);
    if (status < 0) {
        cache.ready &= ~(1u << camera);
        return status;
    }

    ++trace.updated[camera];
    cache.ready |= 1u << camera;

    // Camera 0 updates top-half image only; skip intermediate Present() and blits
    // so both halves composite and present together on Camera 1 in a single Present().
    if (camera == 0)
        return skip_present;

    if (cache.ready != 3)
        return no_pair;

    const int width = static_cast<int>(desc.width);
    const int middle = static_cast<int>(top_height);
    const int bottom_edge = static_cast<int>(desc.height);
    const Rect top{0, 0, width, middle};
    const Rect bottom{0, middle, width, bottom_edge};
    void* composite_target = desc.samples ? cache.resolved : back_buffer;
    status = stretch(device, cache.images[0], composite_target, &top, 0);
    if (status >= 0)
        status = stretch(device, cache.images[1], composite_target, &bottom, 0);
    if (status >= 0 && desc.samples)
        status = stretch(device, cache.resolved, back_buffer, nullptr, 0);
    if (status >= 0)
        ++trace.composed;
    return status;
}

} // namespace

extern "C" __attribute__((section(".entry")))
void compose_split_view(void* swap_chain, void* device, unsigned tag, FrameTrace* trace) {
    trace->status = no_pair;
    if (!tag || tag > 2 || !device || !swap_chain) {
        clear(trace->cache);
        return;
    }
    void* back_buffer = nullptr;
    using GetBackBuffer = int (__stdcall *)(void*, unsigned, unsigned, void**);
    const int status = method<GetBackBuffer>(swap_chain, 5)(swap_chain, 0, 0, &back_buffer);
    trace->status = status >= 0 && back_buffer
        ? compose(*trace, device, back_buffer, tag - 1)
        : status < 0 ? status : invalid_frame;
    release(back_buffer);
}
