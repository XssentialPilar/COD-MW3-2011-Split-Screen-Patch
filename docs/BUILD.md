# Build and verify the 1.2.5 installer

## Prerequisites
- Windows, CMake and Ninja. The release toolchain uses LLVM-MinGW UCRT 20261020 (Clang 23.1.4), CMake 4.4.4 and Python 3.12.
- Python 3.11+ with `pefile` for building and `unicorn` for x86 regression tests (`pip install pefile unicorn`)
- [LLVM-MinGW](https://github.com/mstorsjo/llvm-mingw) (`i686-w64-mingw32-clang++`, `i686-w64-mingw32-windres`, `ld.lld`) on `PATH`
- A clean copy of stock `iw5sp.exe` matching the [verified hash](../README.md#file-verification). Keep the original read-only.

- For the light installer, put the two approved translation sets under `staging/languages/english` and `staging/languages/spanish`. Each folder must contain 13 alternate text indexes and its matching glyph page. These files stay out of Git. No voice archives are required. See [language packaging](LANGUAGES.md#packing-the-light-installer).

## 1. Run Stock Inspection & Command Unit Tests
```powershell
python .\src\inspect_iw5.py "C:\Path\To\Stock\MW3"
i686-w64-mingw32-clang++ -std=c++20 -O2 -Wall -Wextra -Werror -static src/split_screen_check.cpp -o MW3.SplitScreenCheck.x86.exe -ld3d9 -luser32
.\MW3.SplitScreenCheck.x86.exe --commands-only
```

## 2. Build the Patched `iw5sp.exe` into an Isolated Staging Folder
```powershell
New-Item -ItemType Directory -Force .\staging | Out-Null
python .\src\build_input_test.py `
  "C:\Path\To\Stock\MW3\iw5sp.exe" `
  ".\staging\iw5sp.exe" `
  --command-queues --connection-state --client-state --two-player-probe `
  --interface-state --guard-interface-events --primary-hud-probe `
  --local-entities --view-state --target-state --second-command-probe `
  --pulse-after-spawn --render-probe --alternate-views --composite-views --specops-menu
```

## 3. Build the controller module and installer

Run these commands in PowerShell from the repository root. The module build downloads checksum-verified SDL3 and Opus sources unless you pass local folders with `-Sdk` and `-Opus`. The player-facing installer needs no network connection. The full vector sources and baked textures are tracked in `assets/`. To regenerate them, use Node.js 22.2+ with [Xbox](../assets/xbox/README.md) and [PlayStation](../assets/playstation/README.md) build instructions.

```powershell
$stock = 'C:\Path\To\Stock\MW3\iw5sp.exe'
.\pads\build.ps1 -OutputDir .\staging\mw3-pads -Test
python -m unittest discover -s tests -p test_languages.py
python .\tests\test_captions.py
python .\tests\test_split_player_context.py .\staging\iw5sp.exe
python .\tests\test_split_runtime.py .\staging\iw5sp.exe
python .\installer\build_installer.py $stock .\staging\iw5sp.exe
python .\installer\test_installer.py .\MW3_Native_SplitScreen_Setup.exe $stock .\staging\mw3-pads
python .\installer\package_release.py .\MW3_Native_SplitScreen_Setup.exe .\staging\mw3-pads
python .\installer\test_light.py .\MW3_Native_SplitScreen_Setup.exe $stock .\staging\mw3-pads "PATH_TO_ENGLISH_GAME" "PATH_TO_SPANISH_GAME"
```

Version 1.2.5 updates the runtime and accepts verified upgrades from 1.2.0, 1.2.1, 1.2.2, 1.2.3 and 1.2.4. The release builder pins the game, module and translation hashes. A different compiler or edited source can produce a different binary. Review and test such builds before updating the release hashes. The installer tests use temporary folders and avoid desktop shortcuts and Windows registration. Pass earlier setup files after the pads directory to test upgrades from those builds.

## 4. Run the profile and rendering checks

Use an empty scratch directory for the profile test. It deliberately creates and modifies fixture files.

```powershell
$testDir = New-Item -ItemType Directory -Path (Join-Path $env:TEMP ([guid]::NewGuid().ToString()))
i686-w64-mingw32-clang++ -std=c++20 -O2 -static tests/test_split_profiles.cpp -o "$testDir\profiles.exe"
i686-w64-mingw32-clang++ -std=c++20 -O2 -static tests/test_split_render.cpp -o "$testDir\render.exe" -ld3d9 -luser32
Push-Location -LiteralPath $testDir.FullName
try {
    .\profiles.exe
    .\render.exe
} finally {
    Pop-Location
}
```

See the [language setup and offline build guide](LANGUAGES.md) for local media packaging and the two-base installer tests.

## Release boundaries

- Build from the current source and an original game file. A previous installer is only an optional upgrade fixture for the test suite.
- The setup builder verifies both controller atlases and pins the finished game and module hashes. It writes a compressed delta, the runtime components and all 28 compressed language resources.
- The package builder validates both text sets against the release manifest, checks the installer resources against the component list and compares every ZIP member to its input. Distribute the setup, versioned ZIP and SHA256SUMS.txt. Keep development builds and game files out of the downloads.
- Use [the player context map](PLAYER_CONTEXTS.md) for engine ownership and timing details.
