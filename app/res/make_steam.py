"""steam\\*: VanaCore's pictures for a Steam library, which dll\\steam_art.cpp gives the App's shortcut there.

From assets\\appbg.png (inside its frame), logo_cutout.png and logo_text_transparent.png, at the sizes Steam takes: the
cover (600x900), the wide picture (920x430), the page's header (1920x620: Steam's 3840x1240 at half size, as appbg.png is
1672 wide) and the logo it lays over the header. To change them: change the assets, run this again, rebuild the App.

  pip install pillow
  python make_steam.py
"""
import pathlib

from PIL import Image, ImageFilter

HERE = pathlib.Path(__file__).resolve().parent
ASSETS = HERE.parent.parent / "assets"
OUT = HERE / "steam"


def scene(box, size):
    with Image.open(ASSETS / "appbg.png") as image:
        return image.convert("RGB").resize(size, Image.LANCZOS, box=box)


def cut(name, width):
    with Image.open(ASSETS / name) as image:
        image = image.convert("RGBA")
        image = image.crop(image.getchannel("A").getbbox())
        return image.resize((width, round(image.height * width / image.width)), Image.LANCZOS)


def lay(under, over, x, y):
    """`over` on `under` at x, y, with a soft dark edge that keeps it readable"""
    shade = Image.new("L", under.size, 0)
    shade.paste(over.getchannel("A"), (x, y))
    shade = shade.filter(ImageFilter.GaussianBlur(12)).point(lambda a: min(255, a * 2) * 3 // 4)
    under.paste((2, 8, 24), (0, 0), shade)
    under.paste(over, (x, y), over)


def main():
    OUT.mkdir(exist_ok=True)
    cover = scene((503, 42, 1067, 888), (600, 900))
    crest, text = cut("logo_cutout.png", 330), cut("logo_text_transparent.png", 520)
    lay(cover, crest, (600 - crest.width) // 2, 170)
    lay(cover, text, (600 - text.width) // 2, 690)
    cover.save(OUT / "cover.jpg", quality=90)
    wide = scene((30, 110, 1642, 863), (920, 430))
    text = cut("logo_text_transparent.png", 620)
    lay(wide, text, (920 - text.width) // 2, (430 - text.height) // 2)
    wide.save(OUT / "wide.jpg", quality=90)
    scene((30, 215, 1642, 735), (1920, 620)).save(OUT / "hero.jpg", quality=90)
    cut("logo_text_transparent.png", 1000).save(OUT / "logo.png", optimize=True)


if __name__ == "__main__":
    main()
