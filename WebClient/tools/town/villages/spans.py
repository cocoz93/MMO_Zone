"""Authored timber walkways and cloud stairs. Width is shared with the server walk mask."""

from PIL import Image, ImageDraw
from io import BytesIO


def span_art(mid, spans, folder, write=None):
    art, objects = {}, []
    style = {
        "timber": dict(
            edge="#593e2f",
            top="#cd9c60",
            mid="#ae7c54",
            lip="#745039",
            post="#795336",
            shine="#e0bb80",
            rise=9,
        ),
        "cloud": dict(
            edge="#917453",
            top="#fff2df",
            mid="#f5dfd1",
            lip="#c3a599",
            post="#af7835",
            shine="#f7d276",
            rise=10,
        ),
    }
    ppu = 20
    for key, kind, top, bottom, width in spans:
        x0, y0 = top
        x1, y1 = bottom
        colors = style[kind]
        margin = 0.7
        left = min(x0, x1) - width / 2 - margin
        right = max(x0, x1) + width / 2 + margin
        start = y0 - margin
        end = y1 + 0.2
        im = Image.new("RGBA", (round((right - left) * ppu), round((end - start) * ppu)))
        draw = ImageDraw.Draw(im)
        yfirst = round((y0 - start) * ppu)
        ylast = round((y1 - start) * ppu)

        def limits(y):
            t = (y - yfirst) / (ylast - yfirst)
            cx = x0 + (x1 - x0) * t
            return round((cx - left - width / 2) * ppu), round((cx - left + width / 2) * ppu)

        for y in range(yfirst, ylast + 1):
            a, b = limits(y)
            grain = (y - yfirst) % colors["rise"]
            tone = colors["lip"] if grain < 2 else colors["top"] if grain == 2 else colors["mid"]
            draw.line((a, y, b, y), fill=tone)
            if 3 < grain < 6:
                offset = (y // colors["rise"] * 19) % 37
                for x in range(a + 5 + offset, b - 7, 39):
                    draw.line((x, y, min(b - 3, x + 8), y), fill=colors["top"])
        for side in (0, 1):
            a = limits(yfirst)[side]
            b = limits(ylast)[side]
            draw.line((a, yfirst, b, ylast), fill=colors["edge"], width=5)
            draw.line((a, yfirst - 5, b, ylast - 5), fill=colors["shine"], width=3)
            for y in list(range(yfirst, ylast - 9, 32)) + [ylast]:
                x = limits(y)[side]
                draw.rectangle((x - 2, y - 11, x + 2, y), fill=colors["post"], outline=colors["edge"])
                draw.ellipse((x - 3, y - 13, x + 3, y - 9), fill=colors["shine"], outline=colors["edge"])
        name = f"v{mid}_{key}"
        file = folder / (name + ".webp")
        if write:
            buf = BytesIO()
            im.save(buf, format="WEBP", lossless=True)
            write(file, buf.getvalue())
        art[name] = dict(
            src=f"assets/villages/{mid}/{file.name}",
            w=im.width,
            h=im.height,
            foot=im.height - 1,
            ppu=ppu,
            flat=True,
        )
        objects.append([name, left + im.width / (2 * ppu), start + im.height / ppu])
    return art, objects
