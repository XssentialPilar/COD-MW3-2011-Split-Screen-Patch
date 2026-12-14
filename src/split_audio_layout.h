// Private RW arena. The first two records retain the native listener layout.
#define AUDIO_VOICES 128
#define AUDIO_LOCAL_FLAGS 128
#define AUDIO_EVENT_THREAD 640
#define AUDIO_EVENT_SEAT 644
#define AUDIO_MUTE_THREAD 648
#define AUDIO_UI_THREAD 652
#define AUDIO_MIRRORS 656
#define AUDIO_RENDER_STATE 2704
#define AUDIO_GENERATION (AUDIO_RENDER_STATE + 240)
#define AUDIO_STORAGE_BYTES 32768
