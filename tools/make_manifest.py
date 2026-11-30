#!/usr/bin/env python3
"""Generate manifest/versions.txt from the user's Bug Too! (USA) CUE/BIN disc image.

The manifest holds SHA-256 hashes, sizes, and LBAs only; zero retail game data.
Usage: python tools/make_manifest.py "Bug Too! (USA).cue" manifest/versions.txt
"""
import hashlib
import os
import struct
import sys

RAW, USER = 2352, 2048


def parse_cue_tracks(cue_path):
    base = os.path.dirname(os.path.abspath(cue_path))
    tracks = []
    cur_file = None
    cur_track = None
    with open(cue_path, "r", encoding="latin1") as f:
        for line in f:
            t = line.strip()
            u = t.upper()
            if u.startswith("FILE"):
                parts = t.split('"')
                if len(parts) >= 2:
                    cur_file = os.path.join(base, parts[1])
            elif u.startswith("TRACK"):
                toks = t.split()
                if len(toks) >= 3 and cur_file:
                    cur_track = (int(toks[1]), toks[2].upper(), cur_file)
                    tracks.append(cur_track)
    return tracks


class Disc:
    def __init__(self, path):
        self.path = path
        self.f = open(path, "rb")

    def sector(self, lba):
        self.f.seek(lba * RAW + 16)
        return self.f.read(USER)

    def read(self, lba, size):
        out = bytearray()
        for p in range(0, size, USER):
            out += self.sector(lba + p // USER)
        return bytes(out[:size])

    def walk(self, lba, size, prefix, items, seen):
        if (lba, size) in seen:
            return
        seen.add((lba, size))
        d = self.read(lba, size)
        p = 0
        while p < size:
            n = d[p]
            if n == 0:
                p = (p // USER + 1) * USER
                continue
            if n < 34 or p + n > size:
                raise SystemExit("bad ISO-9660 directory record")
            idlen = d[p + 32]
            ident = d[p + 33 : p + 33 + idlen]
            if ident not in (b"\x00", b"\x01"):
                name = ident.decode("ascii").split(";")[0]
                rl = struct.unpack_from("<I", d, p + 2)[0]
                rs = struct.unpack_from("<I", d, p + 10)[0]
                isdir = bool(d[p + 25] & 2)
                items.append((prefix + "/" + name, rl, rs, isdir))
                if isdir:
                    self.walk(rl, rs, prefix + "/" + name, items, seen)
            p += n


def file_sha(disc, lba, size):
    h = hashlib.sha256()
    for off in range(0, size, 1 << 20):
        n = min(1 << 20, size - off)
        h.update(disc.read(lba + off // USER, n))
    return h.hexdigest()


def disk_file_sha(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def main():
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    cue_path, out_path = sys.argv[1], sys.argv[2]
    tracks = parse_cue_tracks(cue_path)
    if not tracks:
        raise SystemExit("No tracks found in " + cue_path)
    data_track = tracks[0][2]
    disc = Disc(data_track)
    ip = disc.sector(0)
    assert ip[:16] == b"SEGA SEGASATURN ", "Not a Sega Saturn disc"
    prod = ip[0x20:0x2A].decode("ascii").strip()
    ver = ip[0x2A:0x30].decode("ascii").strip()
    date = ip[0x30:0x38].decode("ascii").strip()
    dev = ip[0x38:0x40].decode("ascii").strip()
    area = ip[0x40:0x41].decode("ascii").strip()

    lines = [
        "# bug-too-port version manifest v1 (hashes of local dump; no retail game data)"
    ]
    lines.append(f"product {prod} {ver} {date} {area} {dev}")

    for tnum, ttype, tpath in tracks:
        sz = os.path.getsize(tpath)
        sha = disk_file_sha(tpath)
        lines.append(f"track {tnum:02d} {ttype} {sz} {sha}")

    pvd = disc.sector(16)
    assert pvd[1:6] == b"CD001", "Invalid ISO-9660 PVD"
    rl = struct.unpack_from("<I", pvd, 158)[0]
    rs = struct.unpack_from("<I", pvd, 166)[0]
    items = []
    disc.walk(rl, rs, "", items, set())
    for path, lba, size, isdir in sorted(items):
        if isdir:
            continue
        base = path.rsplit("/", 1)[-1].upper()
        core = base in ("0.BIN", "TITLE.BFF", "LEGALS.BFF", "DESERT1.BFF", "ANCNTSEL.BFF")
        lines.append(
            f"file {'core' if core else 'extra'} {lba} {size} {file_sha(disc, lba, size)} {path}"
        )

    os.makedirs(os.path.dirname(os.path.abspath(out_path)), exist_ok=True)
    with open(out_path, "w", encoding="utf-8", newline="\n") as out:
        out.write("\n".join(lines) + "\n")
    print(f"Wrote {out_path} ({len(lines)} lines, {len(tracks)} tracks, {len(items)} ISO files)")


if __name__ == "__main__":
    main()
