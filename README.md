# MW3 Native Split Screen · 1.1.0

Play *Call of Duty: Modern Warfare 3* (2011) with a second player on one Windows PC. Both players share a match, with separate cameras, controls, HUDs and Survival balances.

**[Download the Windows installer](https://github.com/XssentialPilar/COD-MW3-2011-Split-Screen-Patch/releases/download/v1.1.0/MW3_Native_SplitScreen_Setup.exe)** · [Offline ZIP](https://github.com/XssentialPilar/COD-MW3-2011-Split-Screen-Patch/releases/download/v1.1.0/MW3_Native_SplitScreen_1.1.0.zip) · [SHA-256 checksums](https://github.com/XssentialPilar/COD-MW3-2011-Split-Screen-Patch/releases/download/v1.1.0/SHA256SUMS.txt) · [Release notes](docs/releases/v1.1.0.md)

![Player 1 sees the teammate by the café while Player 2 looks across the Resistance courtyard](docs/images/resistance-team-graded.png)

*Survival on Resistance. Player 1 is on top. Player 2 is below.* [Original 1080p capture](docs/images/resistance-team.png)

## Install or upgrade

1. Close MW3. Back up your `players2` folder and keep the existing `mw3_splitscreen_backup` directory. You need the [supported PC executable](#file-verification) and the original game content.
2. Run **MW3_Native_SplitScreen_Setup.exe** and select the folder containing `iw5sp.exe`, `main` and `zone`. The ZIP contains the same installer plus English guides and license notices. Choose either download.
3. Open **Special Ops → Split Screen** with Player 1's device. Join with **Tab**, **A** or **Cross** on the second device. Choose a profile before continuing to the mode and map. The direct Resistance shortcut skips sign-in.

You can install over v1.0.0 with a valid original backup. Setup applies the new patch to the verified original and checks the result. It preserves profiles, saves and an existing `mw3-pads/pads.ini`. If setup rejects the executable or backup, verify the original game files before retrying.

**To remove the mod**, close MW3 and run `MW3_SplitScreen_Uninstall.exe` from the game folder or use the Windows uninstall entry. Without an installed uninstaller, use the [setup command](#installer-commands). Restoration requires the verified backup.

## What's new in 1.1.0

### Player 2 can return with a name and a profile

| Choose a local profile | Customize Player 2 |
| --- | --- |
| ![Player 2 profile selection with separate progress](docs/images/profile.png) | ![Player 2 name and Delta Bravo selection](docs/images/identity.png) |

- On the sign-in screen, press **F2**, **X** on Xbox or **Square** on PlayStation with Player 2. Cycle through **Change profile**. Additional profiles can be created in the host profile menu. **Guest 2** is temporary.
- Open **Name and soldier**. Type up to 15 characters or choose a character with D-pad Left and Right. **X / Square** adds it and **Y / Triangle** deletes it. Choose **Accept**, then confirm the first row of the profile panel.
- The last selection, alias and soldier are remembered for saved local profiles. Special Ops shows the chosen name. An empty alias falls back to the profile name. **Delta Alpha** and **Delta Bravo** depend on the models available on the map. Campaign keeps story names.
- P2 progress uses a separate file even when both players choose the same profile. Changed progress is saved about every five seconds during play and when entering pause. Exit normally to avoid losing recent progress. If storage is unavailable, the session may be temporary.

### Controller settings and HUD

**Options → Controls** puts **Vibration**, **P1 sensitivity** and **P2 sensitivity** together. Adjust either player's look speed from **1 to 10**. Level **5** is the default. Vibration has one switch, with effects sent separately to each controller. Hardware-specific settings appear on supported devices.

| Player 1 changes stance | Player 2 keeps the D-pad |
| --- | --- |
| ![Stance icon in the upper player's compass](docs/images/stance.png) | ![Controller D-pad centered in the lower player's compass](docs/images/compass.png) |

The stance indicator temporarily takes the D-pad's place as a player crouches, goes prone or stands. The icon fades back independently in each view. The HUD uses uniform scaling and each viewport's safe area. Menu hit tests follow the corrected layout. Alignment tests cover 4:3, 5:4, 16:10, 16:9, 3440 × 1440, 5120 × 1440 and an odd viewport height.

Player 2 now has independent timers for challenges, performance, unlocks and shop notifications. Late HUD events can appear when the view becomes ready, while expired events are discarded.

### Campaign preview · Black Tuesday

![Two independent perspectives during the opening street sequence in Black Tuesday](docs/images/black-tuesday-graded.png)

*Black Tuesday, shortly after control returns to the players.* [Original 1080p capture](docs/images/black-tuesday.png)

Choose **Campaign → Split Screen → Black Tuesday**. This preview checks the floor, available space and path before placing P2. It keeps the selected teammate through normal play, respects scripted camera sequences and avoids repositioning a restored player at a checkpoint. Head, equipment and upper-body pose handling have also been revised. Campaign progress stays separate from the P2 Special Ops bank.

**Only Black Tuesday is included in the campaign preview.** The opening was captured in game. Full mission completion, all checkpoints, scripted events and model combinations still need playtesting.

## Modes and controls

| Mode | What to expect |
| --- | --- |
| Survival | Shared waves and enemy count. Individual balances, challenges and shop panels. One player can move while the other browses. Resistance is the main live test map. |
| Special Ops Missions | Select base or installed downloadable content, then choose an operation and difficulty for each player. Mission-specific objectives still need wider testing. |
| Chaos | Availability follows the base game's content check. |
| Campaign | Experimental local play on Black Tuesday. |

![Both players looking across the square on Resistance](docs/images/resistance-square-graded.png)

*Two players moving through the same square.* [Original 1080p capture](docs/images/resistance-square.png)

| Player 1 opens Split Screen with | Player 2 joins with | Player 2 uses |
| --- | --- | --- |
| Controller | A or Cross on another controller | Second controller |
| Keyboard and mouse | A or Cross | Controller |
| Controller | Tab | Native PC bindings and mouse |
| Keyboard and mouse | Tab | Shared keyboard, number pad and arrows |

**Sign-in and pause.** Backspace leaves the P2 slot. F3 opens storage when available. X and Y on the keyboard open host options. G or F1 opens the operation summary where available. Start, Options or Esc pauses. Shared-keyboard P2 uses number pad Enter. The pause screen shows the rank and XP of the player who opened it.

**Shared keyboard.** Use number pad 8 / 2 / 4 / 6 to move and the arrow keys to look. Number pad 5 interacts, 0 jumps, 1 changes stance and divide readies up. In a shop, use arrows to navigate, 5 to select and 0 to go back. See the [full control list](installer/Guia.txt), [controller guide](pads/README.md) and [PlayStation prompts](assets/playstation/README.md).

## Package and compatibility

- The offline installer includes the game patch, both controller atlases, MW3Pads with Opus, SDL3, default settings, documentation and notices. `mw3-pads/Prompts-HD.zip` has 99 Xbox and 136 PlayStation icons. Leave it packed. Runtime textures are embedded.
- Setup defaults to English and retains 12 selectable languages. Custom mod menus are in English. Original game text and voice assets follow your installed game language.
- Back up all of `players2` when moving profiles. Under `mw3ss_profiles`, `.j2` files hold P2 progress, `.j2ui` stores identity choices and `sticks.cfg` stores sensitivity. Keep account data and device logs private.
- Online play and `iw5mp.exe` are outside the patch. Concurrent purchases on real hardware, additional maps and advanced DualSense and Edge Bluetooth audio and haptics still need verification.

### File verification

| File | SHA-256 |
| --- | --- |
| Original `iw5sp.exe` | `91948eeeab3338f8855f8d03d26f9f0e934cbcd7f21d26b80211ed4c7d650397` |
| Patched `iw5sp.exe` | `e8b91b0b426f70794aed81db4080d865312da24a9861de0b0d89323e3874e55c` |
| Windows setup | `3712287d5819a54656e55e8721b830af6949242dfbb379eb7116f49a69b97133` |
| Offline ZIP | `09ddc6b03fcb806308148429c9024bb248a2c46fe70b2398bbac3e0d8038febe` |

Check a download with `Get-FileHash -Algorithm SHA256 .\MW3_Native_SplitScreen_Setup.exe` in PowerShell.

### Installer commands

| Option | Effect |
| --- | --- |
| `/S /D="path to MW3"` | Silent installation |
| `/UNINSTALL /S /D="path to MW3"` | Silent restore |
| `/LOCAL` | Keep shortcut and uninstall changes inside the selected folder |
| `/LANG=en` | Select es, en, pt, fr, de, it, ru, pl, tr, ja, ko or zh |

## Source and testing

See [build and test instructions](docs/BUILD.md) and the [player context map](MAPA_CONTEXTO_JUGADORES.md). The source repository contains the patch builder, runtime code, controller module, prompt assets, setup sources and tests. The game executable, private profiles and development sessions are excluded.

**About the screenshots.** Both players received separate scripted controller inputs in a private capture build. Frames came directly from the game at 1920 × 1080 with 4× MSAA, high ambient occlusion, full texture detail and 16× anisotropic filtering requested. The gallery uses a hidden HUD for the wide shots and crops from actual menus and gameplay for UI details. The edits adjust tone, saturation and sharpness. The linked originals preserve both views. Capture and scripted input are disabled in the release.

This is an unofficial community mod. It requires your own compatible copy of the game.
