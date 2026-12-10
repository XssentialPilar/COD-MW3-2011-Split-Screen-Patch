// A local view owns its submitted refdef until the next pass for that seat.
// IW5 builds the backend command synchronously at 4507CD and assigns its own
// transient queue index at 4F7F70. The logical owner travels with the command.
using Word = unsigned;
struct SceneView {
    Word x, y, width, height;
    Word definition[(0x4B38 - 16) / 4];
};
static_assert(sizeof(SceneView) == 0x4B38 && VIEW_STRIDE >= sizeof(SceneView));

#if TRACE_LOCAL_SCENE
// Sample only at the submission boundary, before the renderer reuses the lists.
static void recordBodies(Word seat) {
    const auto count = *reinterpret_cast<const Word*>(0x25218F0);
    if (count > 512) return;
    const auto* records = reinterpret_cast<const Word*>(0x25218FC);
    Word mask = 0;
    for (Word i=0; i<count; ++i, records += 0x78/4) {
        const Word entity = (records[0x68/4] >> 7) & 0xFFF;
        if (entity < 2 && records[0x70/4] == 0x9AC010 + 0x194 * entity)
            mask |= 1u << entity;
    }
    auto* counters = reinterpret_cast<Word*>(VIEW_COUNTS) + seat * 5;
    ++counters[mask];
    ++counters[4];
}
#endif

extern "C" __attribute__((section(".entry"))) void submit_local_scene(
    Word seat, const SceneView* camera, Word flags) {
    if (seat >= 2 || !camera || !camera->width || camera->height < 2) return;
    auto* view = reinterpret_cast<SceneView*>(VIEW_STORAGE + VIEW_STRIDE * seat);
    Word* dst = &view->x;
    const Word* src = &camera->x;
    Word words = sizeof(SceneView) / 4;
    asm volatile("cld; rep movsl" : "+D"(dst), "+S"(src), "+c"(words) :: "memory", "cc");
    view->height = seat ? camera->height - camera->height/2 : camera->height/2;
#if TRACE_LOCAL_SCENE
    recordBodies(seat);
#endif
    reinterpret_cast<void (*)(Word,const SceneView*,Word)>(0x492E00)(seat,view,flags);
}
