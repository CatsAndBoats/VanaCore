"""themes\\<n>.jpg and themes.rc: the App's background pictures, one picked at random each time it starts.

Each picture in assets\\appthemes (PNG or JPEG) becomes themes\\<its name>.jpg at 1280x720 (two pixels a DIP of the
640x360 Home; cropped from the middle to 16:9 where it isn't), JPEG 90, and a BACKDROP<n> line in themes.rc, which
VanaCoreApp.Dll.rc includes. To add or remove a theme: change assets\\appthemes, run this again, rebuild the App.

  pip install pillow
  python make_themes.py
"""
import pathlib

from PIL import Image, ImageOps

HERE = pathlib.Path(__file__).resolve().parent
SOURCE = HERE.parent.parent / "assets" / "appthemes"
OUT = HERE / "themes"
SIZE = (1280, 720)


def order(path):
    return (0, int(path.stem)) if path.stem.isdigit() else (1, path.stem.lower())


def main():
    pictures = sorted((p for p in SOURCE.iterdir() if p.suffix.lower() in (".png", ".jpg", ".jpeg")), key=order)
    if not pictures:
        raise SystemExit(f"no pictures in {SOURCE}")
    OUT.mkdir(exist_ok=True)
    for old in OUT.glob("*.jpg"):
        old.unlink()
    lines = ["// The App's background pictures (res\\make_themes.py, from assets\\appthemes): one picked at random each start"]
    for n, picture in enumerate(pictures, 1):
        name = f"{picture.stem}.jpg"
        with Image.open(picture) as image:
            ImageOps.fit(image.convert("RGB"), SIZE, Image.LANCZOS).save(OUT / name, quality=90)
        lines.append(f'BACKDROP{n} RCDATA "..\\\\res\\\\themes\\\\{name}"')
    (HERE / "themes.rc").write_text("\n".join(lines) + "\n", newline="\n")
    print(f"{len(pictures)} themes")


if __name__ == "__main__":
    main()
