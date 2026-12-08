"""Compile walk surfaces, two layouts per village and only their owned server rows.
Run from any directory: python build.py [--check]
"""

import csv
from collections import deque
from itertools import groupby
from pathlib import Path
import argparse
import json
import hashlib
import math
import os
import tempfile

from PIL import Image, ImageDraw
from io import BytesIO
from spans import span_art

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
DATA = ROOT / "Run/bin"
ASSETS = ROOT / "WebClient/assets/villages"
REVIEW = ROOT / "docs/art/maps/village-concepts/production"
SIZE = 84
# (parent, child, first portal id). A return appears immediately after the outgoing portal.
LINKS = [(0, 18, 35), (0, 19, 37), (19, 20, 39), (18, 21, 41), (20, 22, 43), (18, 23, 45), (19, 24, 47), (0, 20, 49)]
HOME = {18: (4, 42, 7, 42), 19: (51, 6, 51, 9), 20: (42, 81, 42, 78)}


def read_json(file):
    return json.loads(file.read_text(encoding="utf-8-sig"))


def table_digest(loaded_directory):
    digest = hashlib.sha256()
    for name in ("Map", "Block", "Portal", "Npc"):
        file = name + "Table.csv"
        current = (DATA / file).read_bytes()
        if (loaded_directory / file).read_bytes() != current:
            raise ValueError("QA server table mismatch: " + file)
        digest.update(current)
    return digest.hexdigest()


def village_tour_targets(villages):
    towns = {0, *villages}
    def rows(table):
        with (DATA / (table + "Table.csv")).open(encoding="utf-8-sig") as source:
            return list(csv.DictReader(line for line in source if line.strip() and not line.startswith("#")))
    edges = {int(r["portalId"]): (int(r["mapId"]), int(r["targetMapId"])) for r in rows("Portal")}
    # 마을 사이의 여러 필드는 순회하고, 막다른 사냥터 가지는 끝에서부터 제외한다.
    neighbors_by_map = {}
    for a, b in edges.values():
        neighbors_by_map.setdefault(a, set()).add(b)
        neighbors_by_map.setdefault(b, set()).add(a)
    pending = deque(a for a, exits in neighbors_by_map.items() if a not in towns and len(exits) <= 1)
    while pending:
        a = pending.popleft()
        for b in neighbors_by_map.pop(a, ()):
            neighbors_by_map[b].discard(a)
            if b not in towns and len(neighbors_by_map[b]) == 1:
                pending.append(b)
    stops = set(neighbors_by_map)
    links = {pid: (a, b) for pid, (a, b) in edges.items() if a in stops and b in stops}
    residents = {int(r["npcId"]) for r in rows("Npc") if int(r["mapId"]) in villages}
    return links, residents


def neighbors(tile):
    x, y = tile
    return ((x - 1, y), (x + 1, y), (x, y - 1), (x, y + 1))


def distances(start, floor):
    if start not in floor:
        return {}
    pending = deque([start])
    seen = {start: 0}
    while pending:
        at = pending.popleft()
        for p in neighbors(at):
            if p in floor and p not in seen:
                seen[p] = seen[at] + 1
                pending.append(p)
    return seen


def scenery_layers(d, check=None):
    """Lift roofs above a walkable underpass. Keep the original paint aligned at sub-tile precision."""
    mid = d["id"]
    writer = None if check is None else lambda file, data: update(file, data, check)
    art, objects = span_art(mid, d.get("spans", []), ASSETS / str(mid), writer)
    if not d.get("foreground"):
        return art, objects
    folder = ASSETS / str(mid)
    with Image.open(folder / "ground.webp") as im:
        image = im.convert("RGB")
    ppu = image.width / SIZE
    for key, outline, sample in d["foreground"]:
        pixels = [(round(x * ppu), round(y * ppu)) for x, y in outline]
        mask = Image.new("L", image.size)
        ImageDraw.Draw(mask).polygon(pixels, fill=255)
        bounds = mask.getbbox()
        mask = mask.crop(bounds)
        roof = image.crop(bounds)
        patch = image.crop(tuple(round(v * ppu) for v in sample))
        under = Image.new("RGB", roof.size)
        for y in range(0, under.height, patch.height):
            for x in range(0, under.width, patch.width):
                under.paste(patch, (x, y))
        left, _, right, bottom = bounds
        for suffix, base, flat in [("base", under, True), ("roof", roof, False)]:
            name = f"v{mid}_{key}_{suffix}"
            file = folder / (name + ".webp")
            base.putalpha(mask)
            if check is not None:
                buf = BytesIO()
                base.save(buf, format="WEBP", lossless=True, method=4)
                update(file, buf.getvalue(), check)
            art[name] = dict(
                src=f"assets/villages/{mid}/{file.name}",
                w=base.width,
                h=base.height,
                foot=base.height - 1,
                ppu=ppu,
                flat=flat,
            )
            objects.append([name, (left + right) / (2 * ppu), bottom / ppu])
    return art, objects


def layout(d, variant, art):
    v = d["variants"][variant]
    scale = 10
    canvas = Image.new("1", (SIZE * scale, SIZE * scale))
    draw = ImageDraw.Draw(canvas)
    lanes = list(d.get("lanes", []))
    for _, _, top, bottom, width in d.get("spans", []):
        lanes.append((width - 0.6, [top, bottom]))
    for width, points in lanes:
        radius = width * scale / 2
        line = [(round(x * scale), round(y * scale)) for x, y in points]
        draw.line(line, fill=1, width=round(2 * radius), joint="curve")
        for x, y in line:
            draw.ellipse((x - radius, y - radius, x + radius, y + radius), fill=1)
    for key, color in [("surfaces", 1), ("holes", 0)]:
        for poly in d.get(key, []):
            draw.polygon([(round(x * scale), round(y * scale)) for x, y in poly], fill=color)
    floor = {
        (x, y)
        for y in range(1, SIZE - 1)
        for x in range(1, SIZE - 1)
        if canvas.getpixel((x * scale + 5, y * scale + 5))
    }
    mid = d["id"]
    foreground, objects = scenery_layers(d)
    art = {**{k: dict(v) for k, v in art.items()}, **foreground}
    for index, x, y in v["props"]:
        name = f"v{mid}_prop{index}"
        objects.append([name, x, y])
        width = d["propWidths"][index - 1]
        art[name]["ppu"] = round(art[name]["w"] / width, 3)
        # Loose market goods and work gear can be passed behind. Only permanent fixtures take floor cells.
        if index not in d.get("solidProps", []):
            continue
        span, depth = d["feet"][index - 1]
        footprint = {
            (i, j)
            for i in range(math.floor(x - width), math.ceil(x + width) + 1)
            for j in range(math.floor(y - depth) - 1, math.ceil(y) + 1)
            if x - width * span <= i + 0.5 <= x + width * span and y - depth <= j + 0.5 <= y
        }
        floor.difference_update(footprint)
    entry = tuple(v["entry"])
    component = set(distances(entry, floor))
    isolated = floor - component
    if len(isolated) > 5:
        raise ValueError((mid, variant, "disconnected", len(isolated), sorted(isolated)[:9]))
    floor = component
    for x, y in d.get("waterProbes", []):
        if (x, y) in floor:
            raise ValueError((mid, variant, "walkable water", x, y))
    checkpoints = [v["entry"], v["return"], v["feature"], *v["npcs"], *sum(v["routes"], [])]
    for out in d.get("outlets", {}).values():
        checkpoints.extend((out[:2], out[2:]))
    for pt in checkpoints:
        if tuple(pt) not in floor:
            close = min(floor, key=lambda p: math.dist(pt, p)) if floor else None
            raise ValueError((mid, variant, pt, "not walkable; nearest", close))
    if len(v["npcs"]) != len(d["roster"]):
        raise ValueError((mid, "resident count"))
    residents = [f"v{mid}_npc{i + 1}" for i in range(len(d["roster"]))]
    for name, s in art.items():
        if not (ROOT / "WebClient" / s["src"]).is_file():
            raise FileNotFoundError(s["src"])
    manifest = dict(
        cornerAssist=True,
        cells=SIZE / 1.5,
        groundImage=f"assets/villages/{mid}/ground.webp",
        objects=objects,
        art=art,
        residents=residents,
        layers=[],
        trees=[],
    )
    if detail := d.get("groundDetail"):
        sprite = f"v{mid}_ground_detail"
        with Image.open(ROOT / "WebClient" / detail["src"]) as image:
            art[sprite] = dict(src=detail["src"], w=image.width, h=image.height, ppu=detail["ppu"])
        manifest["groundDetail"] = dict(sprite=sprite, x=detail["x"], y=detail["y"])
    lengths = []
    for route in v["routes"]:
        at = entry
        length = 0
        for waypoint in route:
            to = tuple(waypoint)
            length += distances(at, floor)[to]
            at = to
        lengths.append(length)
    widths = []
    for x, y, dx, dy in d["crossings"]:
        if (x, y) not in floor or abs(dx) + abs(dy) != 1:
            raise ValueError((mid, variant, "bad cross section", x, y))
        width = 1
        for sign in (-1, 1):
            a, b = x + dx * sign, y + dy * sign
            while (a, b) in floor:
                width += 1
                a, b = a + dx * sign, b + dy * sign
        widths.append(width)
    return (
        floor,
        manifest,
        dict(openCells=len(floor), routeSteps=lengths, passageWidths=widths, isolatedSlivers=len(isolated)),
    )


def rectangles(floor):
    result = []
    latest = {}
    for y in range(SIZE):
        solid = [x for x in range(SIZE) if (x, y) not in floor]
        for _, items in groupby(enumerate(solid), lambda p: p[1] - p[0]):
            vals = [p[1] for p in items]
            key = (vals[0], vals[-1])
            rect = latest.get(key)
            if rect and rect[3] == y - 1:
                rect[3] = y
            else:
                rect = [key[0], y, key[1], y]
                latest[key] = rect
                result.append(rect)
    return result


def update(file, content, check):
    if file.is_file() and file.read_bytes() == content:
        return
    if check:
        raise ValueError("stale: " + str(file))
    file.parent.mkdir(exist_ok=True, parents=True)
    fd, staged = tempfile.mkstemp(dir=file.parent, prefix=file.name + ".", suffix=".tmp")
    try:
        with os.fdopen(fd, "wb") as tmp:
            tmp.write(content)
        os.replace(staged, file)
    finally:
        Path(staged).unlink(missing_ok=True)


def table_content(name, ids, rows):
    file = DATA / (name + "Table.csv")
    original = file.read_bytes()
    lines = original.splitlines(keepends=True)
    owned = {str(k).encode() for k in ids}
    encoded = [",".join(map(str, r)).encode("utf-8") for r in rows]
    matches = lambda line: line.split(b",", 1)[0] in owned
    if [line.rstrip(b"\r\n") for line in lines if matches(line)] == encoded:
        return file, original
    kept = [line for line in lines if not matches(line)]
    eol = b"\r\n" if b"\r\n" in original else b"\n"
    prefix = b"".join(kept)
    if prefix and not prefix.endswith(b"\n"):
        prefix += eol
    body = b"".join(row + eol for row in encoded)
    return file, prefix + body


def compile_all(check):
    docs = {d["id"]: d for d in (read_json(p) for p in sorted(HERE.glob("[0-9][0-9].json")))}
    maps, npcs, portals, blocks = [], [], [], []
    manifests = {}
    reports = {}
    for mid, d in docs.items():
        art = read_json(HERE / f"art-{mid}.json")
        scenery_layers(d, check)
        variants = {}
        for name, v in d["variants"].items():
            floor, manifest, metrics = layout(d, name, art)
            variants[name] = dict(layout=v, metrics=metrics, objects=manifest["objects"])
            if name == d["selected"]:
                manifests[mid] = manifest
                x, y = v["entry"]
                maps.append([mid, SIZE, SIZE, "town", x, y, x, y])
                blocks.extend([mid, *r, "village_solid"] for r in rectangles(floor))
                for i, (npc, pxy) in enumerate(zip(d["roster"], v["npcs"])):
                    ident, title, line = npc
                    if "," in title + line:
                        raise ValueError("unquoted comma: " + title)
                    npcs.append([ident, mid, *pxy, 2, title, manifest["residents"][i], line, 0])
        reports[mid] = dict(selected=d["selected"], reason=d["reason"], source=d["source"], variants=variants)
    # A village owns its gate and its arrival point. An intervening field owns the other end of each portal.
    portal_lines = (DATA / "PortalTable.csv").read_text(encoding="utf-8-sig").splitlines()
    current_rows = (line.split(",") for line in portal_lines if line[:1].isdigit())
    current = {int(r[0]): r for r in current_rows}
    for parent, child, pid in LINKS:
        if child not in docs:
            continue
        cfg = docs[child]
        cv = cfg["variants"][cfg["selected"]]
        station = HOME[child] if parent == 0 else docs[parent]["outlets"][str(child)]
        reverse = cfg.get("outlets", {}).get(str(parent), [*cv["return"], *cv["entry"]])
        parent_name = "초가마을" if parent == 0 else docs[parent]["name"]
        field = int(current[pid][5]) if pid in current else child
        if field != child:
            if int(current[pid + 1][5]) != field:
                raise ValueError(("inconsistent field link", pid, child))
            for key, town, outlet, name in ((pid, parent, station, parent_name), (pid+1, child, reverse, cfg["name"])):
                back, = [r for r in current.values() if int(r[1]) == field and int(r[5]) == town]
                portals.append([key, town, *outlet[:2], 2, *current[key][5:]])
                portals.append([int(back[0]), field, int(back[2]), int(back[3]), int(back[4]), town, *outlet[2:], name])
            continue
        portals.extend(
            [
                [pid, parent, *station[:2], 2, child, *reverse[2:], cfg["name"]],
                [pid + 1, child, *reverse[:2], 2, parent, *station[2:], parent_name],
            ]
        )
    portals.sort(key=lambda r: r[0])
    files = [
        table_content("Map", set(docs), maps),
        table_content("Block", set(docs), blocks),
        table_content("Npc", {r[0] for r in npcs}, npcs),
        table_content("Portal", {r[0] for r in portals}, portals),
    ]
    # F chooses the closest interaction. Include existing residents of the starting village.
    actors = [
        line.split(",")
        for line in files[2][1].decode("utf-8-sig").splitlines()
        if line.split(",", 1)[0].isdigit()
    ]
    for portal_id, source, x, y, radius, *_ in portals:
        for npc in actors:
            if int(npc[1]) == source and math.dist((x, y), (int(npc[2]), int(npc[3]))) <= radius + int(
                npc[4]
            ):
                raise ValueError(("overlapping F interaction", portal_id, npc[0], npc[5]))
    dump = lambda v: json.dumps(v, ensure_ascii=False, separators=(",", ":"))
    files.append(
        (
            ASSETS / "maps.js",
            (
                "// tools/town/villages/build.py\nif (window.TOWN) Object.assign(window.TOWN.maps,"
                + dump(manifests)
                + ");\n"
            ).encode(),
        )
    )
    for mid, report in reports.items():
        files.append(
            (
                REVIEW / str(mid) / "layouts.json",
                (json.dumps(report, ensure_ascii=False, indent=2) + "\n").encode(),
            )
        )
    for f, content in files:
        update(f, content, check)
    for mid, report in reports.items():
        print(mid, report["selected"], {k: v["metrics"] for k, v in report["variants"].items()})


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--check", action="store_true")
    compile_all(p.parse_args().check)
