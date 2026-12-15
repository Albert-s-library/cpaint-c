"""bmp2png.py - turn the host screenshots into the PNGs the docs and the
ClassPad.Dev store entry use.

The host build (tests/test_main.c and tests/demo_shots.c) writes 320x528 BMPs
into tests/out/.  This script converts them at native size and, with --docs,
refreshes every docs/*.png that has a screenshot with the same name and copies
the store set into store-submit/static/images/.

Usage:
    python tools/bmp2png.py                 # convert everything to tests/out/*.png
    python tools/bmp2png.py --docs          # ...and copy the docs/store set
    python tools/bmp2png.py --preview NAME  # 2x upscale, for eyeballing
"""
import shutil
import sys
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "tests" / "out"
DOCS = ROOT / "docs"
STORE = ROOT / "store-submit" / "static" / "images"

# store screenshots: tests/out/<bmp> -> static/images/pixelstudio/<png>
STORE_SET = {
    "store_draw": "draw",
    "store_menu": "menu",
    "store_select": "select",
    "store_color": "color",
    "store_brush": "brush",
    "store_file": "file",
    "store_zoom": "zoom",
    "store_shape": "shape",
}
COVER = "PixelStudio"

# screenshots that are test scratch, never docs material
DOCS_SKIP = {"test"}


def convert(src: Path, dst: Path) -> None:
    Image.open(src).convert("RGB").save(dst, optimize=True)


def preview(name: str) -> None:
    src = OUT / (name if name.endswith(".bmp") else name + ".bmp")
    img = Image.open(src).convert("RGB")
    img = img.resize((img.width * 2, img.height * 2), Image.NEAREST)
    dst = OUT / (src.stem + "_preview.png")
    img.save(dst)
    print("wrote", dst.relative_to(ROOT))


def main(argv):
    if "--preview" in argv:
        names = argv[argv.index("--preview") + 1:] or ["00_main"]
        for name in names:
            preview(name)
        return 0

    bmps = sorted(OUT.glob("*.bmp"))
    if not bmps:
        print("no BMP in tests/out - run the tests (or demo_shots) first")
        return 1

    print("converting tests/out/*.bmp")
    for src in bmps:
        convert(src, src.with_suffix(".png"))
        print("  %-24s -> %s" % (src.name, src.with_suffix(".png").name))

    if "--docs" not in argv:
        return 0

    print("refreshing docs/*.png")
    for png in sorted(DOCS.glob("*.png")):
        if png.stem in DOCS_SKIP:
            continue
        src = OUT / (png.stem + ".bmp")
        if not src.exists():
            print("  keep  %s (no screenshot)" % png.name)
            continue
        convert(src, png)
        print("  update %s" % png.name)

    print("copying the store set")
    for src_name, dst_name in STORE_SET.items():
        src = OUT / (src_name + ".png")
        if not src.exists():
            print("  missing", src.name)
            continue
        target = STORE / "pixelstudio" / (dst_name + ".png")
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(src, target)
        print("  store-submit/static/images/pixelstudio/%s.png" % dst_name)

    cover_src = OUT / "store_draw.png"
    if cover_src.exists():
        cover = STORE / "cover" / (COVER + ".png")
        cover.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(cover_src, cover)
        print("  store-submit/static/images/cover/%s.png" % COVER)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
