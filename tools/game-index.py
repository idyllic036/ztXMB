#!/usr/bin/python3 -I
"""Makes games/pc-games.tsv.gz from the Ludusavi manifest (MIT licence, data from PCGamingWiki).

  game-index.py manifest.yaml OUT.tsv.gz

One line per game: name, Steam number, install folders (|), Windows programs (|), both in
lower case and with / as the separator. Read by lines, not with a YAML library: the file has
one fixed shape, and 18 MB take minutes otherwise.
"""
import gzip, json, re, sys


def text(s):
    s = s.strip()
    if s.startswith('"'):
        return json.loads(s)
    return s[1:-1].replace("''", "'") if s.startswith("'") else s


KEY = re.compile(r'^( *)("(?:[^"\\]|\\.)*"|\'(?:[^\']|\'\')*\'|[^"\'\s#-](?:[^:]|:(?! |$))*):(?: (.*))?$')
games, game, part, path = [], None, None, None
for line in open(sys.argv[1], encoding="utf-8"):
    m = KEY.match(line.rstrip("\n"))
    if not m:
        if path and re.match(r"^ +(?:- )?os: ", line):
            path[1].add(line.split("os: ")[1].strip())
        continue
    depth, k, v = len(m[1]), text(m[2]), m[3]
    if depth == 0:
        game, part, path = {"name": k, "steam": "", "dirs": [], "exes": []}, None, None
        games.append(game)
    elif depth == 2:
        part, path = k, None
    elif depth == 4 and part == "installDir":
        game["dirs"].append(k.lower())
    elif depth == 4 and part == "launch":
        path = [k, set()]
        game["exes"].append(path)
    elif depth == 4 and part == "steam" and k == "id":
        game["steam"] = v
    elif path and k == "os":
        path[1].add(v)
n = 0
with open(sys.argv[2], "wb") as raw, gzip.GzipFile(filename="", fileobj=raw, mode="wb", mtime=0) as out:
    for g in games:
        exes = {re.sub(r"/+", "/", p.replace("\\", "/")).removeprefix("<base>/").lower()
                for p, systems in g["exes"] if not systems or "windows" in systems}
        exes = sorted(e for e in exes if e.endswith((".exe", ".bat")) and "<" not in e)
        if not exes and not g["dirs"]:
            continue
        row = (g["name"], g["steam"] or "", "|".join(g["dirs"]), "|".join(exes))
        if any(c in f for f in row for c in "\t\n"):
            continue
        out.write(("\t".join(row) + "\n").encode())
        n += 1
print(f"{len(games)} in the manifest, {n} written")
