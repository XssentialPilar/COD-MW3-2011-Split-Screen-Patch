# MW3 Native Split Screen (Call of Duty: Modern Warfare 3 — 2011)

> [!WARNING]
> **Early Pre-Alpha / Experimental Project (`v0.3.0-prealpha`)**
> This project is in active early development. Many features are still incomplete and bugs may remain (additional Special Ops Missions, Campaign/Multiplayer support, further AI/HUD polish). Install for testing purposes only. The included standalone installer automatically backs up your original files and lets you restore your game in one click.

Native local split-screen support for the PC edition of *Call of Duty: Modern Warfare 3* (`iw5sp.exe`, 2011), enabling two local players to play cooperatively with independent entities, cameras, controllers/inputs, spatial audio, profiles, and aspect-accurate 2D HUDs inside a single game window.

---

## Download & Installation

Download **`MW3_Native_SplitScreen_Setup.exe`** from the [**Releases**](https://github.com/XssentialPilar/COD-MW3-2011-Split-Screen-Patch/releases/latest) page and run it against your *Call of Duty: Modern Warfare 3* (2011) installation folder.

- **OS Compatibility:** **Windows XP (SP2/SP3) through Windows 11** (native 32-bit x86 PE32 installer, subsystem `5.01`, zero CRT / VCRUNTIME / .NET dependencies).
- **Game Edition Compatibility:** Works with any PC edition of MW3 2011 (Steam, retail disc, or portable/repack copies). Your `steam_api.dll`, `main/`, `zone/`, and language files are left untouched.
- **12 Built-in Installer Languages:** English, Español, Português, Français, Deutsch, Italiano, Русский, Polski, Türkçe, 日本語, 한국어, and 中文 (简体) — auto-detected from Windows or selectable on the first screen.
- **Safe Backup & 1-Click Restore:** Automatically backs up your original `iw5sp.exe` into `mw3_splitscreen_backup\`, verifies SHA-256 checksums before writing, ensures `splash.bmp` and `logo.bmp` are present (preventing `mss32.dll` `0xC000001D` crashes), creates updated launch shortcuts (`+set splitscreen 1`), and installs `MW3_SplitScreen_Uninstall.exe` to restore your original game at any time.

---

## Quick Controls (Menus & Survival)

- **Player 1 (Menus & In-Game):**
  - **Keyboard & Mouse**, **OR**
  - **Xbox Controller** (Xbox 360 / Xbox One / Xbox Series X|S via XInput), **OR**
  - **PlayStation Controller** (DualShock 3 / DualShock 4 / DualSense PS5 via USB or Bluetooth).
  - Full controller navigation is active from boot across all menus and pause screens, alongside analog gameplay with non-linear look curves and ADS sensitivity scaling.
- **Player 2 (Gamepad or Isolated Keyboard):**
  - **Xbox / PlayStation Controller:** Press **`A` / Cross** in the Split Screen join menu or **`START` / Options** in-game.
  - **Keyboard (NumLock-immune — no gamepad required):** Press **`Tab`** in the Split Screen join menu to join as a local keyboard player.
    - Move: `Numpad 8 / 2 / 4 / 6` | Look: `Arrow Keys` | Jump: `Numpad 0` | Fire: `Numpad .` / `Right Ctrl` | Aim (ADS): `Numpad +` / `Right Shift` | Crouch / Prone: `Numpad 1` | Switch Weapon: `Numpad -` | Sprint: `Numpad 7` | Melee: `Numpad 9` | Frag / Tactical: `Numpad 3` / `Numpad *`.
    - All dedicated Player 2 keys are swallowed in `MainWndProc` during live split-screen gameplay (`0x401D55` / `0x401D8C`) so Player 2 never triggers Player 1 actions.

---

## Implemented Architecture & Fixes (`v0.3.0-prealpha`)

### 1. Memory Relocation & Dual Local Clients (`build_input_test.py`)
Stock `iw5sp.exe` allocates contiguous single-player structures where Player 2's computed offsets collide with unrelated engine dvars and console command nodes (`cl_noprint`, `cl_anglespeedkey`, `m_vehMouseSteerSensitivity`, `cl_shownet`, `coopNameFontSize`, `cg_fovMin`, and `aim_target_sentient_radius`). The patch appends a zero-initialized `.iw5in` data section and a self-contained `.iw5pr` x86 code section, cleanly separating all per-client state:

| Subsystem | Relocated Refs | Player 1 Base | Player 2 Base |
| --- | --- | --- | --- |
| Local input state | 74 | `0x02844000` | `0x02844230` |
| Local command & snapshot queues | 9 | `0x02845000` | `0x02848618` |
| Local connection state | 105 | `0x0284C000` | `0x0284C188` |
| Client state & 64-entry command history | 66 | `0x0284D000` | `0x02858E5C` |
| UI / HUD interface contexts | 35 | `0x02865000` | `0x02867298` |
| Local visual entity pools & free lists | 18 | `0x0286B000` | `0x0286E200` |
| View perturbation state, counters & history | 21 | `0x02873000` | `0x02873348` |
| Aim target sentient state | — | `0x02875000` | `0x02875E60` |

### 2. Synchronized Single-`Present()` Compositor, Zero SlowMotion & Performance (`split_view_present.cpp`, `0x691EE2`)
- **Single Synchronized `Present()` (`0x691EE2 -> 0x691F25`):** Camera 0 captures cleanly into its offscreen GPU target and returns `skip_present`, eliminating the intermediate D3D9 `Present()` VSync half-frame stall and 2–3 redundant `StretchRect` blits. Camera 1 composites both halves and presents once per camera pair.
- **Anti-SlowMotion Timing (`.Lsplit_setup_timing`):** Automatically uncaps `com_maxfps = 0`, enforces `com_maxFrameTime >= 125`, and restores saved values when returning to Solo/Menu play.
- **Fast-Path & Snapshot Deduplication:** Skips 44 KB redundant `GUEST_SNAPSHOT` copies when Player 2's command clock has not advanced and preserves the zero-copy P1 fast path (`P1_FASTPATH_FLAG`).
- **MSAA Safe Compositing:** Resolves multi-sampled surfaces through `ViewCache::resolved` with clean resource teardown on D3D9 device reset/shutdown (`0x67A560`).

### 3. Complete Solo Play Decoupling (`specops_menu_probe.cpp`, `.Lg_init_local_coop`)
- `.Lg_init_local_coop` (`0x515FBC`) strictly gates dual-player mode on the explicit `"splitscreen"` dvar (`0x8441DC`) or active Split Screen menu state (`splitSessionActive` at `MENU_DATA + 64`).
- Entering `main_selection`, Solo menus (`popmenu_specops_survival`, `popmenu_specops_mission`, `popup_modechoice_simple`), or clicking Solo Play clears `splitSessionActive = 0` and restores single-player `[0x9310F0] = 1` + `g_singleplayerAntilag = 1`.

### 4. Complete Dual-Camera 3D Spatial Audio (`split_audio_hud.cpp`)
- Maintains an isolated 60-byte `GUEST_LISTENER` for Camera 2 in `.iw5in` while leaving stock `g_snd.listeners[0]` untouched.
- Hooks all 8 core 3D distance, panning, attenuation, range, voice-stealing, and reset paths — `SND_GetListenerDistSq` (`0x5381E0`), `SND_3DUpdate` (`0x4C72F0`), `SND_3DPan` (`0x47FD40`), `SND_Attenuate` (`0x4147AB`), `SND_GetChannelVolume` (`0x62D3B0`), `SND_StartAliasSample` (`0x6B269A`), `SND_IsInRange` (`0x6B2BFC`), `SND_StopOldest` (`0x6B23B7`), and `SND_ResetListener` (`0x48F0F0`) — using exact Euclidean nearest-listener selection and matrix transformation so both cameras hear uninterrupted, zero-desync 3D sound.

### 5. Real-Time Shooting, Close-Range Hitboxes & P2 Visibility (`0x6528C7`)
- Disables `g_singleplayerAntilag` (`0x12CFB70`) during split screen (restored in Solo) to prevent close-range snapshot rewind desync against nearby AI targets, and removes legacy P2 command throttles.
- Overlays real-time P2 `viewangles` during Camera 2 rendering (`.Loverlay_p2_aim`) while respecting scripted `tagInfo` links.
- Patches `SV_AddEntitiesToSnapshot` (`0x6528C7`) so Client 0 snapshots include Player 2 (`entity 1+`) with a valid player-rigged XModel (`mp_body_delta_elite_assault_bb`) and live damage/AI targeting.

### 6. Universal Aspect-Ratio 2D UI & Split-Screen HUD (`split_audio_hud.cpp`, `0x583F62`, `0x67A0AE`)
- Fixes `ScreenPlacement` structure size to exact **`0x6C`** (`108` bytes), preventing memory corruption of `dvar_t* safeArea_horizontal` (`0xB4DCFC`).
- Replaces stock 3-way renderer aspect snapping (`0x67A0AE`) with exact display width/height ratio clamping `[0.75, 4.0]` (`R_ConfigureRenderer`) and hooks `ScrPlace_SetupFloatViewport` (`0x583F62`) so every 2D menu, Solo HUD, and split-screen overlay maintains true **1:1 non-stretched proportions** across `4:3`, `5:4`, `16:10`, `16:9`, `21:9`, `32:9`, and arbitrary window sizes.
- Tight edge docking (`1.5%` / `1.8%` margins) anchors split-screen HUD elements to half-screen boundaries with readable scaling (`1.14x` clamped to safe screen bounds).

### 7. Native Xbox & PlayStation Controller Engine + P2 Keyboard Isolation (`split_guest_input.cpp`)
- Unified **XInput** (Xbox 360 / One / Series X|S) + **Sony HID / DirectInput (`winmm.dll`, `VID 0x054C`)** support for DualShock 3, DualShock 4, and DualSense PS5 (USB & Bluetooth) with automatic L2/R2 rest-baseline trigger calibration.
- **RawInput Hardware Deduplication (`GetRawInputDeviceList` / `GetRawInputDeviceInfoA`):** Detects Microsoft `"IG_"` XInput HID interfaces so no physical Xbox or DS4Windows pad can register simultaneously in XInput and `winmm` or leak between P1 and P2.
- Throttled 1000 ms USB scan interval (zero stalls on empty slots), 180Hz-safe cached UI button state, and physical Numpad scancode tracking (`0x47..0x53`, `0x37`) immune to NumLock state.

### 8. Live `LiveStorage` Special Ops Profile Manager (`specops_menu_probe.cpp`)
- Automatically opens when entering **Special Ops**, offering **Use**, **Switch**, **Create**, and **Delete** (2-step confirmed) local profiles.
- Syncs directly with live engine `LiveStorage_SaveStats` (`0x484990`), `LiveStorage_ReadStats` (`0x4E7BB0`), and `LiveStorage_ResetStats` (`0x49F900`, groups `0` & `1`), persisting atomic checksummed `players2\mw3ss_profiles\profiles.dat` (+ `.bak`) and mirroring all 6 `%s_%I64x.stat` / `.bak_` save files without leaking progress between profiles.

---

## Verified Reference Binaries

All patch offsets are validated against the fixed-base (`0x400000`) x86 PE32 build of MW3 2011:

| Binary | Format | SHA-256 |
| --- | --- | --- |
| Stock `iw5sp.exe` | PE32 x86 (`0x400000`) | `91948eeeab3338f8855f8d03d26f9f0e934cbcd7f21d26b80211ed4c7d650397` |
| Stock `iw5mp.exe` | PE32 x86 (`0x400000`) | `741ea53ee4d2693f006383f23eeecbfc316447df16d713bc15921b0a1cb9f067` |
| Patched `iw5sp.exe` (`v0.3.0-prealpha`) | PE32 x86 (`0x400000`) | `786a783ce0286e7871ce24fa70da31da4cb8bcfba3b37fe8f8f49c2df1cac612` |
| `MW3_Native_SplitScreen_Setup.exe` (`v0.3.0-prealpha`) | PE32 x86 (Subsys `5.01`, XP–11) | `674494451f6b7483c7f22d6fed0feed1db951c6d3c3c2b761b85cc0aa19264ee` |

---

## Building from Source

### Prerequisites
- Python 3.10+ with `pefile` (`pip install pefile`)
- [LLVM-MinGW](https://github.com/mstorsjo/llvm-mingw) (`i686-w64-mingw32-clang++`, `i686-w64-mingw32-windres`, `ld.lld`) on `PATH`
- A clean copy of stock `iw5sp.exe` matching the verified SHA-256 above (read-only; never modified in place)

### 1. Run Stock Inspection & Command Unit Tests
```powershell
python .\inspect_iw5.py "C:\Path\To\Stock\MW3"
i686-w64-mingw32-clang++ -std=c++20 -O2 -Wall -Wextra -Werror -static split_screen_check.cpp -o MW3.SplitScreenCheck.x86.exe -ld3d9 -luser32
.\MW3.SplitScreenCheck.x86.exe --commands-only
```

### 2. Build the Patched `iw5sp.exe` into an Isolated Staging Folder
```powershell
python .\build_input_test.py `
  "C:\Path\To\Stock\MW3\iw5sp.exe" `
  ".\Resolved second view lab\staged-full-fix-manual\iw5sp.exe" `
  --command-queues --connection-state --client-state --two-player-probe `
  --interface-state --guard-interface-events --primary-hud-probe `
  --local-entities --view-state --target-state --second-command-probe `
  --pulse-after-spawn --render-probe --alternate-views --composite-views --specops-menu
```

### 3. Build the Standalone Windows XP–11 Installer
Ensure `iw5sp.exe`, `splash.bmp`, and `logo.bmp` are present in `Resolved second view lab\staged-full-fix-manual\`, then run:
```powershell
python .\installer\build_installer.py
```
This compiles `installer\installer.cpp` with `-nostdlib` (subsystem `5.01`), compresses the payload with raw DEFLATE + SHA-256 manifests, embeds the XP–11 manifest, and audits the PE import table to guarantee zero non-XP or CRT dependencies.

Silent CLI switches supported by `MW3_Native_SplitScreen_Setup.exe`:
- `/S /D="C:\Path\To\MW3"` — Silent install
- `/UNINSTALL /S /D="C:\Path\To\MW3"` — Silent uninstall & restore
- `/LANG=en` (or `es`, `pt`, `fr`, `de`, `it`, `ru`, `pl`, `tr`, `ja`, `ko`, `zh`) — Force installer language

---

## Roadmap & Known Limitations

- [ ] Interactive desktop soak test across all Survival maps, MSAA levels, and physical DualSense/DualShock/Xbox hardware
- [ ] Per-player split-screen HUD separation for money, armor, and wave prompts
- [ ] Spec Ops Missions support (role selection, asymmetric objectives, restarts)
- [ ] Local Multiplayer (`iw5mp.exe`) and Campaign split-screen support
