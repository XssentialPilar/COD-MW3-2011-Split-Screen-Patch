# MW3 Native Split Screen (Call of Duty: Modern Warfare 3 — 2011)

> [!WARNING]
> **Early Pre-Alpha / Experimental Project (`v0.2.1`)**
> This project is in active early development. Many features are still incomplete and bugs may remain (additional Special Ops Missions, Campaign/Multiplayer support, further AI/HUD polish). Install for testing purposes only. The included standalone installer automatically backs up your original files and lets you restore your game in one click.

Native local split-screen support for the PC edition of *Call of Duty: Modern Warfare 3* (`iw5sp.exe`, 2011), enabling two local players to play cooperatively with independent entities, cameras, controllers/inputs, spatial audio, profiles, and aspect-accurate 2D HUDs inside a single game window.

---

## Download & Installation

Download **`MW3_Native_SplitScreen_Setup.exe`** from the [**v0.2.1 release**](https://github.com/XssentialPilar/COD-MW3-2011-Split-Screen-Patch/releases/tag/v0.2.1) and run it against your *Call of Duty: Modern Warfare 3* (2011) installation folder.

- **OS Compatibility:** **Windows XP (SP2/SP3) through Windows 11** (native 32-bit x86 PE32 installer, subsystem `5.01`, zero CRT / VCRUNTIME / .NET dependencies).
- **Supported game build:** The installer applies a binary delta to the original PC executable identified by the SHA-256 below. For upgrades it can use a matching original in `mw3_splitscreen_backup`. Keep the game's `splash.bmp` and `logo.bmp` in the installation directory or in that backup.
- **12 Built-in Installer Languages:** English, Español, Português, Français, Deutsch, Italiano, Русский, Polski, Türkçe, 日本語, 한국어, and 中文 (简体) — auto-detected from Windows or selectable on the first screen.
- **Backup and restore:** Setup verifies the original and resulting executable, keeps a backup, and offers launch shortcuts and an uninstaller. Missing startup bitmaps can be restored from the local backup.

Installer revision 2 lets MW3 detect the display mode, resolution and antialiasing on first launch. Both the shortcuts and the launch buttons on the installer's final page use these settings.

## What changed in 0.2.1

Both local players now retain their own movement history for drawing the other player between simulation updates. During split-screen gameplay, the frame limiter counts a completed pair of views. In a Resistance test at 1920 × 1200 with `com_maxfps 60`, the median interval between scene submissions for each player fell from 32 ms to 16 ms. In a separate continuous-movement test, repeated teammate positions fell from about 79% to zero in both views. Hardware and map coverage are listed below.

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

## Implemented Architecture & Fixes (`v0.2.1`)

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

The native `cg_t` map, ownership of first-person weapon models and local Resistance test results are documented in [the player context map](MAPA_CONTEXTO_JUGADORES.md).

### 2. Split rendering and presentation (`split_render_targets.hpp`, `split_view_present.cpp`)

Each scene draws into a viewport with its own half-height. The compositor copies those rows and presents once per pair. Odd heights assign the remaining row to P2. Multisampled surfaces require a full resolve before the compositor samples the drawn rows. Full-sized post-processing surfaces remain allocated.

### 3. Complete Solo Play Decoupling (`specops_menu_probe.cpp`, `.Lg_init_local_coop`)
- `.Lg_init_local_coop` (`0x515FBC`) strictly gates dual-player mode on the explicit `"splitscreen"` dvar (`0x8441DC`) or active Split Screen menu state (`splitSessionActive` at `MENU_DATA + 64`).
- Entering `main_selection`, Solo menus (`popmenu_specops_survival`, `popmenu_specops_mission`, `popup_modechoice_simple`), or clicking Solo Play clears `splitSessionActive = 0` and restores single-player `[0x9310F0] = 1`.

### 4. Dual-camera spatial audio (`split_spatial_audio.cpp`)

Both local players publish a listener pose. The audio module computes each listener’s contribution to the output and combines the speaker levels for the sound channel.

### 5. Real-Time Shooting, Close-Range Hitboxes & P2 Visibility (`0x6528C7`)
- Bypasses the paired native rewind and restore calls for two local players in Special Ops. The original dvar remains under engine control.
- Overlays real-time P2 `viewangles` during Camera 2 rendering (`.Loverlay_p2_aim`) while respecting scripted `tagInfo` links.
- Preserves the native snapshot filter for local players. The local scene module submits each teammate’s body to the other player’s view and excludes the camera owner’s body.

### 6. Per-player HUD placement (`split_hud_placement.cpp`)

The active rendering thread selects the current seat’s two 108-byte `ScreenPlacement` structures. Virtual-to-real HUD scale is uniform in both axes. Each seat uses its own viewport height and the native safe-area settings. Unscoped rendering uses the original placements.

### 7. Native Xbox & PlayStation Controller Engine + P2 Keyboard Isolation (`split_guest_input.cpp`)
- Unified **XInput** (Xbox 360 / One / Series X|S) + **Sony HID / DirectInput (`winmm.dll`, `VID 0x054C`)** support for DualShock 3, DualShock 4, and DualSense PS5 (USB & Bluetooth) with automatic L2/R2 rest-baseline trigger calibration.
- **RawInput Hardware Deduplication (`GetRawInputDeviceList` / `GetRawInputDeviceInfoA`):** Detects Microsoft `"IG_"` XInput HID interfaces so no physical Xbox or DS4Windows pad can register simultaneously in XInput and `winmm` or leak between P1 and P2.
- Throttled 1000 ms USB scan interval (zero stalls on empty slots), 180Hz-safe cached UI button state, and physical Numpad scancode tracking (`0x47..0x53`, `0x37`) immune to NumLock state.

### 8. Live `LiveStorage` Special Ops Profile Manager (`specops_menu_probe.cpp`)
- Automatically opens when entering **Special Ops**, offering **Use**, **Switch**, **Create**, and **Delete** (2-step confirmed) local profiles.
- The profile store snapshots up to eight native files (main and groups 0_0, 0_5, 0_6, each with a backup). A journal protects switches and the native stats reader handles existing and empty profiles. It verifies the payloads before restoring them.

---

## Verified Reference Binaries

All patch offsets are validated against the fixed-base (`0x400000`) x86 PE32 build of MW3 2011:

| Binary | Format | SHA-256 |
| --- | --- | --- |
| Stock `iw5sp.exe` | PE32 x86 (`0x400000`) | `91948eeeab3338f8855f8d03d26f9f0e934cbcd7f21d26b80211ed4c7d650397` |
| Stock `iw5mp.exe` | PE32 x86 (`0x400000`) | `741ea53ee4d2693f006383f23eeecbfc316447df16d713bc15921b0a1cb9f067` |
| Patched `iw5sp.exe` (`v0.2.1`) | PE32 x86 (`0x400000`) | `c834011b0ef81aca43908fc7bce2d50b37317e3919097aac0cd9e975d9e533e7` |
| `MW3_Native_SplitScreen_Setup.exe` (`v0.2.1`, installer revision 2) | PE32 x86 (Subsys `5.01`, XP–11) | `d0aa17378c0795dc7020ff30517fe84220746856d35cea840aa5460385a25612` |

---

## Building from Source

### Prerequisites
- Python 3.10+ with `pefile` for building and `unicorn` for x86 regression tests (`pip install pefile unicorn`)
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
New-Item -ItemType Directory -Force .\staging | Out-Null
python .\build_input_test.py `
  "C:\Path\To\Stock\MW3\iw5sp.exe" `
  ".\staging\iw5sp.exe" `
  --command-queues --connection-state --client-state --two-player-probe `
  --interface-state --guard-interface-events --primary-hud-probe `
  --local-entities --view-state --target-state --second-command-probe `
  --pulse-after-spawn --render-probe --alternate-views --composite-views --specops-menu
```

### 3. Build the Standalone Windows XP–11 Installer
From the repository root, run the runtime tests and build the installer from the original and freshly built executables.

```powershell
python .\test_split_player_context.py .\staging\iw5sp.exe
python .\test_split_runtime.py .\staging\iw5sp.exe
python .\installer\build_installer.py "C:\Path\To\Stock\MW3\iw5sp.exe" ".\staging\iw5sp.exe"
```

The installer embeds a compressed delta and SHA-256 hashes of the input and output. It uses the game's existing startup bitmaps. The build script verifies the installer's PE32 headers and DLL import list.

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
