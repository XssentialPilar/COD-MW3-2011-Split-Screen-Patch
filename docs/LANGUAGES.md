# Languages in the SP client

Use **Options → Languages** in the main menu or during a mission. Select a row to advance or press left or right on the controller. Changing the interface leaves the captions and the voice setting alone. Both players share these settings. Use the existing subtitle switch to turn captions on or off.

The mod includes 14 interface variants. They cover English (US and UK), Spanish, Russian, French, German, Italian, Polish, Czech, Chinese (Simplified and Traditional), Japanese, Korean and Thai. The language names in the executable alone do not establish which assets are present. The engine's novelty text mode is excluded.

## What appears in the menu

* The client checks the installed base language and reads local language indexes at startup. A selector appears only if at least one alternate pack passes validation for that channel. Restart after adding or removing files.
* English and Spanish are the two native language sources verified for this SP build. A name marked **(MT)** uses a local machine translation of game text. The UK variant uses the English text with spelling adjustments. The mod's own UI uses a separate translation catalogue. Generated translations need linguistic review.
* Only compatible, mounted dialogue archives unlock an additional voice choice. A text pack cannot add recorded voices. The choice applies to newly opened dialogue files. Existing playback, cached sounds, audio embedded in videos and text printed into images or movies may stay in the original language.
* Text lookups use the key and original value together. Cached movie captions use a complete cue match before wrapping. Unknown or ambiguous strings retain the source wording. The mod leaves the original localization files and the separate multiplayer executable untouched.
* Settings live in `players2/mw3ss_profiles/languages.cfg`. The client reads older preferences and falls back per channel when a previously selected language is missing. A star means the change applies only to the current session.

## Caption and interface layout in 1.2.5

The SP client formats resolved dialogue and video subtitles after matching their original keys and text. The rules apply in solo and split screen. They preserve timing, voice selection, speaker colors and input bindings. A formatted line stays in the same message. The original indexes and saved preferences remain unchanged.

The formatter trims stray spacing, preserves authored line breaks, and favors a nearby clause boundary when a medium-length cue fits on two lines. It leaves long paragraphs and unspaced runs to the engine. Language rules cover French punctuation spacing, simple Spanish opening signs, English pronouns and conservative sentence capitalization. Extended glyph pairs stay together. Ambiguous phrasing and translation accuracy still require a language review.

In 1.2.3, the Languages tab follows the other Options tabs, ahead of the right column. Up and Down navigate the available rows. Left and Right cycle the selected channel. Enter and a click advance it. Escape uses the original Options handler. The game and pause menus use separate row positions. The tab uses the same button and caption dimensions as its neighbors.

In 1.2.4, the sidebar uses the evaluated caption position for pointer tests. The selection bar, shadow and controller prompt use the focused button after the menu expressions run. The Languages tab follows the same rules as the other tabs.

In 1.2.5, Campaign uses each caption's evaluated position and the native highlight height to compute row boundaries. It converts cursor and row coordinates to pixels in the active placement. These calculations are independent of the caption language and length.

Menu text uses its measured advance. Compact labels use whole-pixel font heights when the screen scale is known. The final draw coordinates are rounded for unrotated text. Language labels reserve space for values and keep their full click targets. Mixed-script subtitles measure the speaker with the same native font used for drawing and the remaining text with the translation font.

Run `python tests/test_captions.py` with a host C++ compiler (x86_64 LLVM-MinGW on Windows). The corpus check uses the optional indexes under `staging/languages`. It checks repeated formatting, preserved text and tokens, and line breaks. The x86 runtime tests cover native lookups, width calculations and item bounds.

## Light installer 1.2.5

The EXE and the installer inside the ZIP carry the same game patch, translations, subtitles and glyph pages. Setup checks the base language and the SP zone before selecting the matching set. On a verified English or Spanish installation, it writes 13 alternate indexes and one glyph page to the game folder. The base game provides the remaining language. Other base languages have no matching text set in this release.

Leave the optional voice field empty to preserve installed sound files. The game checks mounted archives before showing the second voice option. To import English or Spanish audio from another local installation, select its **main** folder. An explicit import checks the original archives and stops on a missing or conflicting file. Text installation by itself requires no voice archives.

Running setup over 1.2.0 installs the missing translations. A verified voice-only index created by that installer can be replaced in place. Move conflicting custom indexes to a safe folder before updating. On removal, setup checks its receipts and file hashes to preserve original files and later edits.

## Packing the light installer

The two approved sets live in separate build directories named after the **base** language. The default locations are `staging/languages/english` and `staging/languages/spanish`. To use other locations, pass `--text EN_BASE ES_BASE` to the [installer builder](BUILD.md). Setup embeds compressed text resources 201 through 228. The packager inflates each one and compares its length and SHA-256 with [the manifest](../installer/languages.json). The build fails if a required input is missing. Keep the generated binary files out of source control.

The [light installer tests](../installer/test_light.py) exercise both downloads in temporary folders. Add `--previous PATH_TO_1_2_0_SETUP` to test the upgrade from the original light package. The following preparation steps are for maintainers creating new translation sets.

## Prepare local files

Use a private copy of the supported SP build with the native menu and composite views enabled. Close the game first. Keep the base `localization.txt` and fastfiles in place. For an additional voice pack, the corresponding original localized IWD files must be in the test copy's `main` directory under their original names.

With both verified language trees present in one installation, run the first command. For two installations, use the second command instead.

```powershell
python src/index_languages.py "PATH_TO_TEST_GAME"
python src/index_languages.py "PATH_TO_TEST_GAME" "PATH_TO_SECOND_GAME" --output "PATH_TO_TEST_GAME"
```

The indexer checks SP text anchors, zone coverage, WAV headers, CRCs and known audio samples. It refuses to overwrite a previous index. To add text after a voice-only import, build in a separate empty output directory. Save the previous index elsewhere before copying in the richer version. Rebuild the index when the base or alternate game assets change.

### Optional text packs

Use the English SP installation as the source, plus a local CTranslate2 NLLB model with its SentencePiece model. Inference requires CTranslate2 and SentencePiece. Pillow builds the private glyph page using Windows fonts. Keep these dependencies, the model and the resulting files outside the repository and observe the model and font licences.

```powershell
python src/prepare_text_packs.py "PATH_TO_TEST_GAME" "PATH_TO_ENGLISH_GAME" "PRIVATE_CACHE" "NEW_STAGING_FOLDER" --model "LOCAL_MODEL"
python -m unittest discover -s tests -p test_languages.py
```

The cache contains JSON lines with an English fragment and its translation. Review the output and correct translations there. To rebuild from the cache alone, omit `--model`. Use a new staging folder. Copy the translations and the matching `mw3ss_font.bin` together into the test game's root. A missing or mismatched font prevents the affected packs from being listed. The game needs neither Python nor an internet connection to play.

## Personal offline setup

A personal installer can hold both complete banks, the text for both possible base languages and the two matching font pages in one EXE. All 25 original archives must match the recorded digests. Prepare your own language files locally. Keep this installer separate from public downloads.

1. Put the two sets of original archives together in a private folder. Keep the original filenames. Keep the two original SP installations separate.
2. Create two empty directories for indexes. For an English base, run the indexer against English first and Spanish second, with the English index directory as the output. Reverse the arguments and output for the Spanish base.
3. Run the optional text preparation step twice. Use the corresponding base as the first argument, the English game as the second, and the same complete translation cache for both. Use the matching index directory as the output each time. Each directory should now contain 13 indexes and one font page.
4. From the repository root, follow the [build steps](BUILD.md) through the runtime and controller builds. Then run the commands below with your local paths. The builder checks the native bank metadata, text headers, checksums and glyph bindings. It rejects incomplete inputs. Choose a new output file for each build.

```powershell
$audio = "PATH_TO_BOTH_SETS_OF_IWDS"
$en = "PRIVATE_ENGLISH_INDEX_DIRECTORY"
$es = "PRIVATE_SPANISH_INDEX_DIRECTORY"
$personal = ".\dist\personal\Offline_EN_ES.exe"
python .\installer\build_installer.py $stock .\staging\iw5sp.exe --personal $audio $en $es --output $personal
```

Setup selects the text for the detected base and reads the audio in bounded blocks. The local uninstaller contains the light executable. It checks all destination files before committing the patch. Existing archives must match. For a different text revision, move the previous private indexes and font page to a safe folder first. The installer preserves profiles and game saves.

The personal build appends only the 25 audio archives to the light installer. Both variants use the same embedded text resources. The private test uses the light executable when the language sets match. For custom translations, extract the corresponding core up to the end of the last PE section. The test runs the installer inside disposable folders with local shortcuts and no registry changes.

```powershell
python .\installer\test_media.py .\MW3_Native_SplitScreen_Setup.exe $personal $stock $audio "PATH_TO_ENGLISH_GAME" "PATH_TO_SPANISH_GAME" --text $en $es
```

The release packager rejects appended volumes. Only the light installer, its ZIP and the checksums go in the public release. Keep personal installers with audio, raw game files, loose indexes, font sources and caches out of Git and release uploads.
