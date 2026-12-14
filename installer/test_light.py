"""Exercise both light downloads against single-language SP fixtures with no audio required."""

import argparse
from hashlib import sha256
from pathlib import Path
import shutil
from tempfile import TemporaryDirectory
from zipfile import ZipFile

from build_installer import PATCH_SHA256, STOCK_SHA256, VERSION, components
from language_bundle import BASES, CATALOG, text_entries, voice_index
from test_installer import resource, run


def fixture(path, lang, game, stock):
    zone = path/"zone"/lang
    zone.mkdir(parents=True)
    (path/"main").mkdir()
    shutil.copyfile(game/"zone"/lang/"code_post_gfx.ff", zone/"code_post_gfx.ff")
    shutil.copyfile(game/"localization.txt", path/"localization.txt")
    shutil.copyfile(stock, path/"iw5sp.exe")
    return path


def check_lang(target, lang):
    items = CATALOG[lang]["text"]
    assert len(items) == 14
    assert {f.name for f in target.glob("mw3ss_*.bin")} == {row[0] for row in items}
    for name, length, digest in items:
        data = (target/name).read_bytes()
        assert len(data) == length and sha256(data).hexdigest() == digest, name
    assert sha256((target/"iw5sp.exe").read_bytes()).hexdigest() == PATCH_SHA256
    assert sha256((target/"mw3_splitscreen_backup/iw5sp.exe").read_bytes()).hexdigest() == STOCK_SHA256


def verify(setup, stock, pads, en, es, previous=None):
    assert sha256(stock.read_bytes()).hexdigest() == STOCK_SHA256
    if previous:
        assert sha256(previous.read_bytes()).hexdigest() == (
            "ac7a1c77f6a14267179203447830d7138d518df30ee58ad5101bea454b71f1e1")
    with TemporaryDirectory() as folder:
        root = Path(folder)
        extracted = root/setup.name
        with ZipFile(setup.with_name(f"MW3_Native_SplitScreen_{VERSION}.zip")) as archive:
            assert archive.testzip() is None
            extracted.write_bytes(archive.read(setup.name))
        assert extracted.read_bytes() == setup.read_bytes()
        files = components(pads)
        for label, exe in (("EXE", setup), ("ZIP", extracted)):
            for i, (lang, game) in enumerate(zip(BASES, (en, es))):
                target = fixture(root/(label+" "+lang), lang, game, stock)
                main = target/"main"
                if label == "ZIP":
                    # A partial or unrelated voice set must not suppress text installation.
                    bank = CATALOG[BASES[1-i]]["banks"][0][0]
                    (main/bank).write_bytes(b"foreign bank")
                before = {p.name: p.read_bytes() for p in main.iterdir()}
                if previous and label == "ZIP":
                    run(previous, target)
                    assert not list(target.glob("mw3ss_*.bin"))
                    if i:
                        # Existing 1.2.0 voice-only index and matching ownership receipt.
                        name = "mw3ss_english.bin"
                        prior = voice_index(i)
                        (target/name).write_bytes(prior)
                        (target/"mw3_splitscreen_backup"/name).write_bytes(sha256(prior).digest())
                prefs = target/"players2/mw3ss_profiles/languages.cfg"
                prefs.parent.mkdir(parents=True, exist_ok=True)
                prefs.write_bytes(bytes([2, i, 0x22, i]))
                run(exe, target)
                check_lang(target, lang)
                for name, data in files.items():
                    assert (target/"mw3-pads"/name).read_bytes() == data, name
                assert {p.name: p.read_bytes() for p in main.iterdir()} == before
                if label == "EXE":
                    (target/"mw3ss_font.bin").unlink()
                    (target/"mw3ss_japanese.bin").unlink()
                    run(exe, target)
                    check_lang(target, lang)
                run(exe, target, "/UNINSTALL")
                assert (target/"iw5sp.exe").read_bytes() == stock.read_bytes()
                assert not list(target.glob("mw3ss_*.bin"))
                assert {p.name: p.read_bytes() for p in main.iterdir()} == before
                assert prefs.read_bytes() == bytes([2, i, 0x22, i])
                print("PASS:", label, lang, "patch, modules, 13 indexes, font, audio untouched and restore", flush=True)

        # Damage the last compressed text file after all previous files were staged.
        number, base, name, _, _ = list(text_entries())[-1]
        target = fixture(root/"corrupt text", BASES[base], (en, es)[base], stock)
        offset, _ = resource(setup, number)
        data = bytearray(setup.read_bytes())
        data[offset:offset+4] = b"\xff"*4
        bad = root/"bad.exe"
        bad.write_bytes(data)
        run(bad, target, expected=1)
        assert (target/"iw5sp.exe").read_bytes() == stock.read_bytes()
        assert not list(target.rglob("*.tmp")) and not list(target.rglob("*.bin"))
        assert not (target/"mw3-pads").exists()
        print("PASS: corrupt translation prevents partial changes", name, flush=True)


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    for name in ("setup", "stock", "pads", "en", "es"):
        cli.add_argument(name, type=Path)
    cli.add_argument("--previous", type=Path)
    verify(**vars(cli.parse_args()))
