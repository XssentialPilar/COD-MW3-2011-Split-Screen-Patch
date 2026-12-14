# Light installer 1.2.1

[Download the Windows setup or offline ZIP](../README.md#install-or-upgrade) · [Release notes](../docs/releases/v1.2.1.md) · [Build and test](../docs/BUILD.md)

The EXE works on its own. The ZIP contains the identical EXE, guides, a setup checksum and license notices. Both install the split-screen patch, controller support and the language resources. Neither includes recorded dialogue, source files or a copy of the game.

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
| [Installer tests](test_installer.py) | Installation, upgrades, backups and restoration |
| [Light package tests](test_light.py) | EXE and ZIP on both bases, preservation of existing audio and rejection of corrupt translations |

The [offline controller guide](../pads/CONTROLLERS.md) ships as `Controllers.md` in the ZIP and `mw3-pads/Mandos.md` in the game folder.
