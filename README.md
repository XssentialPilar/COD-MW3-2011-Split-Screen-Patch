# MW3 Native Split Screen 1.0.0

**Stable release for Special Ops** · [Download the Windows installer](https://github.com/XssentialPilar/COD-MW3-2011-Split-Screen-Patch/releases/download/v1.0.0/MW3_Native_SplitScreen_Setup.exe) · [Release notes and SHA-256](https://github.com/XssentialPilar/COD-MW3-2011-Split-Screen-Patch/releases/tag/v1.0.0) · [Guía en español](installer/Guia.txt)

Play *Call of Duty: Modern Warfare 3* (2011) Special Ops with two local players on one PC. Each player has an independent camera, controls, HUD, Survival balance and progression. You can play with two controllers, a controller and a mouse, or one shared keyboard with a number pad.

## Install or update

1. Close MW3. Run **MW3_Native_SplitScreen_Setup.exe** and select the game folder containing `iw5sp.exe`, `main` and `zone`. The installer includes the complete mod and works offline. You need your own [compatible PC game installation](#verified-reference-binaries).
2. Keep the backup in `mw3_splitscreen_backup`. The installer verifies the original, applies a compressed patch and checks the resulting files. Updates from v0.2.1 and the previous local build use the original backup. Existing saves, profiles and `mw3-pads/pads.ini` are preserved.
3. Open **Special Ops → Split Screen** with the device you want Player 1 to use. Player 2 joins with **Tab**, **A** or **Cross**. Confirm and choose the mode and map. The second shortcut launches Resistance directly.

**To restore the original**, close the game and run `MW3_SplitScreen_Uninstall.exe` in its folder or use the Windows uninstall entry. If you installed without the uninstaller, use the [command line](#installer-commands). The original backup must match the supported SHA-256.

## What ships in 1.0.0

- Full-screen sign-in, mode selection, operation menus and pause. In Survival, each player can use the armory in their own view. The pause screen uses the stats of the player who opened it.
- Player-specific input prompts, controller feedback, spatial audio, HUD and inventory updates. The [PlayStation module](pads/README.md) includes SDL3 3.4.22 and statically linked Opus 1.6.1. The package includes the license notices and all 235 HD prompt variants in `mw3-pads/Prompts-HD.zip`. Runtime textures are embedded in the patched executable.
- A standalone x86 setup with 12 languages and optional game-folder and desktop shortcuts. The installer targets the Windows 5.01 subsystem. Advanced controls and audio require a compatible Windows runtime and device. Bluetooth accessory audio requires Windows build 20348 or later.

**Coverage.** Resistance is the tested Survival scenario. Other maps, Missions and hardware combinations still need wider testing. Campaign split screen is limited to the Black Tuesday prototype and may show incomplete character models. Online play and `iw5mp.exe` are outside this release.

## Quick Controls (Menus & Survival)

- **Player 1 (Menus & In-Game):**
  - **Keyboard & Mouse**, **OR**
  - **Xbox Controller** (Xbox 360 / Xbox One / Xbox Series X|S via XInput), **OR**
  - **PlayStation Controller**. The installer includes [device profiles and connection notes](pads/README.md) for PS2 adapters, Sixaxis, DualShock 3 and 4, DualSense and Edge. The bundled x86 module loads from `mw3-pads` beside the game executable.
  - Full controller navigation is active from boot across all menus and pause screens, alongside analog gameplay with non-linear look curves and ADS sensitivity scaling.
- **Player 2 (Gamepad, keyboard and mouse, or shared keyboard):**
  - **Xbox / PlayStation Controller:** Press **`A` / Cross** in the Split Screen join menu or **`START` / Options** in-game.
  - **Keyboard and mouse with a controller host** — Open Split Screen using the controller, then press **`Tab`** on the keyboard to join as Player 2. Player 2 uses the game's PC bindings, remapped keys, mouse settings and keyboard prompts. Each player keeps a separate view and profile. Moving the mouse does not transfer the host controller to Player 2.
  - **Shared keyboard** — If Player 1 opens Split Screen with the keyboard or mouse and Player 2 joins with **`Tab`**, Player 2 uses the dedicated keys below, regardless of NumLock.
    - Move: `Numpad 8 / 2 / 4 / 6` | Look: `Arrow Keys` | Jump: `Numpad 0` | Fire: `Numpad .` / `Right Ctrl` | Aim (ADS): `Numpad +` / `Right Shift` | Crouch / Prone: `Numpad 1` | Switch Weapon: `Numpad -` | Sprint: `Numpad 7` | Melee: `Numpad 9` | Frag / Tactical: `Numpad 3` / `Numpad *`.
    - Press **Numpad 5** to interact and **Numpad /** to ready up. In a Survival armory, use the **arrow keys** to move, **Numpad 5** to select and **Numpad 0** to go back.
    - All dedicated Player 2 keys are swallowed in `MainWndProc` during live split-screen gameplay (`0x401D55` / `0x401D8C`) so Player 2 never triggers Player 1 actions.

In **Special Ops → Split Screen**, join with the second controller or Tab. Confirm again to open the mode selector. For Survival and Missions, choose disc or downloadable content, then select a map and review the operation. Chaos uses the game's own availability check. The two difficulty selectors are available in Missions.

Each seat uses its own keyboard, Xbox or [PlayStation prompts](assets/playstation/README.md). The host can use the controller that opens Split Screen while Player 2 uses the mouse. Native Sony controllers use Select and Start on PS3, Share and Options on PS4, and Create and Options on PS5. A controller exposed only as a virtual Xbox device uses Xbox prompts.

On the registration screen, Tab joins or confirms Player 2, Backspace leaves, and F2 and F3 open the guest profile and storage options when available. X and Y open the host options. Enter confirms a selection and Esc goes back. On the base map list and operation screen, G or F1 opens the summary. Friends is unavailable offline.

Survival armories use separate menu stacks in each half. The other player can keep moving or open a shop. Simultaneous input and response routing have been tested in emulation. Concurrent purchases still need live verification. Pause and front-end menus use the whole display.

In a local match, Esc pauses for the player using the PC controls. On a shared keyboard, Player 2 uses Numpad Enter. Controller players use Start or Options on their assigned pad. The pause screen and its submenus read the rank and XP of the player who opened them. Moving the cursor or changing devices keeps that player selected until play resumes.

---

## Implemented Architecture & Fixes (`v1.0.0`)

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

On local two-player map loads, the guest receives a private set of HUD menus, item windows and transition records. Both interfaces use the single visibility slot available in PC menu assets. Global pause stays on the PC interface. The guest's inventory display uses its own game clock and native HUD event.

Survival credits, challenge progress and HUD animation timers are tracked per player. The server sets each player's starting cash for a new match. Wave and remaining enemy counts describe the shared match.

### 7. Controller input and keyboard isolation
- `MW3Pads.dll` handles native PlayStation input, lightbar, sensors and feedback. The game also supports XInput and a legacy Windows joystick fallback.
- Unified **XInput** (Xbox 360 / One / Series X|S) + **Sony HID / DirectInput (`winmm.dll`, `VID 0x054C`)** support for DualShock 3, DualShock 4, and DualSense PS5 (USB & Bluetooth) with automatic L2/R2 rest-baseline trigger calibration.
- **RawInput Hardware Deduplication (`GetRawInputDeviceList` / `GetRawInputDeviceInfoA`):** Detects Microsoft `"IG_"` XInput HID interfaces so no physical Xbox or DS4Windows pad can register simultaneously in XInput and `winmm` or leak between P1 and P2.
- Throttled 1000 ms USB scan interval (zero stalls on empty slots), 180Hz-safe cached UI button state, and physical Numpad scancode tracking (`0x47..0x53`, `0x37`) immune to NumLock state.

### 8. Local sign-in and profiles (`split_signin.hpp`, `split_guest_profile.hpp`)
- Special Ops keeps the active profile. To change it, use X on the Split Screen sign-in page. The optional profile picker also offers creation and confirmed deletion under profile options.
- After joining, P2 can press X on their controller or F2 on the keyboard to select a profile. Y or F3 displays the local storage location for a signed-in P2.
- The profile store snapshots up to eight native files (main and groups 0_0, 0_5, 0_6, each with a backup). A journal protects switches and the native stats reader handles existing and empty profiles. It verifies the payloads before restoring them.
- From sign-in, Guest 2 plays with temporary progress. An explicitly selected P2 profile uses `players2/mw3ss_profiles/guest_<account>_<profile>.j2` and keeps XP separately from P1. Back up this file when moving the profile. Direct map launches keep the previous account-based behavior.
- The game batches guest saves every 15 seconds while playing. A forced exit may lose recent changes. A missing account or unreadable guest save allows temporary play without replacing the existing file.

---

## Verified Reference Binaries

All patch offsets are validated against the fixed-base (`0x400000`) x86 PE32 build of MW3 2011:

| Binary | Format | SHA-256 |
| --- | --- | --- |
| Stock `iw5sp.exe` | PE32 x86 (`0x400000`) | `91948eeeab3338f8855f8d03d26f9f0e934cbcd7f21d26b80211ed4c7d650397` |
| Stock `iw5mp.exe` | PE32 x86 (`0x400000`) | `741ea53ee4d2693f006383f23eeecbfc316447df16d713bc15921b0a1cb9f067` |
| Patched `iw5sp.exe` (`v1.0.0`) | PE32 x86 (`0x400000`) | `38c6b9fd00828c2217e4d11781a878b48ce4d96940cb225ebc75992045084d4d` |
| `MW3_Native_SplitScreen_Setup.exe` (`v1.0.0`) | PE32 x86 (subsystem `5.01`) | `6d29620a7338981242724d2088c2323632b0678f96903ca113e5f1571c13db7c` |

---

## Building from Source

### Prerequisites
- Windows, CMake and Ninja. The 1.0.0 release was built with LLVM-MinGW UCRT 20261020 (Clang 23.1.4), CMake 4.4.4 and Python 3.12.
- Python 3.11+ with `pefile` for building and `unicorn` for x86 regression tests (`pip install pefile unicorn`)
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

### 3. Build the controller module and installer

Run these commands in PowerShell from the repository root. The module build downloads checksum-verified SDL3 and Opus sources unless you pass local folders with `-Sdk` and `-Opus`. The player-facing installer needs no network connection. The full vector sources and baked textures are tracked in `assets/`. To regenerate them, use Node.js 22.2+ with [Xbox](assets/xbox/README.md) and [PlayStation](assets/playstation/README.md) build instructions.

```powershell
$stock = 'C:\Path\To\Stock\MW3\iw5sp.exe'
.\pads\build.ps1 -OutputDir .\staging\mw3-pads -Test
python .\test_split_player_context.py .\staging\iw5sp.exe
python .\test_split_runtime.py .\staging\iw5sp.exe
python .\installer\build_installer.py $stock .\staging\iw5sp.exe
python .\installer\test_installer.py .\MW3_Native_SplitScreen_Setup.exe $stock .\staging\mw3-pads
```

The release builder pins the verified game and module hashes. A different compiler or edited source can produce a different binary. Review and test such builds before updating the release hashes. The installer tests use temporary folders and avoid desktop shortcuts and Windows registration. Pass earlier setup files after the pads directory to test upgrades from those builds.

### Installer commands

| Command after the setup filename | Effect |
| --- | --- |
| `/S /D="C:\Path\To\MW3"` | Silent installation |
| `/UNINSTALL /S /D="C:\Path\To\MW3"` | Silent restore |
| `/LOCAL` with either command above | Limit shortcuts and uninstall operations to the selected folder, leaving registration and the desktop alone |
| `/LANG=es` | Choose es, en, pt, fr, de, it, ru, pl, tr, ja, ko or zh |

## Validation and remaining work

- The installed build passed the player-context and runtime checks. The installer suite covers fresh installation, repair, profile preservation, corrupt data, locked files, shortcut conflicts, upgrades and restoration.
- Virtual controllers cover two-player routing, haptics, lightbar, reconnects and Bluetooth packet handling. Physical DualSense and Edge wireless audio and haptics still need hardware validation.
- Additional Survival maps, simultaneous purchases, asymmetric Mission objectives, restarts and the campaign prototype need more live playtesting.
