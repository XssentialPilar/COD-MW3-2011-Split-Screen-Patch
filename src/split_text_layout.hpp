#pragma once

namespace text_layout {
// Common prefix at 61F25E, 61F303 and 61F35D. IW5 uses 48 virtual units
// per em before conversion through the owner's ScreenPlacement.
struct Args {
    const Byte* placement;
    const char* text;
    const Rect* rect;
    const Byte* font;
    float x,y,scale;
    const float* color;
    U32 style,align;
    Rect* cache;
};
static_assert(sizeof(Args)==44);

inline bool languageLabel(const Byte* item) {
    for (auto& row:languages::page().rows)
        if (row.item==item) return true;
    return false;
}

extern "C" void split_layout_item(Args* a,const Byte* item) {
    if (!a->text || !*a->text || !a->font || !a->rect || !item) return;
    const auto& box=*a->rect;
    if (!(a->scale>0 && a->scale<=4)) return;
    const auto* caption=languages::split_cached_caption(a->text);
    const bool dialogue=caption!=a->text || languages::subtitle::speaker(caption);
    a->text=caption;
    if (dialogue) return; // Keep the native speaker material for the draw call.
    // Select the full run before IW5 computes widths, wrapping and alignment.
    const auto* font=languages::forText(a->font,a->text);
    const bool extended=font!=a->font;
    a->font=font;
    const U32 height=field<U32>(font,4);
    if (height<4 || height>256) return;
    const char* name=field<const char*>(item,0);
    const float em=a->scale*48.f;
    const bool row=languageLabel(item);
    const bool value=textEquals(name,"language_value");
    // A label and its value share a single clickable row. Reserve the
    // second column without changing the click target or focus bar.
    const float width=row ? 172.f : box.width;
    const bool compact=width>=36 && box.height>0 && box.height<=em*1.8f;
    if (!compact && !row && !value && !(width>=48 && box.height>0)) return;
    // Keep small labels readable and allow tall paragraphs to wrap.
    float ratio=em<12.f ? 1.f : extended ? .92f : .90f;
    float maxScale=a->scale;
    if (compact || row || value) {
        for (const char* p=a->text;*p;++p)
            if (*p=='\n' || *p=='\r') return;
        const int units=reinterpret_cast<int(*)(const char*,int,const Byte*)>(
            0x444680)(a->text,0x7fffffff,font);
        const float advance=units*em/height;
        if (width>8 && advance>0.f && advance>width-4.f)
            maxScale=a->scale*(width-4.f)/advance;
        if (width>8 && advance*ratio>width-4.f) {
            const float fit=(width-4.f)/advance;
            // Stock descriptions may wrap. The two language columns
            // cannot, so keep even the longest value inside its cell.
            ratio=fit<.68f && !row && !value ? .68f : fit;
        }
    }
    // Leave both anchors, wrapping and the input rectangle with the engine.
    a->scale*=ratio;
    if (a->placement && (compact || row || value)) {
        // Rasterize the complete run at one screen-pixel em size. Keep
        // IW5's anchors, and never round a fitted string beyond its cell.
        const float sy=field<float>(a->placement,4);
        const float pixels=a->scale*48.f*sy;
        if (sy>0 && pixels>=10.f && pixels<512.f) {
            const auto nearest=static_cast<U32>(pixels+.5f);
            const auto size=nearest<=maxScale*48.f*sy+.0001f ? nearest :
                static_cast<U32>(pixels+.0001f);
            a->scale=size/(48.f*sy);
        }
    }
}
}
