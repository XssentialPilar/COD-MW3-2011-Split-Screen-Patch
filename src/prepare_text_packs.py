"""Prepare optional local SP text packs. No game text is sent to a service."""
import argparse
import json
import os
import re
import struct
import unicodedata
from pathlib import Path

from index_languages import SUB, collect, digest, identify, serialize
from menu_languages import LOCALES, catalog, label_limit

ASSETS = Path(__file__).resolve().parents[1] / "assets"
names=dict(french="fra_Latn",german="deu_Latn",italian="ita_Latn",russian="rus_Cyrl",polish="pol_Latn",czech="ces_Latn",japanese="jpn_Jpan",korean="kor_Hang",chinese="zho_Hans",taiwanese="zho_Hant",thai="tha_Thai")
WIDE = frozenset(("russian", "polish", "czech", "chinese", "taiwanese", "japanese", "korean", "thai"))
TAGS = re.compile(r"(\^\d|&&\d+|\[\{[^\]]+\}\]|%\d*\.?\d*[sdif]|\n|\r|™)")
SENTENCES = re.compile(r"(?<!\b[A-Z]\.)(?<!\bMr\.)(?<!\bDr\.)(?<=[.!?])(\s{2,}| +(?=[A-Z]))")
LITERAL = re.compile(r"(?:[A-Za-z0-9_+]+_[A-Za-z0-9_]+|(?:F|MW|P|MP)\d+|ESC|CTRL|ALT|SHIFT|TAB|"
                     r"Xbox|PlayStation|MW3|DLC|HUD|USB|CPU|GPU|LAN|FPS|HDMI|STEAM|Infinity Ward|"
                     r"Sledgehammer Games|Activision|Treyarch)")


def parts(key, value):
    # A subtitle cue often contains multiple sentences. Keep every pause
    # and prevent an early end token from dropping the rest of the cue.
    parts = TAGS.split(value)
    if not key.startswith(SUB):
        return parts
    return [piece for i, part in enumerate(parts)
            for piece in ([part] if i % 2 else SENTENCES.split(part))]


def fragments(english):
    for table in english.values():
        for key, raw in table.items():
            if key.startswith((b"CREDIT_", b"WEAPON_")):
                continue
            value = raw.decode("cp1252", "replace")
            if key.startswith(SUB):
                value = value.split("^7", 1)[-1]
            for text in parts(key, value)[::2]:
                text = text.strip()
                if re.search("[A-Za-z]{2}", text) and not LITERAL.fullmatch(text):
                    yield text


def infer(english, model_dir, folder):
    import ctranslate2 as ct
    import sentencepiece as sp
    model = ct.Translator(str(model_dir), device="auto", compute_type="auto")
    tok = sp.SentencePieceProcessor(model_file=str(model_dir/"sentencepiece.bpe.model"))
    tokens = {s: ["eng_Latn", *tok.encode(s.capitalize() if s.isupper() and len(s)>3 else s,
                                          out_type=str), "</s>"] for s in set(fragments(english))}
    for name, lang in names.items():
        log = folder / (name+".jsonl")
        done = {k for k, v in read_cache(log).items() if usable(k, v)}
        todo = sorted(tokens.keys()-done, key=lambda s: (len(tokens[s]), s))
        with log.open("a", encoding="utf8") as f:
            for i in range(0, len(todo), 144):
                batch = todo[i:i+144]
                results = model.translate_batch([tokens[k] for k in batch],
                    target_prefix=[[lang]]*len(batch), beam_size=3, disable_unk=True,
                    max_decoding_length=16+int(len(tokens[batch[-1]])*2.1), no_repeat_ngram_size=4)
                for s, out in zip(batch, results):
                    v = tok.decode(out.hypotheses[0][1:]).strip()
                    f.write(json.dumps([s, v], ensure_ascii=False)+"\n")
                f.flush()


def read_cache(log):
    return dict(json.loads(x) for x in log.read_text(encoding="utf8").splitlines()) if log.exists() else {}


def glossary(lang):
    # Short responses and acknowledgements have different meanings in
    # dialogue and in menu prompts. Keep their dictionaries independent.
    column = list(names).index(lang) + 1
    prompts, dialogue = {}, {}
    for row in json.loads((ASSETS/"menu_terms.json").read_bytes()):
        prompts[row[0]] = row[column]
        prompts[row[0].upper()] = row[column].upper()
    for row in json.loads((ASSETS/"dialogue_terms.json").read_bytes()):
        for phrase in row[0]:
            dialogue[phrase] = row[column]
    return prompts, dialogue


def usable(source, text):
    return (bool(text) and len(text) <= max(24, len(source)*3)
            and not TAGS.search(text)
            and not re.search(r"[\x00-\x1f^⁇�]|(.{3,})\1\1", text))


def translate(key, source, table, lang):
    # Retain actor names and engine formatting, including the precise order
    # of binding placeholders. Never feed them to the translation model.
    prefix, sep, tail = source.partition("^7") if key.startswith(SUB) else ("", "", source)
    if not sep:
        prefix, tail = "", source
    pieces = parts(key, tail)
    for i in range(0, len(pieces), 2):
        s = pieces[i].strip()
        if not s or LITERAL.fullmatch(s):
            continue
        if lang == "british":
            v = re.sub(r"\b(color|armor|honor|center|customize|defense|behavior)(s?)\b",
                       lambda m: {"color":"colour", "armor":"armour", "honor":"honour",
                                  "center":"centre", "customize":"customise", "defense":"defence",
                                  "behavior":"behaviour"}[m[1].lower()]+m[2], s, flags=re.I)
            if s.istitle(): v = v.title()
        else:
            v = table.get(s, s)
        if not usable(s, v):
            v = s
        if v != s and s.isupper() and len(s)>2:
            v = v.upper()
        pieces[i] = pieces[i].replace(s, v)
    out = prefix+sep+"".join(pieces)
    return out if TAGS.findall(out)==TAGS.findall(source) else source


class Alphabet:
    def __init__(self):
        self.keys = {}

    def encode(self, text):
        out = bytearray()
        for c in text:
            if ord(c)<128:
                out.append(ord(c))
            else:
                i = self.keys.setdefault(c, len(self.keys))
                if i >= 5000:
                    raise ValueError("Glyph capacity exceeded")
                out.extend((0x81 + (i>>7), 0x80+(i&127)))
        return bytes(out)

    def atlas(self, fonts):
        from PIL import Image, ImageDraw, ImageFont
        image = Image.new("L", (4096, 2048))
        draw = ImageDraw.Draw(image)
        cache = {}
        records = bytearray()
        # One private texture, 38-pixel cells, metrics at a 32-pixel cap.
        for i, c in enumerate([*map(chr, range(32,128)), *self.keys]):
            v = ord(c)
            face = ("malgun.ttf" if 0xac00<=v<=0xd7af else
                    "msgothic.ttc" if 0x3000<=v<=0x30ff else
                    "msyh.ttc" if v>=0x3400 else "tahoma.ttf")
            if face not in cache:
                cache[face] = ImageFont.truetype(str(fonts/face), 29)
            font = cache[face]
            x, y = i%107*38+1, i//107*38+1
            l,t,r,b = font.getbbox(c, anchor="ls")
            w,h = max(1,min(36,r-l)), max(1,min(36,b-t))
            draw.text((x-l,y-t),c,font=font,fill=255,anchor="ls")
            advance = round(font.getlength(c))
            if unicodedata.category(c) in ("Mn","Me"):
                l,advance = -w,0
            records.extend(struct.pack("<bbBBBBHH", l,t,advance,w,h,0,x,y))
        body = bytes(records)+image.tobytes()
        checksum = digest(body)
        return checksum, struct.pack("<III",0x3154464d,len(self.keys),checksum)+body


def prepare(primary, english, cache, output, fonts):
    base, native = primary
    if base not in ("english","spanish") or not all(identify(base,native)) or not all(identify("english",english)):
        raise ValueError("Expected a verified SP base and English text source")
    labels = catalog(ASSETS/"languages.json")
    alpha = Alphabet()
    packs = {}
    expected = set(fragments(english))
    for lang in ("british", *names):
        idx = LOCALES.index(lang)
        table = read_cache(cache/(lang+".jsonl"))
        if lang!="british":
            if not table:
                continue
            # A Spanish base differs from an English source even with no
            # translation. Measure the cache against its own source first.
            translated = sum(usable(s, table.get(s, "")) and table[s] != s for s in expected)
            if translated * 100 < len(expected) * 85:
                raise ValueError(f"Insufficient translated fragments for {lang}")
            prompts, dialogue = glossary(lang)
            captions = {**table, **dialogue}
            table.update(prompts)
        else:
            captions = table
        wide = lang in WIDE
        encode = alpha.encode if wide else lambda s: s.encode("cp1252", "strict")
        pairs = {}
        for filename, entries in native.items():
            for key, original in entries.items():
                en = english.get(filename,{}).get(key)
                if not en or key.startswith(b"CREDIT_"):
                    continue
                source = en.decode("cp1252","replace")
                text = translate(key, source, captions if key.startswith(SUB) else table, lang)
                try:
                    value = encode(text)
                except UnicodeEncodeError:
                    value = en
                if len(value)>min(4095,max(192,len(original)*4)):
                    continue
                if pairs.setdefault((key,original), value)!=value:
                    pairs[key,original]=None
        counts = [sum(bool(v) and k.startswith(SUB)==sub and v!=s for (k,s),v in pairs.items()) for sub in (False,True)]
        if lang!="british" and (counts[0]<3000 or counts[1]<2500):
            raise ValueError(f"Incomplete translation for {lang}: {counts}")
        if wide:
            for row in labels:
                value=encode(row[idx])
                if len(value)>label_limit(row[0]):
                    raise ValueError(f"Label exceeds capacity: {row[0]} ({lang})")
                pairs[b"MW3SS_LABEL",row[0].encode("ascii")]=value
        print(lang, counts, flush=True)
        packs[lang]=pairs
    # Bind each extended text pack to the corresponding private glyph order.
    files = {}
    if alpha.keys:
        checksum, atlas = alpha.atlas(fonts)
        files["mw3ss_font.bin"] = atlas
    for lang,pairs in packs.items():
        wide = lang in WIDE
        banks = [checksum if wide else 0]+[0]*15
        flags = 8 | (16 if wide else 0) | 1
        if any(k.startswith(SUB) and v and v!=s for (k,s),v in pairs.items()):
            flags |= 2
        data = serialize(base,lang,flags,banks,pairs)
        files["mw3ss_"+lang+".bin"] = data
    output.mkdir(parents=True,exist_ok=True)
    if any((output/name).exists() for name in files):
        raise FileExistsError("Prepare into a new folder to keep the previous glyph page and packs together.")
    for name, data in files.items():
        with (output/name).open("xb") as target:
            target.write(data)


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("game",type=Path)
    cli.add_argument("english",type=Path)
    cli.add_argument("cache",type=Path)
    cli.add_argument("output",type=Path)
    cli.add_argument("--model",type=Path,help="Local CTranslate2 NLLB model with SentencePiece")
    args=cli.parse_args()
    primary=collect(args.game)
    lang,english=collect(args.english)
    if lang!="english": raise ValueError("An English installation is required")
    args.cache.mkdir(parents=True,exist_ok=True)
    if args.model: infer(english,args.model,args.cache)
    prepare(primary,english,args.cache,args.output,Path(os.environ["WINDIR"])/"Fonts")


if __name__=="__main__":
    main()
