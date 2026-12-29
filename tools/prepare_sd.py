"""Make the SD card's game folder for Open Elysium on the New Nintendo 3DS from YOUR installed copy of
Vampire: The Masquerade - Bloodlines.

    python prepare_sd.py "<game folder>" [--out <folder>]

<game folder> is the one that holds Vampire.exe and the Vampire folder; it is only read. The result is
<out>/open-elysium/vampire/ (default: the folder "sd" beside this script, where the release already has
open-elysium/n3ds/). Copy "open-elysium" to the root of the console's SD card.

Needs Python 3.10 or later and numpy (python -m pip install numpy), and 2.2 GB free where the folder is written.
--check only reads a folder made before again and compares it with the game.

The game's files, found as the game finds them (loose files, then pack010 down to pack000, then pack103 down to
pack100), with Open Elysium's own files (the folder "gamedata" beside this script) over them, are written as packs of
the same format. What changes on the way:

- textures: the .ttz loses its largest mips (LIMITS; a texture no material draws: UNDRAWN). It is one zlib stream
  flushed after each mip, the smallest first, so that is a shorter file and nothing is compressed again. The .tth stays
  byte for byte: its table says where each mip ends, and its width and height are what world, decal, sprite and UI
  coordinates divide by.
- sounds: a .wav above 22050 Hz or in stereo becomes 22050 Hz mono MS-ADPCM, what most of the game's own are, its
  loop points moved to match. MP3, .lip and .vcd are copied.
- models: a character's animations (up to 93% of its .mdl) go to models.ani, from which the game reads one when it
  plays, a LONG one by the SECTION frames that are due. The tangents, which bump mapping reads, are left out, as is
  the body of the models that only lend their animations (LENDER). Of a model's two mesh files only the .dx80.vtx
  stays, the one the game reads.
- DROP: what only Windows, the shader compiler or Valve's tools read, and the PC's own settings and saved games.

Loose on the card are only the files the game opens without its pack reader, or writes (LOOSE), and every loose name
is lower case: the console's program lower-cases the paths it opens.
"""

import argparse
import math
import multiprocessing
import os
import pathlib
import random
import re
import shutil
import struct
import sys
import zlib

try:
    import numpy as np
except ImportError:
    raise SystemExit("numpy is missing. Install it with:  python -m pip install numpy")

HERE = pathlib.Path(__file__).resolve().parent
# Open Elysium's own files: beside this script in a release, in a checkout of it at external/open-elysium here
GAMEDATA = (HERE / "gamedata/Vampire", HERE.parent / "external/open-elysium/gamedata/Vampire")
SPACE = 2 << 30    # the card's folder is 1.83 GB, and 0.27 GB more while it is made

DROP = re.compile(
    r"^(shaders|cl_dlls|dlls|media|save|logs|screenshots|gfx/hlfaceposer)/"
    r"|^(cfg/(config|autoexec)\.cfg|stats\.txt|hl2\.tmp|pack_values\.txt|detail\.vbsp|lights\.rad|vidcfg\.bin|localized_list\.txt)$"
    r"|\.(vcs|psh|pyc|old|sfk|pk|xls|wc|gam~|dsp|vpk|dll|bik)$")
LOOSE = re.compile(r"^(maps/[^/]*\.bsp|python/.*|cfg/.*|gameinfo\.txt)$")
GROUPS = (r"^materials/", r"^models/", r"\.wav$", r"\.mp3$", "")    # a pack holds files of one group
PACK_INPUT = 400 << 20    # retail's packs are 200 MB: a seek on FAT32 walks the file's cluster chain

# the longest side kept, by the name under materials/ (at 256 the legends of the maps on the walls can't be read and the
# frames of the health and blood bars, 128x1024, are soft)
LIMITS = ((re.compile(r"hud/signs/|interface/worldmap/mapback|hud/new_ui/(health|blood)barframe"), 512),
          (re.compile(r"(fonts|vgui|hud|interface|launcher|console|engine|debug)/"), 256), (re.compile(""), 128))
UNDRAWN = 64
UNDRAWN_PARAMS = {"$bumpmap", "$normalmap", "$dudvmap", "$dudvtexture", "$envmap", "$envmapmask", "$enmvapmask",
                  "$envmask", "$glassenvmap"}
VMT_PAIR = re.compile(r'^\s*"?([$%]\w+)"?\s+"?([^"\s]+)', re.M)

SPLIT = 16 << 10    # a model with fewer bytes of animation keeps them
LONG, SECTION = 128 << 10, 60    # a cutscene's animations are up to 2.4 MB, and five characters play theirs at once
LENDER = re.compile(r"models/character/shared/")    # no map, table or code names one: others include its animations
# the header's offsets; the tables': the place of their count, a record's size, its offsets (a model of version 2531)
MODEL_HEADER = (244, 252, 260, 268, 276, 288, 296, 304, 316, 324, 332, 340, 348, 356, 364, 372, 380, 388, 392, 400, 408)
MODEL_TABLES = ((240, 160, (0, 144, 152)), (256, 12, (0, 8)), (264, 0x48, (0, 20, 56)), (272, 764, (0, 4)),
                (284, 16, (0, 4)), (328, 60, (0,)), (344, 4, (0,)), (352, 20, (0, 4)), (368, 16, (0,)), (384, 20, (0,)),
                (404, 116, (0, 16)))
RATE = 22050
ADPCM_SAMPLES = 244    # a block's, about: retail's own for this rate
ADPCM_COEFS = np.array([[256, 0], [512, -256], [0, 0], [192, 64], [240, 0], [460, -208], [392, -232]])
ADPCM_STEPS = np.array([230, 230, 230, 230, 307, 409, 512, 614, 768, 614, 512, 409, 307, 230, 230, 230])


def read(source) -> bytes:
    path, offset, size = source
    with open(path, "rb") as f:
        f.seek(offset)
        return f.read(size)


def pack_directory(path: pathlib.Path) -> tuple[dict, int]:
    """{lower-case name: (pack, offset, size)} and the flag that makes the names folders."""
    with path.open("rb") as f:
        f.seek(-9, 2)
        end = f.tell()
        count, offset, folders = struct.unpack("<iib", f.read(9))
        f.seek(offset)
        data = f.read(end - offset)
    files, at = {}, 0
    for _ in range(count):
        n, = struct.unpack_from("<i", data, at)
        name = data[at + 4:at + 4 + n].decode("latin-1").lower().replace("\\", "/")
        files.setdefault(name, (str(path), *struct.unpack_from("<ii", data, at + 4 + n)))
        at += 12 + n
    return files, folders


def installed(game: pathlib.Path, gamedata: pathlib.Path) -> tuple[dict, set]:
    """({name: source} for every file the game would find, the folder names it can list)."""
    files, folders = {}, set()
    for root in (gamedata, game / "Vampire"):
        for p in root.rglob("*"):
            if p.is_file():
                files.setdefault(p.relative_to(root).as_posix().lower(), (str(p), 0, p.stat().st_size))
    for first in (0, 100):    # each series up to its first gap, the last one first
        series = []
        while (pack := game / "Vampire" / f"pack{first + len(series):03d}.vpk").exists():
            series.append(pack)
        for pack in reversed(series):
            entries, lists_folders = pack_directory(pack)
            if lists_folders:
                folders.update(entries)
            else:
                for name, source in entries.items():
                    files.setdefault(name, source)
    return files, folders


def undrawn(files: dict) -> set[str]:
    """The textures materials name only in parameters a renderer of base texture x lightmap never reads."""
    params: dict[str, set] = {}
    for name, source in files.items():
        if name.endswith(".vmt"):
            text = re.sub(r"//[^\n]*", "", read(source).decode("latin-1"))
            for param, value in VMT_PAIR.findall(text):
                texture = value.lower().replace("\\", "/").strip("/")
                params.setdefault(f"materials/{texture}", set()).add(param.lower())
    return {texture for texture, used in params.items() if used <= UNDRAWN_PARAMS}


def mip_skip(tth: bytes, limit: int) -> int:
    """How many of the largest mips a longest side of limit leaves out."""
    count = tth[6]
    w, h = struct.unpack_from("<HH", tth, 12 + 8 * (count + 1) + 16)
    skip = 0
    while max(w, h) >> skip > limit:
        skip += 1
    return min(skip, count)


def mip_row(tth: bytes, skip: int) -> tuple[int, int]:
    """Without the skip largest mips: (where the image ends, counted from the VTF header, the .ttz bytes it takes)."""
    return struct.unpack_from("<II", tth, 12 + 8 * (tth[6] - skip))


def adpcm_decode(data: bytes, channels: int, align: int, samples: int) -> np.ndarray:
    """MS-ADPCM to int32 [sample, channel], as the game decodes it, a short last block too."""
    short = -len(data) % align
    b = np.frombuffer(data + bytes(short), np.uint8).reshape(-1, align)
    coefs = ADPCM_COEFS[b[:, :channels]]
    delta, s1, s2 = (b[:, channels:7 * channels].copy().view("<i2").astype(np.int32)
                     .reshape(-1, 3, channels).transpose(1, 0, 2))
    body = b[:, 7 * channels:]
    codes = np.stack([body >> 4, body & 15], -1).reshape(len(b), -1, channels)[:, :samples - 2].astype(np.int32)
    out = np.empty((len(b), samples, channels), np.int32)
    out[:, 0], out[:, 1] = s2, s1
    for i in range(samples - 2):
        code = codes[:, i]
        s = (s1 * coefs[..., 0] + s2 * coefs[..., 1] >> 8) + (code - (code >> 3 << 4)) * delta
        s1, s2 = np.clip(s, -32768, 32767), s1
        out[:, i + 2] = s1
        delta = np.maximum(delta * ADPCM_STEPS[code] >> 8, 16)
    return out.reshape(-1, channels)[:len(b) * samples - short * 2 // channels]


def block_samples(count: int) -> int:
    """The samples of an ADPCM block, near ADPCM_SAMPLES, that leaves the fewest of count over. The engine reads a sound
    it loops in blocks across the loop, so a short one at the end would put every later one out of step: noise."""
    return min(range(min(count, 188), 1014, 2), key=lambda n: (count % n, abs(n - ADPCM_SAMPLES)))


def adpcm_encode(pcm: np.ndarray, samples: int) -> bytes:
    """Mono int32 samples, whole blocks of them, to MS-ADPCM: every block with the predictor that errs least."""
    x = pcm.reshape(-1, samples)[:, None, :]
    c1, c2 = ADPCM_COEFS.T
    s1, s2 = (np.repeat(x[..., i], len(ADPCM_COEFS), 1) for i in (1, 0))
    residual = x[..., 2:10] - (x[..., 1:9] * c1[:, None] + x[..., :8] * c2[:, None] >> 8)
    first = delta = np.clip(np.abs(residual).mean(-1).astype(np.int64) // 2, 16, 32767)
    codes, error = [], 0.0
    for i in range(2, samples):
        predicted = s1 * c1 + s2 * c2 >> 8
        code = np.clip(np.rint((x[..., i] - predicted) / delta), -8, 7).astype(np.int64)
        s1, s2 = np.clip(predicted + code * delta, -32768, 32767), s1
        error = error + (x[..., i] - s1).astype(np.float64) ** 2
        delta = np.maximum(delta * ADPCM_STEPS[code & 15] >> 8, 16)
        codes.append(code & 15)
    best = error.argmin(1)
    rows = np.arange(len(x))
    codes = np.stack(codes, -1)[rows, best].astype(np.uint8)
    header = np.stack([first[rows, best], x[:, 0, 1], x[:, 0, 0]], -1).astype("<i2").view(np.uint8)
    return np.concatenate([best[:, None].astype(np.uint8), header, codes[:, ::2] << 4 | codes[:, 1::2]], 1).tobytes()


def riff_chunks(wav: bytes) -> dict[bytes, bytes]:
    chunks, at = {}, 12
    while at + 8 <= len(wav):
        name, size = struct.unpack_from("<4sI", wav, at)
        chunks.setdefault(name, wav[at + 8:at + 8 + size])
        at += 8 + size + (size & 1)
    return chunks


def wav_samples(chunks: dict) -> tuple[np.ndarray, int]:
    """(int32 [sample, channel], rate) of a PCM or MS-ADPCM file."""
    tag, channels, rate, _, align, bits = struct.unpack_from("<HHIIHH", chunks[b"fmt "])
    data = chunks[b"data"]
    if tag == 2:
        return adpcm_decode(data, channels, align, struct.unpack_from("<H", chunks[b"fmt "], 18)[0]), rate
    if (tag, bits) != (1, 16):
        raise ValueError(f"WAV format {tag}, {bits} bits")
    data = data[:len(data) - len(data) % align]
    return np.frombuffer(data, "<i2").astype(np.int32).reshape(-1, channels), rate


def small_samples(chunks: dict) -> tuple[np.ndarray, int]:
    """The file's sound as mono int32 at 22050 Hz, whole blocks of it, and what its rate was divided by."""
    pcm, rate = wav_samples(chunks)
    step = rate // RATE
    mono = pcm.mean(1)
    if step > 1:
        n = np.arange(-31, 32)
        low_pass = np.sinc(n * 0.92 / step) * np.hamming(len(n))
        # a loop's ends are filtered as the neighbours they are
        mono = np.convolve(np.pad(mono, 31, "wrap" if b"smpl" in chunks else "constant"),
                           low_pass / low_pass.sum(), "valid")[::step]
    mono = np.pad(mono, (0, len(mono) % 2), "edge")
    mono = mono[:len(mono) - len(mono) % block_samples(len(mono))]
    return np.clip(np.rint(mono), -32768, 32767).astype(np.int32), step


def is_big(chunks: dict) -> bool:
    if not chunks.get(b"data") or b"fmt " not in chunks:    # retail has some empty files
        return False
    channels, rate = struct.unpack_from("<HI", chunks[b"fmt "], 2)
    return rate % RATE == 0 and (rate > RATE or channels > 1)


def small_wav(wav: bytes) -> bytes:
    chunks = riff_chunks(wav)
    if not is_big(chunks):
        return wav
    pcm, step = small_samples(chunks)
    samples = block_samples(len(pcm))
    align = samples // 2 + 6
    out = {b"fmt ": struct.pack("<HHIIHHHHH", 2, 1, RATE, RATE * align // samples, align, 4, 32,
                                samples, len(ADPCM_COEFS)) + ADPCM_COEFS.astype("<i2").tobytes(),
           b"fact": struct.pack("<I", len(pcm))}
    # (chunk, where its count is, its first record, the positions in a record); records are 24 bytes
    for name, count_at, first, fields in ((b"smpl", 28, 36, (8, 12)), (b"cue ", 0, 4, (4, 20))):
        if name in chunks:
            chunk = bytearray(chunks[name])
            for i in range(struct.unpack_from("<I", chunk, count_at)[0]):
                for field in fields:
                    at = first + 24 * i + field
                    struct.pack_into("<I", chunk, at, struct.unpack_from("<I", chunk, at)[0] // step)
            out[name] = bytes(chunk)
    out[b"data"] = adpcm_encode(pcm, samples)
    body = b"".join(name + struct.pack("<I", len(c)) + c + bytes(len(c) & 1) for name, c in out.items())
    return b"RIFF" + struct.pack("<I", 4 + len(body)) + b"WAVE" + body


def converted(name: str, source, tth, limit) -> bytes:
    """What the card gets for a file; tth and limit are a .ttz's: its header's source and its longest side."""
    data = read(source)
    if tth:
        header = read(tth)
        return data[:mip_row(header, mip_skip(header, limit))[1]]
    return small_wav(data) if name.endswith(".wav") else data


def animation_end(mdl: bytes, at: int, bones: int, frames: int) -> int:
    """Where an animation's last run of values ends."""
    end = at + bones * 0x20
    for bone in range(at, end, 0x20):
        for offset in struct.unpack_from("<7i", mdl, bone + 4):
            run, left = bone + offset, frames
            while offset and left > 0 and mdl[run + 1]:
                left -= mdl[run + 1]
                run += 2 * (mdl[run] + 1)
                end = max(end, run)
    return end


def animation_runs(data: bytes, at: int, frames: int) -> list[tuple[int, int, bytes]]:
    """A track's runs up to that frame: each one's first frame, its frames and its values, the last of them repeated."""
    runs, first = [], 0
    while first < frames:
        count, total = data[at:at + 2]
        assert 0 < count <= total
        runs.append((first, total, data[at + 2:at + 2 + 2 * count]))
        first += total
        at += 2 * (count + 1)
    return runs


def animation_frames(runs: list) -> tuple[bytes, bytes]:
    """The value of each frame, and the one it is blended with: not that of a next run without repeats."""
    values, blended = b"", b""
    for (_, total, run), after in zip(runs, [r[2][:2] for r in runs[1:]] + [b""]):
        repeats = total - len(run) // 2
        values += run + run[-2:] * repeats
        blended += run[2:] + run[-2:] * max(repeats, 1) + (after if repeats else b"")
    return values, blended


def animation_sections(mdl: bytes, at: int, bones: int, frames: int) -> list[bytes]:
    """An animation in parts of SECTION frames, each with the frame after them, which its last one is blended with."""
    tracks = [(bone, bone + 4 * i, animation_runs(mdl, at + bone + offset, frames)) for bone in range(0, bones * 0x20, 0x20)
              for i, offset in enumerate(struct.unpack_from("<7i", mdl, at + bone + 4), 1) if offset]
    whole = [animation_frames(runs) for _, _, runs in tracks]
    parts = []
    for first in range(0, frames - 1, SECTION):
        last = min(first + SECTION, frames - 1)
        part = bytearray(mdl[at:at + bones * 0x20])
        for (bone, field, runs), (values, blended) in zip(tracks, whole):
            struct.pack_into("<i", part, field, len(part) - bone)
            place, held = len(part), b""
            for start, total, run in runs:
                begin, end = max(start, first), min(start + total, last + 1)
                if begin >= end:
                    continue
                cut = run[2 * (begin - start):2 * (end - start)]
                if not cut and end - begin == 1 and end <= last:
                    held = run[-2:]    # one repeat alone would be a run without repeats, not blended with the next
                    continue
                cut = held + (cut or run[-2:])
                part += bytes((len(cut) // 2, end - begin + len(held) // 2)) + cut
                held = b""
            got = animation_frames(animation_runs(part, place, last - first + 1))
            assert got[0] == values[2 * first:2 * last + 2] and got[1][:2 * (last - first)] == blended[2 * first:2 * last]
        parts.append(bytes(part) + bytes(-len(part) % 4 + 4))    # the decoder looks at the run after the last
    return parts


def lighter_model(name: str, mdl: bytes, ani) -> bytes | None:
    """The model without its tangents, a LENDER without its body, and without its animations, which are appended to ani:
    their descriptors get the place there and the size, a LONG one's those of its first section, and where the table
    of its sections' places is. None: a model that stays."""
    if mdl[:4] != b"IDST" or struct.unpack_from("<i", mdl, 4)[0] != 2531:
        return None

    def number(at: int) -> int:
        return struct.unpack_from("<i", mdl, at)[0]

    def records(count: int, index: int, size: int, base: int = 0) -> range:    # the places of a table's records
        first = base + number(base + index)
        return range(first, first + number(base + count) * size, size)

    cuts = []    # (start, end) of what goes, in the file's order
    # the offsets and the place each counts from, which is that of its record
    fields = [(f, 0) for f in (*MODEL_HEADER, *records(300, 304, 4))]
    for count, size, offsets in MODEL_TABLES:
        fields += [(record + f, record) for record in records(count, count + 4, size) for f in offsets]

    bones, descs = number(240), records(264, 268, 0x48)
    starts = {d: d + number(d + 48) for d in descs}
    ends = {starts[d]: animation_end(mdl, starts[d], bones, number(d + 12)) for d in descs} if bones else {}
    if split := bool(ends) and max(ends.values()) - min(ends) >= SPLIT:
        cuts.append((min(ends), max(ends.values())))

    models = []
    for part in records(320, 324, 16):
        fields += [(part, part), (part + 12, part)]
        models += records(4, 12, 224, part)
    for model in models:
        fields += [(model + f, model) for f in (140, 148, 196, 204, 212, 220)]
        for mesh in records(136, 140, 60, model):
            fields += [(mesh + f, mesh) for f in (4, 20, 48, 52, 56)]
            fields += [(flex + 24, flex) for flex in records(16, 20, 32, mesh)]
        # the cloth definitions follow the table of their places, a zero for none
        at, end = model + number(model + 204), len(mdl) if number(model + 200) else 0
        while at < end:
            fields.append((at, model))
            end = min(end, model + number(at)) if number(at) else end
            at += 4
        vertices, tangents = model + number(model + 148), model + number(model + 152)
        cuts.append((vertices if LENDER.match(name) else tangents, tangents + number(model + 144) * 16))

    cuts = [(start, end - (end - start) % 16) for start, end in cuts if end - start >= 16]    # the rest stays aligned
    if not cuts:
        return None

    def place(at: int) -> int:    # in the new model
        return at - sum(min(at, end) - start for start, end in cuts if start < at)

    new = bytearray(mdl)
    for field, base in fields:
        to = base + number(field)
        assert not any(start < to < end for start, end in cuts)
        struct.pack_into("<i", new, field, place(to) - place(base))
    for model in models:    # tangents to copy, if not to use, for the code that moves a face's vertices
        struct.pack_into("<i", new, model + 152, struct.unpack_from("<i", new, model + 148)[0])
    if LENDER.match(name):
        struct.pack_into("<i", new, 320, 0)
    tables = {}
    for d in descs if split else ():
        start, end, frames = starts[d], ends[starts[d]], number(d + 12)
        parts = [mdl[start:end + 4]]    # the decoder looks at the run after the last
        if end - start >= LONG and frames > SECTION:
            parts = animation_sections(mdl, start, bones, frames)
        tables[d] = [ani.tell() + sum(map(len, parts[:i])) for i in range(len(parts) + 1)]
        ani.write(b"".join(parts))
        struct.pack_into("<i", new, d + 48, tables[d][0])
        struct.pack_into("<3i", new, d + 60, len(parts[0]), 0, 0)
    for start, end in reversed(cuts):
        del new[start:end]
    for d, table in tables.items():
        if len(table) > 2:
            new += bytes(-len(new) % 4)
            struct.pack_into("<2i", new, place(d) + 64, SECTION, len(new) - place(d))
            new += struct.pack(f"<{len(table)}i", *table)
    struct.pack_into("<i", new, 140, len(new))
    return bytes(new)


def split_models(files: dict, work: pathlib.Path) -> None:
    """Point the models at their lighter copies and write the animations to models.ani, the card's other big file."""
    with (work / "models.cut").open("wb") as cut, (work / "models.ani").open("wb") as ani:
        for name in sorted(files):
            if name.endswith(".mdl") and (new := lighter_model(name, read(files[name]), ani)):
                files[name] = (str(work / "models.cut"), cut.tell(), len(new))
                cut.write(new)


def plan(files: dict, folders: set) -> list[tuple[bool, list]]:
    """The packs: (its names are folders, [(name, source, tth, limit), ...] in name order)."""
    hidden = undrawn(files)
    groups: list[list] = [[] for _ in GROUPS]
    for name in sorted(files):
        if LOOSE.match(name):
            continue
        tth = limit = None
        if name.endswith(".ttz"):
            tth = files.get(name[:-1] + "h")
            limit = (UNDRAWN if name[:-4] in hidden else
                     next(size for folder, size in LIMITS if folder.match(name.removeprefix("materials/"))))
        groups[next(i for i, g in enumerate(GROUPS) if re.search(g, name))].append((name, files[name], tth, limit))
    # the sound tables find their subfolders in the folder pack; no code lists models' or materials'
    listed = {f for f in folders if not DROP.match(f + "/")}
    for name in files:
        listed.update(p.as_posix() for p in pathlib.PurePosixPath(name).parents if p.name)
    listed = {f for f in listed if not re.match(r"(models|materials)(/|$)", f)}
    result = [(True, [(f, None, None, None) for f in sorted(listed)])]
    for group in groups:
        size, part = 0, []
        for item in group:
            if part and size + item[1][2] > PACK_INPUT:
                result.append((False, part))
                size, part = 0, []
            part.append(item)
            size += item[1][2]
        if part:
            result.append((False, part))
    return result


def write_pack(job) -> tuple[int, int]:
    path, number, (folders, items) = job
    directory = b""
    with path.open("wb") as f:
        for name, source, tth, limit in items:
            data = converted(name, source, tth, limit) if source else b""
            key = name.encode("latin-1")
            directory += struct.pack("<i", len(key)) + key + struct.pack("<ii", f.tell(), len(data))
            f.write(data)
        end = f.tell()
        f.write(directory + struct.pack("<iib", len(items), end, folders))
    return number, path.stat().st_size


def build(planned: list, work: pathlib.Path) -> None:
    jobs = [(work / f"pack{i:03d}.vpk", i, p) for i, p in enumerate(planned)]
    with multiprocessing.Pool(4) as pool:
        for i, size in pool.imap_unordered(write_pack, jobs):
            print(f"pack{i:03d}.vpk: {len(planned[i][1])} files, {size / 1e6:.1f} MB", flush=True)


def fill_card(card: pathlib.Path, planned: list, loose: dict, work: pathlib.Path) -> None:
    """The packs, the animations and copies of the loose files. Files the game wrote there are left alone."""
    card.mkdir(parents=True, exist_ok=True)
    for old in card.glob("pack*.vpk"):
        old.unlink()
    for name in [f"pack{i:03d}.vpk" for i in range(len(planned))] + ["models.ani"]:
        os.replace(work / name, card / name)
    for name, source in loose.items():
        to = card / name
        to.parent.mkdir(parents=True, exist_ok=True)
        to.write_bytes(read(source))


def texture_error(tth: bytes, ttz: bytes, card_tth: bytes, card_ttz: bytes, limit: int) -> str | None:
    """Load the card's texture as the game does and compare its mips with the installed one's."""
    if card_tth != tth:
        return "the .tth changed"
    skip = mip_skip(tth, limit)
    end, packed = mip_row(card_tth, skip)
    if skip == 0:    # not decompressed: three of the installed game's have a damaged stream
        return None if card_ttz == ttz[:packed] else "the .ttz changed"
    vtf, stored = 12 + 8 * (tth[6] + 1), struct.unpack_from("<i", tth, 8)[0]
    whole = tth[vtf:vtf + stored] + zlib.decompressobj().decompress(ttz)
    if tth[6] - skip <= tth[7]:
        return None if not card_ttz else "a .ttz for mips the .tth holds"
    stream = zlib.decompressobj()
    image = card_tth[vtf:vtf + stored] + stream.decompress(card_ttz[:packed])
    if len(card_ttz) != packed or len(image) != end or stream.eof:
        return f"{len(image)} bytes from {len(card_ttz)}, the table says {end} from {packed}"
    # each mip by its own size, not by the table's: all the levels below the limit, the smallest first
    w, h, flags, frames = struct.unpack_from("<HHIH", tth, vtf + 16)
    fmt, = struct.unpack_from("<i", tth, vtf + 52)
    at = end
    for mip in range(skip, max(w, h).bit_length()):
        a, b = max(1, w >> mip), max(1, h >> mip)
        blocks = max(1, (a + 3) // 4) * max(1, (b + 3) // 4)
        size = {13: blocks * 8, 14: blocks * 16, 15: blocks * 16, 3: a * b * 3}.get(fmt, a * b * 4)
        size *= frames * (7 if flags & 0x4000 else 1)
        if image[at - size:at] != whole[at - size:at]:
            return f"mip {mip} differs"
        at -= size
    return None


def same_file(a: pathlib.Path, b: pathlib.Path) -> bool:
    if not a.is_file() or a.stat().st_size != b.stat().st_size:
        return False
    with a.open("rb") as fa, b.open("rb") as fb:
        while block := fa.read(1 << 22):
            if block != fb.read(1 << 22):
                return False
    return True


def check(card: pathlib.Path, planned: list, loose: dict, ani: pathlib.Path | None) -> bool:
    """Read the card back and compare with the installed game; ani is the animations as they should be, if made anew."""
    errors = [f"upper case: {p}" for p in card.parent.rglob("*") if (n := p.relative_to(card.parent).as_posix()) != n.lower()]
    errors += [f"missing or changed: {name}" for name, source in loose.items()
               if not (card / name).is_file() or (card / name).read_bytes() != read(source)]
    found = {}
    for pack in sorted(card.glob("pack*.vpk")):
        found.update(pack_directory(pack)[0])
    if not (card / "models.ani").is_file() or ani and not same_file(card / "models.ani", ani):
        errors.append("missing or changed: models.ani")
    items = [item for folders, pack in planned for item in pack]
    errors += [f"missing: {item[0]}" for item in items if item[0] not in found]
    errors += [f"not expected: {name}" for name in found.keys() - {item[0] for item in items}]
    errors += [f"{p.name}: 2 GB or more" for p in card.glob("pack*.vpk") if p.stat().st_size >= 1 << 31]
    if errors:
        print("\n".join(errors[:40]), f"\n{len(errors)} errors")
        return False

    def on_card(name: str) -> bytes:
        return read(found[name])

    def some(kind, count: int) -> list:
        chosen = [item for item in items if item[1] and kind(item)]
        return random.Random(0).sample(chosen, min(count, len(chosen)))

    textures = [item for item in items if item[2]]
    for name, source, tth, limit in textures:
        if error := texture_error(read(tth), read(source), on_card(name[:-1] + "h"), on_card(name), limit):
            errors.append(f"{name}: {error}")
    sounds, noise = 0, []
    for name, source, _, _ in some(lambda i: i[0].endswith(".wav"), 400):
        before = riff_chunks(read(source))
        if not is_big(before):
            if on_card(name) != read(source):
                errors.append(f"{name}: changed")
            continue
        sounds += 1
        expected = small_samples(before)[0]
        got, rate = wav_samples(riff_chunks(on_card(name)))
        if got.shape != (len(expected), 1) or rate != RATE:
            errors.append(f"{name}: {got.shape} samples at {rate} Hz, expected {len(expected)}")
            continue
        error = np.square(got[:, 0] - expected, dtype=np.float64).sum()
        noise.append(10 * math.log10((np.square(expected, dtype=np.float64).sum() + 1) / (error + 1)))
    if noise and np.median(noise) < 15:
        errors.append(f"converted sounds: median signal to noise {np.median(noise):.1f} dB")
    copied = some(lambda i: not i[2] and not i[0].endswith(".wav"), 1500)
    errors += [f"{name}: changed" for name, source, _, _ in copied if on_card(name) != read(source)]
    print("\n".join(errors[:40]))
    print(f"{card.parent}: {len(found)} packed and {len(loose)} loose files present; compared {len(textures)} textures, "
          f"{sounds} converted sounds (median {np.median(noise or [0]):.0f} dB), "
          f"{len(copied)} copies: {len(errors)} errors")
    return not errors


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("game", type=pathlib.Path, help="the installed game: the folder that holds Vampire.exe and Vampire")
    ap.add_argument("--out", type=pathlib.Path, default=HERE / "sd", help='where open-elysium/vampire/ is written (default: "sd" beside this script)')
    ap.add_argument("--check", action="store_true", help="only check what an earlier run wrote")
    a = ap.parse_args()

    game = a.game.parent if (a.game / "pack000.vpk").is_file() else a.game    # the Vampire folder itself was named
    if not (game / "Vampire/pack000.vpk").is_file():
        raise SystemExit(f'No game in "{a.game}": name the folder that holds Vampire.exe and the Vampire folder with its pack000.vpk.')
    gamedata = next((g for g in GAMEDATA if g.is_dir()), None)
    if not gamedata:
        raise SystemExit(f'Open Elysium\'s own files are missing: no folder "gamedata" beside {pathlib.Path(__file__).name}. Use the release\'s zip as it was unpacked.')
    card, work = a.out / "open-elysium" / "vampire", a.out / "prepare_sd.work"
    shutil.rmtree(work, ignore_errors=True)
    work.mkdir(parents=True)
    if not a.check and shutil.disk_usage(work).free < SPACE:
        raise SystemExit(f'"{a.out}" has less than {SPACE >> 30} GB free.')

    print(f'Reading "{game}" ...', flush=True)
    found, folders = installed(game, gamedata)
    files = {name: source for name, source in found.items() if not DROP.search(name)
             and not (name.endswith(".dx7_2bone.vtx") and name.replace(".dx7_2bone.", ".dx80.") in found)}
    print(f"{len(files)} files. The models ...", flush=True)
    split_models(files, work)
    planned, loose = plan(files, folders), {name: source for name, source in files.items() if LOOSE.match(name)}
    if not a.check:
        print("The packs ...", flush=True)
        build(planned, work)
        fill_card(card, planned, loose, work)
    print("Checking what was written ...", flush=True)
    good = check(card, planned, loose, work / "models.ani" if a.check else None)
    shutil.rmtree(work, ignore_errors=True)
    if not good:
        raise SystemExit(f'"{card}" is NOT good: do not use it. Run this again, and report it if it stays so.')
    print(f'Done. Copy the folder "{(a.out / "open-elysium").resolve()}" to the root of the SD card.')


if __name__ == "__main__":
    main()
