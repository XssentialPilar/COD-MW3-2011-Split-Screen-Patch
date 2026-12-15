# Light installer 1.2.5

[Latest published setup and ZIP](../README.md#install-or-upgrade) · [1.2.5 release notes](../docs/releases/v1.2.5.md) · [Build and test](../docs/BUILD.md)

The EXE works on its own. The ZIP contains the identical EXE, guides, a setup checksum and license notices. Both install the split-screen patch, controller support and the language resources. Neither includes recorded dialogue, source files or a copy of the game.

## Campaign menu in 1.2.5

The Campaign menu uses the same viewport and safe area for the pointer, selection bar and click targets. Each boundary pixel belongs to one row. A click refreshes focus before the game chooses an action. A stationary mouse leaves keyboard and controller selection alone.

## Changes in 1.2.4

In Campaign, Special Ops and Options, the selection bar, shadow and controller prompt follow the focused button. Survival stores use each player's viewport for mouse input, even between render passes. Opening a store hides menu-sensitive HUD elements only in that player's view.

The second camera now uses its own position during the first visibility pass when a valid projection is available. Map vision transitions, damage feedback and camera shake use the active player's state. The two views continue to share world particles.

## Menu fixes in 1.2.3

This build updates hit testing in Campaign and Special Ops, keeps the selection aligned when player two joins or leaves, and centers the keyboard and controller hints. Languages now uses native menu key events. A diagonal stick movement sends one direction per step. Confirming a choice takes priority over movement in the same sample.

## If Windows reports a missing game DLL

Both the original and patched SP executable depend on the game's 32-bit libraries. Check that the shortcut starts `iw5sp.exe` in the main game folder. If `steam_api.dll`, `binkw32.dll` or `mss32.dll` is missing, restore the matching file from a trusted backup of that installation or repair the base game through its distributor. Keep the original backup and player data before a full repair. If the repair replaces the modded executable, rerun setup after confirming that the base game starts.

The mod installer leaves these files in place during upgrades, repairs and removal. It does not distribute replacement game libraries.

## How language installation works

1. Setup checks the original SP executable or a recognized upgrade with a verified backup.
2. On a supported English or Spanish base, setup selects the matching set of 13 alternate text indexes and one font page. The game supplies the base language. The optional voice field can stay empty.
3. After setup, start the game and open **Options → Languages**. Interface and subtitles have separate selectors. A second voice choice requires matching local audio archives.

See the [language guide](../docs/LANGUAGES.md) for supported variants, audio import and how to handle a conflicting custom index.

## Release checks

| Check | What it covers |
| --- | --- |
| [Builder](build_installer.py) and [language manifest](languages.json) | Game patch, controller files, both language sets and expected hashes |
| [Package validation](package_release.py) | Setup resources, ZIP contents and checksums. Rejects appended audio volumes |
| [Installer tests](test_installer.py) | Installation, upgrades, preservation of game libraries, backups and restoration |
| [Light package tests](test_light.py) | EXE and ZIP on both bases, preservation of existing audio and rejection of corrupt translations |

The [offline controller guide](../pads/CONTROLLERS.md) ships as `Controllers.md` in the ZIP and `mw3-pads/Mandos.md` in the game folder.
