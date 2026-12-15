# Player contexts and local co-op

These engineering notes cover the fixed-base x86 game build identified in the [README](../README.md#file-verification). Addresses and structure offsets are hexadecimal unless stated otherwise. For current entry points and layout calculations, use [the patch builder](../src/build_input_test.py) and [player bindings](../src/iw5_player_bindings.py). The original [development measurements](https://github.com/XssentialPilar/COD-MW3-2011-Split-Screen-Patch/blob/e891c19c44cac2a621d53697bda422ec07f84f90/MAPA_CONTEXTO_JUGADORES.md) remain available in the project history.

## Local clients

The PC executable places unrelated globals directly after single-client objects. Simply indexing a second row can overwrite other state. The patch reserves data in `.iw5in` and code in `.iw5pr`. The two logical clients share the world, simulation and asset database. Each retains its own input, command history, views, first-person animation state, HUD, effects and inventory.

### Reference layout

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

| Original range | Purpose and ownership |
| --- | --- |
| `96F098–9A7944` | Client object, length `388AC`. The initializer at `4F3CFD–4F3D09` clears it. The getter is at `4647A0`. |
| `96F098–96F0C4` | Snapshot pointers at `96F0B4/B8` and previous/current player state at `96F0BC/C0`. |
| `96F0C4–984B6C` | Two player state buffers, each `AD54` bytes. |
| `984B6C–984B88` | Flags, time and prediction. Presentation follows the active world. The last two words remain local. |
| `984B88–98F8DC` | First-person state. Validate the server entity's client number before copying state. |
| `98F8DC–9A7944` | Remaining client fields, including the entity pointer and view at `98F948`. |
| `A7606C–A76094` | Two hand records of `14` bytes per player with separate objects and animation trees. The game owns construction and destruction. |
| `A760F4` | Scene scratch pointer scoped to the current view. |
| `17BBEC0–17BCEC4` | The client object handle table expands from `1004` to `1008` bytes. P1 uses `800/801`, P2 uses `802/803`. The engine retains the model pool. |

## Admission and input

The Special Ops sign-in flow and explicit local split request control admission. Solo and online routes retain their original behavior. The campaign route requires local registration, a second player and exactly `sp_ny_manhattan`. Entering the main or solo menus clears the split request.

Each player has 64 commands of `40` bytes starting at `cl + 70` with the counter at `+1070`. Re-admission at `515FBC` discards pending P2 commands from a previous match while preserving the input assignment. At `44CA30`, publication uses the logical seat for sensitivity, selected items, view movement and pending input. The call at `44CADE` receives the corresponding view. The physical renderer queue stays under engine control at `4F7F70`.

Shared number pad bindings use scan codes independently of NumLock. Device ownership survives navigation and pause. A disconnect releases stale button states and feedback. A neutral command keeps the player's own selected item. See [input](../src/split_guest_input.cpp), [controller settings](../src/split_pad_controls.hpp) and [pause ownership](../src/split_pause.hpp).

## Presentation and movement

Each scene occupies its half-height viewport. A pair is presented once. P2 receives the extra row on odd heights. Multisampled surfaces require a complete resolve before the compositor copies the visible rows. Full-size post-processing allocations remain. Each listener contributes to the mixed output through [spatial audio](../src/split_spatial_audio.cpp).

The renderer projects local state at `4B9030` and writes the graphical pose at `430050`. It shows the teammate in the other view and excludes the camera owner. Skeleton translation from `refdef + 4C` must be consistent between the calculation at `433769` and the renderer at `4C17CC`. Camera position stays per view at `refdef + 18`.

Each player keeps four body poses. Interpolation uses the observing camera's presentation time with a 60 ms margin. Teleports, changed links and restarts break continuity. A local turn uses the most recent command relative to the one already simulated. Position uses bounded interpolation with endpoint velocities and a wrapped gait phase. The engine's real simulation clock is restored after presentation.

| Engine points | Local behavior |
| --- | --- |
| `458655` | Account for two passes per composition without changing the user's frame limit. |
| `4E62F0`, `575830` | Supply each view's own interval and prior time. Reset smoothing on pauses and discontinuities. |
| `42C87F`, `42C890` | Record a pose for one matching first-person draw. Validate time, command and movement mode. |
| `5786BA`, `64D796` | Render hands with the camera's timing and gait phase. Restore simulation state afterward. |
| `56B18D`, `5774C4` | Use the player's own visual transition fraction. Invalidate the history on object or continuity changes. |

### Camera effects at map entry

The positional events at `442D00` used a fixed local client index. The split path now starts the native event on both clients with the same world time. Each camera samples distance from its own origin. The bridge restores the active owner and P2 clock after dispatch. Local damage and camera feedback stay with the affected client.

A script can queue P2 blur before the presentation clock becomes valid. The first active camera tick anchors the pending duration. Cleanup clears guest effects even when a load ends before the first guest snapshot. Run `tests/test_split_player_context.py` against the built executable to check distance falloff, solo routing, early blur and teardown.

### First frame and local menus in 1.2.4

The visibility pass can run before P2 has a previous camera. With a valid projection and guest snapshot, it takes the viewport and projection from the current frame, computes the eye and axes from P2 and keeps the shared skeleton origin. The native vision update now advances the selected camera's tracks before drawing. The particle renderer uses that view's camera with the shared world simulation.

The guest snapshot backup leaves the last processed damage index unchanged until the native transition accepts the new event. A new session starts at the current index to avoid replaying old feedback. Personal shake requests and target projections follow their owner.

Survival store input computes placement from the bound player's half even outside a draw pass. During rendering, menu visibility for scripted HUD elements and overlays follows the owner of each store. Pause and solo keep the original checks.

The executable tests replay hit tests at (681, 433) and (1217, 459) on a 1920 × 1200 display. They also check odd heights, simultaneous stores, early vision transitions and guest damage across repeated backups. These tests emulate engine routines and do not validate final GPU output.

### Campaign pointer checks in 1.2.5

The Campaign menu draws its cursor in full viewport units and anchors its buttons to the safe area. The last painted placement identifies the coordinate system. Input reads its current scale on each event. Shared edges are rounded once to pixels and belong to the lower row. A new pointer position or a left click runs the native focus pass even when the previous hover sample has expired. Repeated samples at the same point leave keyboard and controller focus intact.

The x86 test submits pixel coordinates, records the cursor and highlight rectangles at the draw call, and checks which item reaches the native action dispatcher. It covers both placements at 11 resolutions, including near-boundary clicks, changes in safe area and a delayed click at (637, 285). GPU submission and the final actions are stubbed.

### Earlier Resistance measurements

These historical measurements describe specific diagnostic sessions. They are not performance guarantees for 1.2.0. The playable package excludes scripted test input and capture instrumentation.

| Measurement at 1920 × 1200 | Before | After |
| --- | --- | --- |
| Repeated teammate positions during continuous movement and turning | 79.1% and 79.0% | 0% in both views |
| Median interval between views of one player at a 60 fps cap | 32 ms | 16 ms |
| 95th percentile interval | 34.2 ms both | 17.8 ms and 18.0 ms |
| P1 angular delay over 30 ms | 1,157 of 1,157 | 0 of 1,100 |
| P2 angular delay over 30 ms | 1,156 of 1,156 | 0 of 1,101 |

A second diagnostic run recorded 21,593 compositions. No repeated XY positions were observed during 14,507 P1 and 6,011 P2 sustained movement intervals. One frame took 106 ms. Interpolation cannot eliminate CPU or GPU stalls.

The x86 timing replay used 3,060 timestamp pairs at constant speed and 20 Hz physics. Distance per frame divided by reference speed yields equivalent milliseconds.

| Metric | P1 before | P1 after | P2 before | P2 after |
| --- | ---: | ---: | ---: | ---: |
| Standard deviation of progress, ms | 1.901 | 1.477 | 1.911 | 1.469 |
| 95th percentile absolute interval error, ms | 4.447 | 3.898 | 3.811 | 3.710 |
| Mean speed in units per second | 190.000 | 190.000 | 190.000 | 190.004 |

## HUD, pause and shops

Each view has two private 108-byte placement structures. Safe areas and inverse hit tests use the same uniform scale. Outside a scoped draw the engine uses the original structures. [Compass drawing](../src/split_compass.hpp) follows the final on-screen arc. Each controller's stance indicator holds for up to 1,750 ms, then fades over 350 ms. The keyboard path retains the native timer.

P2 receives a private set of menu windows and transitions at map load. The interface counter at `+A38` publishes the list at `+38` after reconstruction. The priority byte at `menuData + D0` determines stacking. Pause blur stays on the main interface. Prompt graphics follow the active device without moving click targets.

The pause owner at `SPLIT_MENU_OWNER + 20` determines rank, XP and expression-cache ownership until resume. The shop mask uses bit 0 for P1 and bit 1 for P2. The guest's private shop stack routes navigation through `4D9850`. Closing consumes the button through release. Automated tests cover both opening the same shop and both close orders. Simultaneous purchases still require live verification.

## Progress and identity

- The host profile transaction safeguards the active main file and groups 0_0, 0_5 and 0_6 plus their backups. Profile switches validate a complete generation and keep a recovery journal.
- P2 loads an independent `2000`-byte bank keyed by local account and stable profile ID. A fresh bank copies only the first eight bytes of the schema. An explicit guest is temporary. The direct map route retains the active profile fallback.
- A checksummed `.j2ui` file stores aliases, soldier choices and the last selection. Progress lives in `.j2`. Invalid or inaccessible state must not overwrite existing records. [Guest persistence](../src/split_guest_profile.hpp) retries dirty records and checks identity before changing banks.
- Server state at `1E006C8 + player × 3E78` supplies XP, challenges and balances. Updates at `4DDAD5` and `4DEB8C` mark guest data for saving. Expressions at `6147EA` and `61491A` follow the drawing or shopping player. Entries at `617D21` and `617D8C` separate the generation, frame and result.
- P2 uses the UI clock for balance, challenge, performance, unlock and armory notifications. Late HUD fragments are consumed once. Wave and remaining enemy counts describe the shared match.

## Campaign preview

[Campaign handoff](../src/split_campaign.hpp) keeps script-owned actors and local players distinct. Wait for playable control, validate the floor and standing clearance, then check the path before transfer. Do not keep recentering the second player. When a mission retires an actor, release that reference without replacing the playable body. A restored checkpoint retains its existing player state. [Pose handling](../src/split_campaign_pose.cpp) scopes upper-body rotation and cached bones to the local player. A separate temporary bank keeps campaign state out of Special Ops saves.

See [build and test instructions](BUILD.md) for repeatable checks.
