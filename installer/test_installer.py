"""Exercise the real x86 setup in disposable folders, without HKCU or desktop changes."""
import argparse
from hashlib import sha256
from pathlib import Path
import shutil
import subprocess
import tempfile
import zipfile
import zlib

import pefile

from build_installer import PATCH_SHA256, STOCK_SHA256, UPGRADE_FROM, components


def run(exe, folder, *flags, expected=0):
    cmd = [exe, "/S", "/LOCAL", "/LANG=en", f"/D={folder}", *flags]
    result = subprocess.run(cmd, timeout=300)
    assert result.returncode == expected, (exe.name, folder.name, result.returncode, expected)


def resource(path, number):
    with pefile.PE(str(path), fast_load=True) as pe:
        pe.parse_data_directories(directories=[pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_RESOURCE"]])
        rc = next(r for r in pe.DIRECTORY_ENTRY_RESOURCE.entries if r.id == 10)
        item = next(m for m in rc.directory.entries if m.id == number)
        data = item.directory.entries[0].data.struct
        return pe.get_offset_from_rva(data.OffsetToData), pe.get_data(data.OffsetToData, data.Size)


def previous_build(exe, stock):
    # Reconstruct old setups without running their global registration code.
    _, data = resource(exe, 101)
    delta = bytearray(zlib.decompress(data[80:], -15))
    for i, b in enumerate(stock.read_bytes()):
        delta[i] ^= b
    assert sha256(delta).hexdigest() in (*UPGRADE_FROM, PATCH_SHA256)
    return delta


def test(work, setup, stock, pads, previous):
    assert sha256(stock.read_bytes()).hexdigest() == STOCK_SHA256
    files = components(pads)

    def fixture(name):
        path = work / name
        (path / "main").mkdir(parents=True)
        (path / "zone").mkdir()
        shutil.copyfile(stock, path / "iw5sp.exe")
        return path

    def protect_dependencies(folder):
        # Only the game provides these libraries. Test with inert bytes so
        # checking their preservation never requires packaging a real DLL.
        originals = {folder / name: ("original " + name).encode("ascii")
                     for name in ("steam_api.dll", "binkw32.dll", "mss32.dll")}
        for path, data in originals.items():
            path.write_bytes(data)

        def check():
            for path, data in originals.items():
                assert path.is_file() and path.read_bytes() == data, path.name
        return check

    bad = fixture("Partial media")
    broken = work / "Incomplete.exe"
    shutil.copyfile(setup,broken)
    with broken.open("ab") as handle:
        handle.write(b"incomplete volume")
    run(broken,bad,expected=1)
    run(setup,bad,f"/AUDIO={work}",expected=1)
    assert (bad/"iw5sp.exe").read_bytes()==stock.read_bytes()
    assert not list(bad.rglob("*.tmp")) and not (bad/"mw3-pads").exists()
    print("PASS: truncated media and unsupported language import leave the stock game intact")

    target = fixture("Co-op test \u2713")
    check_dependencies = protect_dependencies(target)
    game = target / "iw5sp.exe"
    backup = target / "mw3_splitscreen_backup/iw5sp.exe"
    directory = target / "mw3-pads"
    uninstaller = target / "MW3_SplitScreen_Uninstall.exe"
    profile = target / "players2/mw3ss_profiles/guest_test.j2"
    profile.parent.mkdir(parents=True)
    profile.write_bytes(b"untouched")
    identity = profile.with_suffix(".j2ui")
    identity.write_bytes(b"profile identity")
    sticks = profile.parent / "sticks.cfg"
    sticks.write_bytes(b"controller settings")
    run(setup, target)
    check_dependencies()
    assert sha256(game.read_bytes()).hexdigest() == PATCH_SHA256
    assert backup.read_bytes() == stock.read_bytes()
    assert uninstaller.read_bytes() == setup.read_bytes()
    assert len(list(target.glob("*.lnk"))) == 2
    assert {f.name for f in directory.iterdir()} == files.keys()
    for name, data in files.items():
        assert (directory / name).read_bytes() == data, name
    with zipfile.ZipFile(directory / "Prompts-HD.zip") as icons:
        assert icons.testzip() is None
        assert sum("/HD/" in p for p in icons.namelist()) == 235
    print("PASS: complete offline install, component hashes, HD catalog, shortcuts, Unicode path")

    ini = directory / "pads.ini"
    ini.write_bytes(b"[Default]\r\nVibration=0\r\n")
    (directory / "SDL3.dll").unlink()
    run(setup, target)
    check_dependencies()
    assert (directory / "SDL3.dll").read_bytes() == files["SDL3.dll"]
    assert ini.read_bytes().endswith(b"Vibration=0\r\n") and profile.read_bytes() == b"untouched"
    assert backup.read_bytes() == stock.read_bytes()
    print("PASS: repair keeps settings, profiles and stock backup")
    backup.write_bytes(b"broken")
    run(setup, target, expected=1)
    run(uninstaller, target, expected=1)
    assert sha256(game.read_bytes()).hexdigest() == PATCH_SHA256 and uninstaller.exists()
    print("PASS: damaged backup blocks upgrade and uninstall")
    shutil.copyfile(stock, backup)
    run(uninstaller, target)
    check_dependencies()
    print("PASS: game libraries unchanged through install, repair and removal")
    assert not list(target.glob("*.lnk")) and game.read_bytes() == stock.read_bytes()
    assert ini.exists() and profile.read_bytes() == b"untouched"
    assert not (directory / "MW3Pads.dll").exists()
    assert identity.read_bytes() == b"profile identity" and sticks.read_bytes() == b"controller settings"
    print("PASS: standalone uninstall restores stock, preserves settings and profiles")

    wrong = fixture("Incompatible")
    (wrong / "iw5sp.exe").write_bytes(b"unknown")
    run(setup, wrong, expected=1)
    assert not (wrong / "mw3-pads").exists()
    (wrong / "mw3_splitscreen_backup").mkdir()
    shutil.copyfile(stock, wrong / "mw3_splitscreen_backup/iw5sp.exe")
    run(setup, wrong, expected=1)
    run(setup, wrong, "/UNINSTALL", expected=1)
    assert (wrong / "iw5sp.exe").read_bytes() == b"unknown"
    print("PASS: unrelated executable rejected with and without existing backup")

    target = fixture("Rollback")
    unrelated = target / "MW3 Split Screen (Menu).lnk"
    unrelated.write_bytes(b"keep existing link")
    module = target / "mw3-pads/MW3Pads.dll"
    module.parent.mkdir()
    module.write_bytes(b"local module")
    broken = work / "corrupt.exe"
    damaged = bytearray(setup.read_bytes())
    offset, data = resource(setup, 101 + len(files))
    damaged[offset + len(data) // 2] ^= 0x80
    broken.write_bytes(damaged)
    run(broken, target, expected=1)
    assert list(module.parent.iterdir()) == [module] and module.read_bytes() == b"local module"
    assert (target / "iw5sp.exe").read_bytes() == stock.read_bytes()
    print("PASS: corrupt last component prevents partial installation")
    with (target / "iw5sp.exe").open("rb"):
        run(setup, target, expected=1)
    assert list(module.parent.iterdir()) == [module] and module.read_bytes() == b"local module"
    assert not list(target.rglob("*.tmp"))
    print("PASS: locked game rolls back published files")
    run(setup, target)
    assert len(list(target.glob("*.lnk"))) == 3
    run(setup, target, "/UNINSTALL")
    assert module.read_bytes() == b"local module" and not (target / uninstaller.name).exists()
    assert list(target.glob("*.lnk")) == [unrelated] and unrelated.read_bytes() == b"keep existing link"
    print("PASS: unrelated same-name shortcut survives install and removal")
    print("PASS: setup restores pre-existing module and removes its uninstaller copy")

    for i, old in enumerate(previous):
        # Only execute pinned setups that implement the isolated test switch.
        version = {
            "a67dc949fc7e31051729407a62015ff6a061b90eb83b16c5b64ec034a7a91b09": "1.2.4",
            "f8c3b9b29685458c053e1e0966156b82a7e67f1612bc8ea0895d14a14a3b584d": "1.2.3",
            "203f3de9173d4a153724e1c3abcf5cb89fc9b8ffed50b8e62c5859dbdc40166e": "1.2.2",
            "488f06a78adabd3064122c52ddfaad6c39d5068a245c2ede39bc483dab34b35f": "1.2.1",
            "6d29620a7338981242724d2088c2323632b0678f96903ca113e5f1571c13db7c": "1.0.0",
            "3712287d5819a54656e55e8721b830af6949242dfbb379eb7116f49a69b97133": "1.1.0",
            "ac7a1c77f6a14267179203447830d7138d518df30ee58ad5101bea454b71f1e1": "1.2.0",
        }.get(sha256(old.read_bytes()).hexdigest())
        if version:
            live = fixture(f"Full upgrade {i}")
            check_dependencies = protect_dependencies(live)
            run(old, live)
            check_dependencies()
            config = live / "mw3-pads/pads.ini"
            config.write_bytes(b"[Controls]\r\nVibration=0\r\n")
            run(setup, live)
            check_dependencies()
            assert sha256((live / "iw5sp.exe").read_bytes()).hexdigest() == PATCH_SHA256
            assert (live / "mw3_splitscreen_backup/iw5sp.exe").read_bytes() == stock.read_bytes()
            assert config.read_bytes() == b"[Controls]\r\nVibration=0\r\n"
            for name, data in files.items():
                if name != "pads.ini":
                    assert (live / "mw3-pads" / name).read_bytes() == data, name
            assert len(list(live.glob("*.lnk"))) == 2
            run(setup, live, "/UNINSTALL")
            check_dependencies()
            assert (live / "iw5sp.exe").read_bytes() == stock.read_bytes()
            assert not list(live.glob("*.lnk"))
            print(f"PASS: full {version} install, upgrade, component refresh and restore")
        target = fixture(f"Upgrade {i}")
        saved = target / "mw3_splitscreen_backup"
        saved.mkdir()
        shutil.copyfile(stock, saved / "iw5sp.exe")
        (target / "iw5sp.exe").write_bytes(previous_build(old, stock))
        (saved / "splash.bmp").write_bytes(b"splash")
        (target / "logo.bmp").write_bytes(b"custom")
        run(setup, target)
        assert sha256((target / "iw5sp.exe").read_bytes()).hexdigest() == PATCH_SHA256
        assert (target / "splash.bmp").read_bytes() == b"splash"
        assert (target / "logo.bmp").read_bytes() == b"custom"
        run(setup, target, "/UNINSTALL")
        assert (target / "iw5sp.exe").read_bytes() == stock.read_bytes()
        print("PASS: upgrade and restore from", old.name)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("setup", type=Path)
    parser.add_argument("stock", type=Path)
    parser.add_argument("pads", type=Path)
    parser.add_argument("previous", type=Path, nargs="*")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as directory:
        test(Path(directory), args.setup.resolve(), args.stock, args.pads, args.previous)
