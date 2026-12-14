"""End-to-end private media tests. Use disposable paths, no registry, no game launch."""
import argparse
from hashlib import file_digest, sha256
from pathlib import Path
import shutil
from tempfile import TemporaryDirectory

from language_bundle import BASES, CATALOG, entries, personal_text
from test_light import check_lang
from test_installer import run, PATCH_SHA256, STOCK_SHA256


def digest(path):
    with path.open("rb") as src:
        return file_digest(src, "sha256").hexdigest()


def verify(core, full, stock, source, en, es):
    assert digest(stock) == STOCK_SHA256
    with full.open("rb") as src:
        assert src.read(core.stat().st_size) == core.read_bytes()
        for i, kind, name, size, expected in entries():
            if kind != "banks":
                continue
            left, found = size, sha256()
            while left:
                block = src.read(min(1048576, left))
                assert block
                left -= len(block)
                found.update(block)
            assert found.hexdigest() == expected, name
        assert not src.read(1)
    print("PASS: complete offline installer contains only the verified light setup and 25 audio archives", flush=True)
    with TemporaryDirectory() as folder:
        root = Path(folder)
        for i, (lang, game) in enumerate(zip(BASES, (en, es))):
            test = root/lang
            main = test/"main"
            main.mkdir(parents=True)
            zone = test/"zone"/lang
            zone.mkdir(parents=True)
            shutil.copyfile(game/"zone"/lang/"code_post_gfx.ff",zone/"code_post_gfx.ff")
            shutil.copyfile(game/"localization.txt",test/"localization.txt")
            shutil.copyfile(stock,test/"iw5sp.exe")
            for name, _, _ in CATALOG[lang]["banks"]:
                shutil.copyfile(source/name,main/name)
            existing = {p.name for p in main.iterdir()}
            other = BASES[1-i]
            conflict = main/CATALOG[other]["banks"][0][0]
            conflict.write_bytes(b"pre-existing file")
            run(full,test,expected=1)
            assert digest(test/"iw5sp.exe")==STOCK_SHA256 and conflict.read_bytes()==b"pre-existing file"
            assert not list(test.rglob("*.tmp")) and not list(test.glob("mw3ss_*"))
            conflict.unlink()
            if not i:
                incomplete = root/"Incomplete audio"
                incomplete.mkdir()
                shutil.copyfile(source/conflict.name,incomplete/conflict.name)
                run(core,test,f"/AUDIO={incomplete}",expected=1)
                assert not conflict.exists() and not list(test.rglob("*.tmp"))
                assert digest(test/"iw5sp.exe")==STOCK_SHA256
                run(core,test,f"/AUDIO={source}")
                check_lang(test,lang)
                print("PASS: external Spanish audio import with the full set of translations", flush=True)
            if i:
                # Automatic detection must never claim previously present IWDs.
                for name, _, _ in CATALOG[other]["banks"]:
                    shutil.copyfile(source/name,main/name)
                run(core,test)
                check_lang(test,lang)
                run(core,test,"/UNINSTALL")
                assert len(list(main.iterdir()))==25
                for name, _, expected in CATALOG[other]["banks"]:
                    assert digest(main/name)==expected
                    (main/name).unlink()
                print("PASS: bilingual auto-detection preserves all pre-existing archives",flush=True)
            run(full,test)
            assert digest(test/"iw5sp.exe")==PATCH_SHA256
            assert (test/"MW3_SplitScreen_Uninstall.exe").read_bytes()==core.read_bytes()
            for base, kind, name, size, expected in entries():
                if kind=="text" and base!=i:
                    continue
                path = (main if kind=="banks" else test)/name
                assert path.stat().st_size==size and digest(path)==expected,name
            assert len(list(test.glob("mw3ss_*.bin")))==14
            assert len(list(main.iterdir()))==25
            print("PASS:", lang,"base, both banks, 13 indexes, matching font, compact uninstaller",flush=True)
            if i:
                keep = test/"mw3ss_british.bin"
                keep.write_bytes(b"user replacement")
            run(core,test,"/UNINSTALL")
            assert digest(test/"iw5sp.exe")==STOCK_SHA256
            assert {p.name for p in main.iterdir()}==existing
            for name, _, expected in CATALOG[lang]["banks"]:
                assert digest(main/name)==expected
            assert list(test.glob("mw3ss_*.bin"))==([keep] if i else [])
            assert not i or keep.read_bytes()==b"user replacement"
            print("PASS:",lang,"rollback, uninstall, original banks and user changes preserved",flush=True)


if __name__=="__main__":
    cli=argparse.ArgumentParser(description=__doc__)
    for key in ("core","full","stock","source","en","es"):
        cli.add_argument(key,type=Path)
    cli.add_argument("--text", type=Path, nargs=2, help="Personal EN_BASE and ES_BASE index directories")
    args = vars(cli.parse_args())
    cache = args.pop("text")
    if cache:
        personal_text(*cache)
    verify(**args)
