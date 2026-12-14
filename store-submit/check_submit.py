"""check_submit.py - validate a ClassPad.Dev store submission before opening the PR.

Usage:
    python3 check_submit.py                 # checks this folder + the images next to it
    python3 check_submit.py path/to/store   # also checks id collisions against that clone

It parses the YAML with the *same* rules as the store's own parser
(src/lib/meta.js: flat keys, "key: |" block scalars, "  - item" lists, and
" #" starting a comment), so a file that passes here also loads on the site.
"""
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
YAML = os.path.join(HERE, "apps", "pixelstudio.yml")

REQUIRED = ["id", "slug", "name", "author", "description",
            "downloadUrl", "format", "image", "tags"]
ALLOWED_FORMATS = (".hh3", ".hh2", ".py")

errors = []
warns = []


def parse_yaml(src):
    """Mimics store/src/lib/meta.js."""
    lines = src.replace("\r\n", "\n").split("\n")
    obj = {}
    i = 0
    while i < len(lines):
        line = lines[i]
        if line.strip() == "" or line.lstrip().startswith("#"):
            i += 1
            continue
        if ":" not in line:
            i += 1
            continue
        c = line.index(":")
        key = line[:c].strip()
        val = line[c + 1:].strip()
        m = val.find(" #")
        if m != -1:
            val = val[:m].rstrip()
        if val in ("|", "|-", ">", ">-"):
            chomp = val.endswith("-")
            i += 1
            block, base = [], -1
            while i < len(lines):
                bl = lines[i]
                if bl.strip() == "":
                    block.append("")
                    i += 1
                    continue
                ind = len(bl) - len(bl.lstrip())
                if base == -1:
                    base = ind
                if ind < base:
                    break
                block.append(bl[base:])
                i += 1
            if chomp:
                while block and block[-1] == "":
                    block.pop()
            obj[key] = "\n".join(block)
            continue
        if val == "":
            items = []
            i += 1
            while i < len(lines):
                nxt = lines[i]
                if nxt.strip() == "":
                    i += 1
                    continue
                if not (nxt.startswith(" ") or nxt.startswith("\t")):
                    break
                s = nxt.lstrip()
                if s.startswith("- "):
                    items.append(s[2:].strip())
                    i += 1
                else:
                    i += 1
            obj[key] = items
            continue
        if (val.startswith('"') and val.endswith('"')) or \
           (val.startswith("'") and val.endswith("'")):
            val = val[1:-1]
        obj[key] = int(val) if key == "id" and val.isdigit() else val
        i += 1
    return obj


def png_size(path):
    with open(path, "rb") as f:
        head = f.read(24)
    if head[:8] != b"\x89PNG\r\n\x1a\n":
        return None
    return struct.unpack(">II", head[16:24])


def main():
    if not os.path.exists(YAML):
        sys.exit("missing " + YAML)
    src = open(YAML, encoding="utf-8").read()
    app = parse_yaml(src)

    for f in REQUIRED:
        if f not in app or app[f] in ("", []):
            errors.append("missing required field: %s" % f)

    slug = app.get("slug", "?")
    desc = app.get("description", "")
    if len(desc) > 160:
        errors.append("description is %d chars, the limit is 160" % len(desc))
    if app.get("format") not in ALLOWED_FORMATS:
        errors.append("format must be one of %s" % (ALLOWED_FORMATS,))
    if slug != os.path.splitext(os.path.basename(YAML))[0]:
        warns.append("slug '%s' differs from the file name" % slug)

    # images: "/store/images/..." lives in "static/images/..."
    def local(p, what):
        if not p.startswith("/store/"):
            errors.append("%s must start with /store/ : %s" % (what, p))
            return None
        rel = p[len("/store/"):]
        full = os.path.join(HERE, "static", rel)
        if not os.path.exists(full):
            errors.append("%s file not found: static/%s" % (what, rel))
            return None
        return full

    cover = local(app.get("image", ""), "image")
    shots = app.get("screenshots", [])
    if isinstance(shots, str):
        shots = [shots]
    if len(shots) > 8:
        errors.append("%d screenshots, the limit is 8" % len(shots))
    for s in shots:
        local(s, "screenshot")

    for path in [cover] + [os.path.join(HERE, "static", s[len("/store/"):])
                           for s in shots if s.startswith("/store/")]:
        if not path or not os.path.exists(path):
            continue
        size = png_size(path)
        if size is None:
            errors.append("%s is not a PNG" % os.path.basename(path))
        elif size != (320, 528):
            errors.append("%s is %dx%d, the store wants 320x528"
                          % (os.path.basename(path), size[0], size[1]))
        elif os.path.getsize(path) > 250 * 1024:
            errors.append("%s is larger than 250 KB" % os.path.basename(path))

    # id collision against a real clone of the store, if one was given
    if len(sys.argv) > 1:
        root = sys.argv[1]
        apps = os.path.join(root, "apps")
        if not os.path.isdir(apps):
            warns.append("%s has no apps/ folder, id not checked" % root)
        else:
            used = {}
            for name in sorted(os.listdir(apps)):
                if not name.endswith((".yml", ".yaml")):
                    continue
                txt = open(os.path.join(apps, name), encoding="utf-8").read()
                o = parse_yaml(txt)
                if o.get("slug") == app.get("slug"):
                    continue          # our own (pre-copied) entry
                if "id" in o:
                    used[o["id"]] = name
            mine = app.get("id")
            if mine in used:
                errors.append("id %s is already used by apps/%s" % (mine, used[mine]))
            else:
                print("id %s is free in apps/ (highest is %s)"
                      % (mine, max(used) if used else "none"))

    print("parsed fields:", ", ".join(sorted(app.keys())))
    print("description : %d chars" % len(desc))
    print("long desc   : %d chars" % len(app.get("longDescription", "")))
    print("screenshots : %d" % len(shots))
    for w in warns:
        print("WARN", w)
    for e in errors:
        print("FAIL", e)
    if errors:
        print("\n%d problem(s)" % len(errors))
        return 1
    print("\nOK - ready to copy into the store fork")
    return 0


if __name__ == "__main__":
    sys.exit(main())
