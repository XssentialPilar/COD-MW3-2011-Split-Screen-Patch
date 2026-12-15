"""Exercise the runtime formatter directly, including optional staged media."""
import ctypes
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "src"))
from menu_languages import LOCALES

SOURCE = r"""
#include "split_caption_rules.hpp"
#include <cstring>
#ifdef _WIN32
#define API __declspec(dllexport)
#else
#define API
#endif
extern "C" API void cue(const char* input, unsigned locale, char* out) {
    char buffer[languages::subtitle::capacity];
    const bool ok=languages::subtitle::format(input,languages::Locale(locale),buffer);
    std::strcpy(out,ok ? buffer : input);
}
"""


def pairs(pack):
    data = pack.read_bytes()
    count, = struct.unpack_from("<I", data, 16)
    pool = 96 + count*16

    def string(offset):
        start = pool + offset
        return data[start:data.index(b"\0", start)]

    for i in range(count):
        key, source, target = struct.unpack_from("<III", data, 100+16*i)
        key = string(key)
        if key.startswith((b"SUBTITLE_", b"VIDSUBTITLES_")):
            yield key, string(source), string(target)


class Captions(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        windows = sys.platform == "win32"
        compiler = shutil.which("x86_64-w64-mingw32-clang++" if windows else "c++")
        if not compiler:
            raise unittest.SkipTest("A host C++ compiler is required")
        temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(temp.cleanup)
        path = Path(temp.name)
        library = path/("check.dll" if windows else "check.so")
        (path/"check.cpp").write_text(SOURCE, encoding="ascii")
        subprocess.run([compiler, "-std=c++20", "-O2", "-shared", "-static" if windows else "-fPIC",
                        "-I", str(ROOT/"src"), str(path/"check.cpp"), "-o", str(library)], check=True)
        lib = ctypes.CDLL(str(library))
        cls.check = lib.cue
        cls.check.argtypes = [ctypes.c_char_p, ctypes.c_uint, ctypes.c_char_p]
        cls.check.restype = None
        if windows:
            import _ctypes
            cls.addClassCleanup(_ctypes.FreeLibrary, lib._handle)

    def format(self, text, lang):
        result = ctypes.create_string_buffer(max(768, len(text)+1))
        self.check(text, LOCALES.index(lang), result)
        return result.value

    def test_language_rules(self):
        for lang in LOCALES:
            self.assertEqual(self.format(b"  ^2Sam:  ^7Test  ,  2.5.\t ", lang), b"^2Sam: ^7Test, 2.5.")
        examples = (
            ("english", b"wait,please ! i can't.", b"Wait, please! I can't."),
            ("british", b"Fine.  armour ready.", b"Fine. Armour ready."),
            ("spanish", b"estamos listos ?  s\xed !", b"\xbfEstamos listos? \xa1S\xed!"),
            ("spanish", b"^2Ana: ^\xbf  qu\xe9  hora es ?", b"^2Ana: ^7\xbfQu\xe9 hora es?"),
            ("spanish", b"\xa1Ya estamos\nen casa!", b"\xa1Ya estamos\nen casa!"),
            ("french", b"Nous :  14:30?!", b"Nous : 14:30 ?!"),
            ("english", b"Names: [{+use}]  %s   &&1", b"Names: [{+use}] %s &&1"),
            ("english", b"iPhone  5.1,  U.S.A.", b"iPhone 5.1, U.S.A."),
            ("english", b"First.\r\n  \nNext.", b"First.\nNext."),
            ("english", b"^2Name: ^7", b"^2Name: ^7"),
            ("english", b" " * 8, b" " * 8),
            ("english", b"long " * 200, b"long " * 200),
        )
        for lang, src, expected in examples:
            self.assertEqual(self.format(src, lang), expected)
            self.assertEqual(self.format(expected, lang), expected)

    def test_balance(self):
        src = b"^2Sam: ^7I can see the shoreline, but we still have a long way to go."
        result = self.format(src, "english")
        self.assertEqual(result.count(b"\n"), 1)
        self.assertEqual(result.replace(b"\n", b" "), src)
        self.assertIn(b",\n", result)
        for lang in ("russian", "japanese", "polish", "thai", "czech", "korean", "chinese", "taiwanese"):
            run = b"\x81\x81\x82\x80"
            text = b" ".join([run]*16)
            self.assertEqual(self.format(text, lang).split(), [run]*16)

    def test_staged_dialogue(self):
        root = ROOT/"staging/languages"
        if not root.exists():
            self.skipTest("Optional staged translation indexes are absent")
        total = changed = 0
        seen = set()
        tags = re.compile(rb"\^\d|&&\d+|\[\{[^]]+\}\]|%[dsif]")
        for base in ("english", "spanish"):
            for pack in sorted((root/base).glob("mw3ss_*.bin")):
                lang = pack.stem[6:]
                if lang == "font":
                    continue
                for key, source, target in pairs(pack):
                    for locale, src in ((base, source), (lang, target)):
                        if locale == base:
                            if (base, key, src) in seen:
                                continue
                            seen.add((base, key, src))
                        total += 1
                        out = self.format(src, locale)
                        if out == src:
                            continue
                        changed += 1
                        self.assertEqual(self.format(out, locale), out, key)
                        self.assertEqual(out.strip(), out, key)
                        self.assertNotRegex(out, rb"  |\n[ \n!?,:;]| \n|\^7\n|\^7$", key)
                        # A Spanish source entry has a bare speaker reset.
                        if locale == "spanish":
                            src = src.replace(b": ^Vamos", b": ^7Vamos")
                            out = out.replace(b"\xbf", b"").replace(b"\xa1", b"")
                            src = src.replace(b"\xbf", b"").replace(b"\xa1", b"")
                        self.assertEqual(tags.findall(src), tags.findall(out), key)
                        self.assertEqual(b"".join(src.lower().split()), b"".join(out.lower().split()), key)
        self.assertGreater(total, 0)
        print(f"Checked {total} source and translated cues, {changed} formatted")


if __name__ == "__main__":
    unittest.main()
