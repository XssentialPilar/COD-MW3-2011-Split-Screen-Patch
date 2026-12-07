# MW3 Native Split Screen (Call of Duty: Modern Warfare 3 — 2011)

> [!WARNING]
> **Early Pre-Alpha / Experimental Project**
> This project is in a very early, primitive stage of development. Many features are still missing and numerous bugs remain to be fixed (per-player audio mixing, persistent Player 2 profiles, Spec Ops Missions, Campaign/Multiplayer support, and HUD/AI polish). Install for testing purposes only. The included installer automatically backs up your original files and lets you restore your game in one click.

Native local split-screen support for the PC edition of *Call of Duty: Modern Warfare 3* (`iw5sp.exe`, 2011), enabling two local players to control independent entities with separate cameras, inputs, and HUDs inside a single game window.

---

## Download & Installation

Download **`MW3_Native_SplitScreen_Setup.exe`** from the [**Releases**](https://github.com/XssentialPilar/COD-MW3-2011-Split-Screen-Patch/releases/latest) page and run it against your *Call of Duty: Modern Warfare 3* (2011) installation folder.

- **OS Compatibility:** **Windows XP (SP2/SP3) through Windows 11** (native 32-bit x86 PE32 installer, subsystem `5.01`, zero CRT / VCRUNTIME / .NET dependencies).
- **Game Edition Compatibility:** Works with any PC edition of MW3 2011 (Steam, retail disc, or portable/repack copies). Your `steam_api.dll`, `main/`, `zone/`, and language files are left untouched.
- **12 Built-in Installer Languages:** English, Español, Português, Français, Deutsch, Italiano, Русский, Polski, Türkçe, 日本語, 한국어, and 中文 (简体) — auto-detected from Windows or selectable on the first screen.
- **Safe Backup & 1-Click Restore:** Automatically backs up your original `iw5sp.exe` into `mw3_splitscreen_backup\`, verifies SHA-256 checksums before writing, ensures `splash.bmp` and `logo.bmp` are present (preventing `mss32.dll` `0xC000001D` crashes), creates launch shortcuts, and installs `MW3_SplitScreen_Uninstall.exe` to restore your original game at any time.

---

## Quick Controls (Survival / Resistance)

- **Player 1:** Keyboard and Mouse.
- **Player 2 (Keyboard — no gamepad required):**
  - Press **`Tab`** in the Split Screen join menu to join as a temporary keyboard guest.
  - Move: `Numpad 8 / 2 / 4 / 6` | Look: `Arrow Keys` | Jump: `Numpad 0` | Fire: `Numpad .` | Aim (ADS): `Numpad +` | Crouch / Prone: `Numpad 1` | Switch Weapon: `Numpad -` | Sprint: `Numpad 7` | Melee: `Numpad 9` | Frag / Tactical: `Numpad 3` / `Numpad *`.
- **Player 2 (XInput Gamepad):**
  - Press **`A`** in the join menu or **`START`** in-game.

---

## Implemented Architecture & Fixes (`v0.2.0-prealpha`)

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

### 2. Alternating GPU Split-Screen Compositor, Anti-SlowMotion & Performance (`split_view_present.cpp`)
- Alternates native single-view world frames between P1 and P2, preserving the stock Direct3D 9 renderer with a **zero-copy fast path for P1** (`P1_FASTPATH_FLAG` skips 88 KB/frame of redundant `playerState_s` memory copies when P1 already owns prediction).
- Auto-raises low `com_maxfps` caps (`1..119`) to **`120` FPS** during active split screen (delivering **60+ FPS per camera** and eliminating split-screen slow-motion) and removes the legacy 20 ms P2 command throttle for real-time firing and movement.
- Composites top and bottom halves on the GPU with full **MSAA support** via an auxiliary resolved surface (`ViewCache::resolved`, `D3DTEXF_NONE`) and clean release on device reset/shutdown (`0x67A560`).

### 3. True Dual-Camera 3D Spatial Audio (`split_audio_hud.cpp`, `0x42C8F7`, `0x5381E0`, `0x4C72F0`, `0x47FD40`)
- Maintains an isolated 60-byte `GUEST_LISTENER` for Camera 2 in `.iw5in` (leaving stock `g_snd.listeners[0]` and adjacent `g_snd` fields at `0x2816934` untouched).
- Hooks `SND_GetListenerDistSq` (`0x5381E0`), `SND_3DUpdate` (`0x4C72F0`), and `SND_3DPan` (`0x47FD40`) so every 3D sound automatically selects whichever active camera is nearest and transforms coordinates into that camera's 3D orientation before calling Miles (`AIL_set_sample_3D_position`), eliminating audio cuts, delay, and phase desync.

### 4. Automatic Proportional FOV (`0x5748CD`, `.Lcalc_split_fov`)
- Hooks `CG_CalcFovTan` (`0x514EA0`) inside `CG_CalcFov` (`0x5748A0`) before `R_SetViewParmsForScene`, aim assist, crosshair spread, and 3D world-to-screen icons.
- Applies an aspect-adaptive, zoom-invariant scale `s = min(1.32f, 2.35f * tanY / tanX)`, setting `tanHalfFovX' = tanHalfFovX * s` and `tanHalfFovY' = tanHalfFovY * (s * 0.5f)` for split views (`CAMERA_SCOPE` 1 or 2), preserving 1:1 geometry across 4:3, 16:10, 16:9, and 21:9 with crisp point-blank perspective.

### 5. Complete Solo Play Separation, P2 Visibility, Combat & AI (`0x6528C7`, `0x515FBC`)
- **Total Solo Play Decoupling (`0x515FBC`):** `.Lg_init_local_coop` checks `splitSessionActive` (`MENU_DATA + 64`) and `Dvar_FindVar("solo_play")` (`0x62ABE0`). Solo Play, Campaign, and Online modes remain strictly `[0x9310F0] = 1` (100% stock single-player).
- **Snapshot Transmission (`0x6528C7`):** Patches `SV_AddEntitiesToSnapshot` from `cmp eax, ebp; setl cl` (`3B C5 0F 9C C1`) to `test eax, eax; sete cl` (`85 C0 0F 94 C1`) so entities `1+` (P2 and future slots) are transmitted in Client 0's snapshots, enabling `CG_Player`, `cg_entities[1].nextValid`, `clientObjMap[1]`, third-person rendering, and live first-person viewmodel state.
- **Valid Player Rig:** Retains the stock player-rigged XModel (`mp_body_delta_elite_assault_bb`) for P2 instead of incompatible campaign AI torso meshes.

### 6. Scalable Spawn Separation (`split_spawn_select.cpp`, `0x43C192`, `0x52EFA0`)
- Hooks `ClientSpawn` (`0x43C192`) and `ClientEndFrame` (`0x52EFA0`) via `handle_split_spawn`, relocating secondary players (`slot >= 1`) that spawn within `220` units of earlier players using `G_TraceCapsule` (`0x484370`).

### 7. Universal Aspect-Ratio 2D HUD, Decoupled Inputs, Native Xbox/PlayStation Controllers & Profile Manager
- **Universal 2D HUD (`split_audio_hud.cpp`):** Recomputes all `ScreenPlacement` fields (`scaleVirtualToReal`, `scaleRealToVirtual`, `subScreenLeft`, `realViewableMin/Max`, `virtualViewableMin/Max`) for **every aspect ratio** (`4:3`, `5:4`, `16:10`, `16:9`, `21:9`, `32:9`, arbitrary windows) with exact `sx = 0.5 * sy` 1:1 physical pixels, edge-docked safe areas (zero floating elements), and a `1.22x` readability boost.
- **Full Native Xbox & PlayStation Controller Engine (`split_guest_input.cpp`):** Unified **XInput** (Xbox 360 / One / Series X|S) + **DirectInput / Sony HID (`winmm.dll`, VID `0x054C`)** (DualShock 3 / DualShock 4 / DualSense PS5) support with automatic XInput deduplication, non-linear look curve, ADS sensitivity dampening, full UI menu navigation, and independent P1 + P2 controller assignment.
- **Total P2 Keyboard Isolation (`0x401D55`, `0x401D8C`):** Swallows P2's dedicated keys (Arrows, Numpad, Right Ctrl/Shift) in `MainWndProc` during live split screen so P2 never affects P1.
- **Special Ops Profile Manager (`specops_menu_probe.cpp`):** Opens immediately upon clicking Special Ops with **Select**, **Switch**, **Create**, and **Delete** (2-step confirmed) profile management, checksummed atomic persistence (`players2\mw3ss_profiles\profiles.dat`), and isolated per-profile `.stat` save mirroring.
- **Expanded `cg_t` Swap & Single UI Cursor:** Swaps `268` dwords (`0x430` bytes) across 14 per-player `cg_t` ranges and suspends split composition whenever `KEYCATCH_UI` or `uiContext.openMenuCount > 0`.

---

## Verified Reference Binaries

All patch offsets are validated against the fixed-base (`0x400000`) x86 PE32 build of MW3 2011:

| Binary | Format | SHA-256 |
| --- | --- | --- |
| Stock `iw5sp.exe` | PE32 x86 (`0x400000`) | `91948eeeab3338f8855f8d03d26f9f0e934cbcd7f21d26b80211ed4c7d650397` |
| Stock `iw5mp.exe` | PE32 x86 (`0x400000`) | `741ea53ee4d2693f006383f23eeecbfc316447df16d713bc15921b0a1cb9f067` |
| Patched `iw5sp.exe` (manual) | PE32 x86 (`0x400000`) | `ccfc22893dcd0245954d6f03fe1627014f629f8f07bf41908f904498e6d958fe` |
| `MW3_Native_SplitScreen_Setup.exe` | PE32 x86 (Subsys `5.01`, XP–11) | `2eac207e926213c73a4ed3d7dafc119aac8ddb24c3d0589fe657814bb37ec853` |

---

## Building from Source

### Prerequisites
- Python 3.10+ with `pefile` (`pip install pefile`)
- [LLVM-MinGW](https://github.com/mstorsjo/llvm-mingw) (`i686-w64-mingw32-clang++`, `i686-w64-mingw32-windres`, `ld.lld`) on `PATH`
- A clean copy of stock `iw5sp.exe` matching the verified SHA-256 above (read-only; never modified in place)

### 1. Verify Stock Binary & Run Unit Tests
```powershell
python .\inspect_iw5.py "C:\Program Files (x86)\Call of Duty - Modern Warfare 3"
i686-w64-mingw32-clang++ -std=c++20 -O2 -Wall -Wextra -Werror -static split_screen_check.cpp -o MW3.SplitScreenCheck.x86.exe -ld3d9 -luser32
.\MW3.SplitScreenCheck.x86.exe --commands-only
```

### 2. Build the Patched `iw5sp.exe` into an Isolated Staging Folder
```powershell
python .\build_input_test.py `
  "C:\Program Files (x86)\Call of Duty - Modern Warfare 3\iw5sp.exe" `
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

- [ ] Full in-game verification across all Survival maps, MSAA levels, and physical XInput controllers
- [ ] Independent per-player HUD elements (money, armor, wave prompts) and persistent Player 2 profile/stat storage
- [ ] Separate/blended audio listener and sound event handling for Player 2
- [ ] Spec Ops Missions support (role selection, asymmetric objectives, restarts)
- [ ] Local Multiplayer (`iw5mp.exe`) and Campaign investigation
