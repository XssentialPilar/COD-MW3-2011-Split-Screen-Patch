# Languages in the SP client

Use **Options → Languages** in the main menu or during a mission. Select a row to advance or press left or right on the controller. Changing the interface leaves the captions and the voice setting alone. Both players share these settings. Use the existing subtitle switch to turn captions on or off.

The mod includes 14 interface variants. They cover English (US and UK), Spanish, Russian, French, German, Italian, Polish, Czech, Chinese (Simplified and Traditional), Japanese, Korean and Thai. The language names in the executable alone do not establish which assets are present. The engine's novelty text mode is excluded.

## What appears in the menu

* The client checks the installed base language and reads local language indexes at startup. A selector appears only if at least one alternate pack passes validation for that channel. Restart after adding or removing files.
* English and Spanish are the two native language sources verified for this SP build. A name marked **(MT)** uses a local machine translation of game text. The UK variant uses the English text with spelling adjustments. The mod's own UI uses a separate translation catalogue. Generated translations need linguistic review.
* Only compatible, mounted dialogue archives unlock an additional voice choice. A text pack cannot add recorded voices. The choice applies to newly opened dialogue files. Existing playback, cached sounds, audio embedded in videos and text printed into images or movies may stay in the original language.
* Text lookups use the key and original value together. Cached movie captions use a complete cue match before wrapping. Unknown or ambiguous strings retain the source wording. The mod leaves the original localization files and the separate multiplayer executable untouched.
* Settings live in `players2/mw3ss_profiles/languages.cfg`. The client reads older preferences and falls back per channel when a previously selected language is missing. A star means the change applies only to the current session.

## Import voices in the public installer

On the game folder page, select the target installation first. Choose the other language’s **main** folder in the optional voice field. You can leave it empty if you have both sets installed or only want the core mod. Setup validates the base language, the SP zone and the archive hashes before offering the alternative. It checks 12 English and 13 Spanish files, including the small placeholder archives. For an explicit import, a conflict or incomplete set stops installation before the executable is changed. The source installation is read only.

When both sets are verified, setup can create a voice-only index. It leaves matching existing assets alone. On removal it uses file receipts and hashes to preserve originals and later edits. The public package contains the translated mod menu catalogue and the importer. The original voices, game text tables and glyph pages are local inputs.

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

Setup selects the text for the detected base, reads the audio in bounded blocks and keeps the uninstaller small. It checks all destination files before committing the patch. Existing archives must match. For a different text revision, move the previous private indexes and font page to a safe folder first. The installer preserves profiles and game saves.

The private test uses the public core when its language manifest matches the chosen build. For custom translations, extract the corresponding core up to the end of the last PE section. The test runs the installer inside disposable folders with local shortcuts and no registry changes.

```powershell
python .\installer\test_media.py .\MW3_Native_SplitScreen_Setup.exe $personal $stock $audio "PATH_TO_ENGLISH_GAME" "PATH_TO_SPANISH_GAME" --text $en $es
```

The release packager rejects appended volumes. Keep personal installers, generated translations, local fonts, audio and caches out of Git and public releases.
