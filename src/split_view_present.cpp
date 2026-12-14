// Presentation adapter called by the IW5 backend immediately before Present.
#include "split_render_targets.hpp"

using namespace split_render;
struct FrameTrace {
    int status;
    U updated[2], composed, presented;
    Cache cache;
};
static_assert(sizeof(FrameTrace) == 52);

extern "C"
#if defined(__GNUC__) || defined(__clang__)
__attribute__((section(".entry")))
#endif
void compose_split_view(void* chain, void* device, U tag, FrameTrace* trace) {
    Cache& c = trace->cache;
    trace->status = 1; // The native Present still runs when there is no pair.
    if (tag < 1 || tag > 2) {
        if (c.device) clear(c);
        return;
    }
    if (!device || !chain) {
        if (c.device) clear(c);
        trace->status = 2;
        return;
    }
    const U validView = 1u << (tag - 1);
    void* back = nullptr;
    int hr = call<5>(chain, 0u, 0u, &back);
    Desc desc{};
    if (hr >= 0) hr = back ? call<12>(back, &desc) : invalid;
    if (hr >= 0 && (!desc.width || desc.height < 2)) hr = invalid;
    if (hr >= 0) {
        if (c.device != device || c.width != desc.width || c.height != desc.height ||
            c.samples != desc.samples || c.format != desc.format) {
            clear(c);
            c.device = device;
            c.width = desc.width;
            c.height = desc.height;
            c.format = desc.format;
            c.samples = desc.samples;
        }
        hr = capture(c, back, tag - 1);
    }
    if (hr >= 0) {
        ++trace->updated[tag - 1];
        c.ready |= validView;
        if (tag == 1 || c.ready != 3) {
            hr = 2; // Wait for a complete pair before replacing the displayed frame.
        } else {
            // The latest valid host half survives an intervening missed submission.
            hr = c.samples ? presentMsaa(c, back)
                           : presentSurfaces(c, back);
            if (hr >= 0) ++trace->composed;
        }
    }
    if (hr < 0) c.ready &= ~validView;
    trace->status = hr;
    release(back);
}
