"""Run with python -m unittest discover -s tests -p test_languages.py. No game files required."""
import json
import tempfile
import unittest
from zipfile import ZipFile
import zlib

from pathlib import Path
import sys
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "src"))

from index_languages import (audio, coverage, discover, entries, FF, identify, read_zone, UI,
                             CAPTIONS, VOICE_SAMPLE)
from menu_languages import catalog, compile_catalog, LOCALES, ENGINE_IDS, label_limit
from prepare_text_packs import (Alphabet, ASSETS, glossary, names, parts,
                                TAGS, translate, WIDE)


class LanguageTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)

    def test_duplicate_key_and_invalid_glyph(self):
        catalog = self.root / "strings.json"
        row = ["Test"] * len(LOCALES)
        for rows in ([row] * 2, [row[:-1]], [["Test", "Ж", *row[2:]]],
                     [["Test", "a"*64, *row[2:]]]):
            catalog.write_text(json.dumps(rows))
            with self.assertRaises(ValueError):
                compile_catalog(catalog, self.root / "out.inc")

    def test_mod_catalog_and_extended_label_capacity(self):
        path = ASSETS / "languages.json"
        compile_catalog(path, self.root / "labels.inc")
        self.assertEqual(len(set(ENGINE_IDS)), 14)
        self.assertEqual(len(LOCALES), 14)
        self.assertNotIn(13, ENGINE_IDS)
        alpha = Alphabet()
        for row in catalog(path):
            for name, text in zip(LOCALES, row):
                if name in WIDE:
                    self.assertLessEqual(len(alpha.encode(text)), label_limit(row[0]))
        for name in names:
            menus, captions = glossary(name)
            self.assertTrue(menus["Options"] and captions["Move!"])
        for filename in ("menu_terms.json", "dialogue_terms.json"):
            for row in json.loads((ASSETS / filename).read_bytes()):
                self.assertEqual(len(row), 1 + len(names))
                self.assertTrue(all(row))

    def test_glyph_pair_boundaries(self):
        alpha = Alphabet()
        text = "".join(chr(0x4e00 + i) for i in range(5000))
        data = alpha.encode(text)
        self.assertEqual(len(data), 10000)
        self.assertEqual(data[254:258], b"\x81\xff\x82\x80")
        self.assertEqual(alpha.encode(text), data)
        with self.assertRaises(ValueError):
            alpha.encode("Ж")

    def test_caption_speaker_format_and_multiple_sentences(self):
        key = b"SUBTITLE_EXAMPLE"
        source = "^2Sam: ^7Hello!  Goodbye.\n^3[{+activate}]^7 &&1 %s"
        table = {"Hello!": "¡Hola!", "Goodbye.": "Adiós.", "Sam:": "Wrong"}
        actual = translate(key, source, table, "spanish")
        self.assertEqual(actual, "^2Sam: ^7¡Hola!  Adiós.\n^3[{+activate}]^7 &&1 %s")
        self.assertEqual(TAGS.findall(actual), TAGS.findall(source))
        self.assertEqual(parts(key, "Mr. Jones!"), ["Mr. Jones!"])
        for wrong in ("^6Stop", "⁇", "%s", "&&3", "a\0b", "[{+jump}]"):
            self.assertEqual(translate(key, "Hello", {"Hello": wrong}, "french"), "Hello")

    def test_same_installation_requires_real_content(self):
        zone = self.root / "zone" / "english"
        zone.mkdir(parents=True)
        file = zone / "code_post_gfx.ff"
        for lang in ("spanish", "english"):
            raw = bytes(60)
            keys = (b"MENU_OPTIONS_UPPER_CASE", b"MENU_AUDIO", b"MENU_VIDEO", b"MENU_CONTROLS")
            for key, value in zip(keys, UI[lang]):
                raw += b"\xff" * 8 + value + b"\0" + key + b"\0"
            raw = (len(raw)-44).to_bytes(4, "little") + raw[4:]
            file.write_bytes(FF + bytes(9) + zlib.compress(raw))
            found = [name for name, tables in discover(self.root, "spanish")]
            self.assertEqual(found, ["english"] if lang == "english" else [])
        file.write_bytes(file.read_bytes()[:-1])
        self.assertEqual(list(discover(self.root, "spanish")), [])

    def test_empty_and_renamed_bank(self):
        (self.root / "main").mkdir()
        archive = self.root / "main/localized_english_iw00.iwd"
        for content in (False, True):
            with ZipFile(archive, "w") as z:
                if content:
                    z.writestr(VOICE_SAMPLE, b"RIFF" + (36).to_bytes(4, "little") + b"WAVE" + bytes(32))
            self.assertEqual(audio(self.root, "english"), ({}, [0]*16))

    def test_truncated_zone_and_unresolved_reference(self):
        d = bytes(60) + b"\xff"*8 + b"Sound\0MENU_AUDIO\0" + b"\x01\0\0\x30" + b"\xff"*4 + b"MENU_OTHER\0"
        d = (len(d)-44).to_bytes(4, "little") + d[4:]
        self.assertEqual(dict(entries(d)), {b"MENU_AUDIO": b"Sound"})
        p = self.root / "test.ff"
        p.write_bytes(FF + bytes(9) + zlib.compress(d)[:-2])
        with self.assertRaises(ValueError):
            read_zone(p)

    def test_channel_identity_is_independent(self):
        a, b = CAPTIONS["english"]
        t = {"code_post_gfx.ff": dict(zip((b"MENU_OPTIONS_UPPER_CASE", b"MENU_AUDIO",
                                           b"MENU_VIDEO", b"MENU_CONTROLS"), UI["spanish"])),
             "ny_manhattan.ff": {b"SUBTITLE_MANHATTAN_SND_LEGIT15": a},
             "common.ff": {b"VIDSUBTITLES_CASTLE_CINE_VIDEO11_1": b}}
        self.assertEqual(identify("english", t), (False, True))
        self.assertEqual(identify("spanish", t), (True, False))
        self.assertFalse(coverage(t, t, True))
        self.assertFalse(coverage(t, t, False))


if __name__ == "__main__":
    unittest.main()
