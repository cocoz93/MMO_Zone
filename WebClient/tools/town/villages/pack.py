"""Pack the approved village sheet into the game's foot-anchored sprites.
python pack.py ID floor.png sheet.png [--columns 5] [--row FRACTION]
"""

from pathlib import Path
import argparse
import json

import numpy as np
from PIL import Image, ImageDraw

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
ASSETS = ROOT / "WebClient/assets/villages"
REVIEW = ROOT / "docs/art/maps/village-concepts/production"


def valley(profile, center, radius):
    left = max(1, round(center - radius))
    right = min(len(profile) - 1, round(center + radius))
    return min(range(left, right + 1), key=lambda i: (profile[i], abs(i - center)))


def pack(town, floor, sheet, count, row):
    asset = ASSETS / str(town)
    review = REVIEW / str(town)
    asset.mkdir(parents=True, exist_ok=True)
    review.mkdir(parents=True, exist_ok=True)
    floor = Image.open(floor).convert("RGB")
    if floor.width != floor.height:
        raise ValueError("The authored game floor must be square")
    floor.save(asset / "ground.webp", quality=94, method=6)
    image = Image.open(sheet)
    if image.mode != "RGBA" or image.getchannel("A").getextrema() != (0, 255):
        raise ValueError("The source sheet requires a real alpha channel")
    image.save(review / "sheet.webp", quality=95, method=6)
    mask = np.asarray(image.getchannel("A")) > 76
    split = valley(mask.sum(axis=1), image.height * row, image.height * 0.11)
    output = {}
    for y0, y1, kind in [(0, split, "npc"), (split, image.height, "prop")]:
        density = mask[y0:y1].sum(axis=0)
        step = image.width / count
        cuts = [0] + [valley(density, step * i, step * 0.27) for i in range(1, count)] + [image.width]
        for i, (x0, x1) in enumerate(zip(cuts, cuts[1:])):
            cell = image.crop((x0, y0, x1, y1))
            binary = cell.getchannel("A").point(lambda x: 255 if x > 70 else 0)
            # Tiny stray alpha at a sheet boundary should not move the anchor.
            bounds = binary.getbbox()
            if not bounds:
                raise ValueError((town, kind, i, "empty"))
            cell = cell.crop(bounds)
            key = f"v{town}_{kind}{i + 1}"
            path = asset / (key + ".webp")
            if kind == "npc":
                target_h = 37 if (town, i) == (18, 3) else 48
                cell.thumbnail((60, target_h), Image.Resampling.LANCZOS)
                frame = Image.new("RGBA", (64, 64))
                foot = 58
                head = foot - cell.height + 1
                frame.alpha_composite(cell, ((64 - cell.width) // 2, head))
                frame.save(path, lossless=True)
                output[key] = dict(w=64, h=64, foot=foot, head=head)
            else:
                cell.thumbnail((208, 208), Image.Resampling.LANCZOS)
                if (town, i) == (22, 0):
                    # 안마당에는 이미 우물이 있다. 같은 원화의 두레박만 꺼내 우물지기 옆에 둔다.
                    mask = Image.new("L", cell.size)
                    ImageDraw.Draw(mask).polygon(
                        [
                            (91, 42),
                            (99, 43),
                            (102, 50),
                            (109, 54),
                            (115, 62),
                            (120, 69),
                            (117, 98),
                            (112, 105),
                            (103, 109),
                            (86, 109),
                            (77, 105),
                            (71, 96),
                            (70, 68),
                            (77, 60),
                            (84, 52),
                            (90, 49),
                        ],
                        fill=255,
                    )
                    bucket = cell.copy()
                    bucket.putalpha(mask)
                    bucket = bucket.crop(mask.getbbox()).resize((99, 128), Image.Resampling.LANCZOS)
                    cell = Image.new("RGBA", cell.size)
                    cell.alpha_composite(
                        bucket, ((cell.width - bucket.width) // 2, cell.height - bucket.height)
                    )
                cell.save(path, lossless=True)
                output[key] = dict(w=cell.width, h=cell.height, foot=cell.height - 1)
            output[key]["src"] = "assets/villages/" + str(town) + "/" + path.name
    (HERE / f"art-{town}.json").write_text(json.dumps(output, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("town", type=int)
    p.add_argument("floor")
    p.add_argument("sheet")
    p.add_argument("--columns", type=int, default=5)
    p.add_argument("--row", type=float, default=0.5)
    args = p.parse_args()
    pack(args.town, args.floor, args.sheet, args.columns, args.row)
