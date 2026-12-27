#!/usr/bin/env python3
"""Makes assets/romfs/games/covers.txt: which covers the free Libretro collection has.

https://github.com/libretro-thumbnails has one repository per console. The list
is made here and shipped with the app, as the console can then find a cover
without an API key and without asking for the list, which GitHub limits.

usage: python3 tools/cover_index.py [folder with saved lists]
"""
import json
import pathlib
import re
import sys
import urllib.request

# a name that several consoles have is taken from the first of them.
CONSOLES = [
    "Nintendo_-_Nintendo_64", "Nintendo_-_Super_Nintendo_Entertainment_System", "Nintendo_-_GameCube",
    "Sony_-_PlayStation", "Sony_-_PlayStation_2", "Sega_-_Dreamcast", "Nintendo_-_Wii", "Nintendo_-_Wii_U",
    "Microsoft_-_Xbox", "Sony_-_PlayStation_3", "Sony_-_PlayStation_Vita", "Sony_-_PlayStation_Portable",
    "Sega_-_Mega_Drive_-_Genesis", "Sega_-_Saturn", "Nintendo_-_Nintendo_Entertainment_System",
    "Nintendo_-_Game_Boy_Advance", "Nintendo_-_Game_Boy_Color", "Nintendo_-_Game_Boy", "Nintendo_-_Nintendo_DS",
    "Nintendo_-_Nintendo_3DS",
]
REGIONS = ["USA", "World", "Europe", "Germany", "Australia", "France", "Spain", "Italy"]
# not the game as it was sold.
SKIP = re.compile(r"\((Virtual Console|Demo|Beta|Proto|Sample|Kiosk|Pirate|Unl|Aftermarket|Hack|Program|Debug)|\[", re.I)


def load(console, folder):
    if folder:
        return json.loads((pathlib.Path(folder) / f"{console}.json").read_text())
    url = f"https://api.github.com/repos/libretro-thumbnails/{console}/git/trees/master:Named_Boxarts"
    with urllib.request.urlopen(url) as r:
        return json.load(r)


def rank(tags):
    first = tags[0].split(", ") if tags else []
    regions = [REGIONS.index(r) for r in first if r in REGIONS]
    return (min(regions), len(tags), "".join(tags)) if regions else None


def plain(s):
    return re.sub(r"[^a-z0-9]", "", s.lower())


def main():
    folder = sys.argv[1] if len(sys.argv) > 1 else None
    seen, out = set(), []
    for console in CONSOLES:
        best = {}
        for e in load(console, folder)["tree"]:
            name = e["path"]
            # a link (120000) would be downloaded as text.
            if e["mode"] == "120000" or not name.endswith(".png") or not name.isascii() or SKIP.search(name):
                continue
            title = name[:-4].split(" (")[0]
            r = rank(re.findall(r"\(([^)]*)\)", name))
            key = plain(re.sub(r"^(.*?), (The|A|An)\b", r"\2 \1", title))
            if r and key and key not in seen and (key not in best or r < best[key][0]):
                best[key] = (r, name[:-4])
        seen.update(best)
        out.append(">" + console) # no file name can have this sign.
        out += sorted(v[1] for v in best.values())
        print(console, len(best))
    target = pathlib.Path(__file__).resolve().parent.parent / "assets/romfs/games/covers.txt"
    target.parent.mkdir(exist_ok=True)
    target.write_text("\n".join(out) + "\n")
    print(target.stat().st_size, "bytes")


main()
