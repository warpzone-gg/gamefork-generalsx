#!/usr/bin/env python3
"""Packs a Zero Hour mod for the Warpzone mod repository.

    scripts/warpzone/mod-pack.py <mod dir> [out.zip]

<mod dir> holds warpzone-mod.json and content/. Everything in content/ except
Maps/ goes into one <name>.big (paths with backslashes, as the game expects);
content/Maps/ stays loose (the game lists <mod>/Maps/<map>/<map>.map), and so
do any .big files already in content/. Upload the result with
    wz mod-upload command-conquer-generals <mod dir>/warpzone-mod.json <out.zip>
See docs/MODS.md.
"""
import json, os, struct, sys, zipfile


def write_big(path, files):
    """files: list of (name with backslashes, bytes). BIGF: LE total size, BE count/offsets."""
    header = 16 + sum(8 + len(n.encode("latin1")) + 1 for n, _ in files)
    entries, body, off = b"", b"", header
    for name, data in files:
        entries += struct.pack(">II", off, len(data)) + name.encode("latin1") + b"\0"
        body += data
        off += len(data)
    with open(path, "wb") as f:
        f.write(b"BIGF" + struct.pack("<I", off) + struct.pack(">II", len(files), header) + entries + body)


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    mod = sys.argv[1]
    manifest = json.load(open(os.path.join(mod, "warpzone-mod.json")))
    name, version = manifest["name"], manifest["version"]
    out = sys.argv[2] if len(sys.argv) > 2 else os.path.join(mod, f"{name}-{version}.zip")
    content = os.path.join(mod, "content")
    packed, loose = [], []
    for base, dirs, names in os.walk(content):
        dirs.sort()
        for n in sorted(names):
            full = os.path.join(base, n)
            rel = os.path.relpath(full, content)
            top = rel.split(os.sep)[0].lower()
            if top == "maps" or n.lower().endswith(".big"):
                loose.append((rel, full))
            else:
                packed.append((rel.replace(os.sep, "\\"), open(full, "rb").read()))
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
        if packed:
            big = out + ".big.tmp"
            write_big(big, packed)
            z.write(big, f"{name}.big")
            os.remove(big)
        for rel, full in loose:
            z.write(full, rel.replace(os.sep, "/"))
    print(f"{out}: {len(packed)} file(s) in {name}.big, {len(loose)} loose")


if __name__ == "__main__":
    main()
