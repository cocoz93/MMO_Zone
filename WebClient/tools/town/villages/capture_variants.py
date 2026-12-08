"""Capture A and B through live.html?snap with the normal camera and HUD.
Serve only on a loopback ephemeral port. Unselected data never enters the world tables.
"""

import argparse
import base64
import csv
import io
import json
import os
import subprocess
import tempfile
import threading
import time
import urllib.request
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import urlsplit

import websocket
from PIL import Image
from build import ASSETS, DATA, HERE, REVIEW, ROOT, SIZE, layout, read_json

WEB = ROOT / "WebClient"
CHROME = Path(os.environ.get("PROGRAMFILES", "C:/Program Files")) / "Google/Chrome/Application/chrome.exe"


def shots(mid):
    if mid == 17:
        roster = []
        with (DATA / "NpcTable.csv").open(encoding="utf-8-sig") as f:
            for row in csv.DictReader(l for l in f if not l.startswith("#") and l.strip()):
                if row["mapId"] == "17":
                    roster.append((int(row["npcId"]), [float(row["x"]), float(row["y"])]))
        for variant in ("A", "B"):
            override = (
                "window.TOWN.maps[17].objects=window.TOWN.maps[17].objects.filter(o=>o[0]!=='pass_filings');"
                if variant == "A"
                else ""
            )
            positions = {"entry": [8, 35], "feature": [27, 34], "overview": [30, 30]}
            if variant == "B":
                positions["roster"] = [30, 30]
            yield variant, override, roster, positions
        return
    d = read_json(HERE / f"{mid}.json")
    art = read_json(HERE / f"art-{mid}.json")
    for variant, v in d["variants"].items():
        _, manifest, _ = layout(d, variant, art)
        js = f"window.TOWN.maps[{mid}]=" + json.dumps(manifest) + ";"
        roster = [(r[0], p) for r, p in zip(d["roster"], v["npcs"])]
        yield variant, js, roster, {"entry": v["entry"], "feature": v["feature"], "overview": [42, 42]}


def capture(maps, profile):
    state = {}

    class Handler(SimpleHTTPRequestHandler):
        def do_GET(self):
            path = urlsplit(self.path).path
            if path == "/live.html" and state.get("portraits"):
                page = (WEB / "live.html").read_text(encoding="utf-8")
                hook = "    render(1.0);"
                if page.count(hook) != 1:
                    raise RuntimeError("Snapshot render hook changed")
                page = page.replace(
                    hook, "    ctx.clearRect(0,0,W,H); for(const o of others.values()) drawChar(o,false,1.0);"
                )
                data = page.encode()
                mime = "text/html; charset=utf-8"
            elif path == "/live.html" and state.get("mapOnly"):
                # Export the depth-sorted world pass before labels and HUD, only on this preview server.
                page = (WEB / "live.html").read_text(encoding="utf-8")
                before = "  drawOverheads();"
                player = "  if(self) view.push("
                if page.count(before) != 1 or page.count(player) != 1:
                    raise RuntimeError("World render hooks changed")
                page = page.replace(before, "  ctx.restore(); return;").replace(
                    player, "  if(false) view.push("
                )
                # The preview camera sits in the center, which can be a well or house.
                page = page.replace("drawProp(it.pr, me, !me &&", "drawProp(it.pr, false, false &&")
                data = page.encode()
                mime = "text/html; charset=utf-8"
            elif path == "/assets/villages/maps.js":
                data = (ASSETS / "maps.js").read_bytes() + state["override"].encode()
                mime = "application/javascript"
            elif path == "/qa-snapshot.json":
                data = json.dumps(state["snap"]).encode()
                mime = "application/json"
            elif (
                path.startswith("/data/")
                and Path(path).name.endswith(".csv")
                and (DATA / Path(path).name).is_file()
            ):
                data = (DATA / Path(path).name).read_bytes()
                if path.endswith("/PortalTable.csv") and state.get("portals"):
                    # The temporary return portal moves with the entrance in each variant.
                    lines = data.decode("utf-8-sig").splitlines()
                    mid, pt = state["portals"]
                    for i, line in enumerate(lines):
                        r = line.split(",")
                        if len(r) == 9 and r[0].isdigit() and int(r[1]) == mid and int(r[5]) < mid:
                            r[2:4] = map(str, pt)
                            lines[i] = ",".join(r)
                            break
                    data = ("\n".join(lines) + "\n").encode()
                mime = "text/csv; charset=utf-8"
            else:
                return super().do_GET()
            self.send_response(200)
            self.send_header("Content-Type", mime)
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)

        def log_message(self, *args):
            pass

    with ThreadingHTTPServer(("127.0.0.1", 0), partial(Handler, directory=str(WEB))) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        proc = subprocess.Popen(
            [
                str(CHROME),
                "--headless=new",
                "--disable-gpu",
                "--no-first-run",
                "--no-default-browser-check",
                "--remote-debugging-port=0",
                "--user-data-dir=" + str(profile),
                "--window-size=1280,850",
                "about:blank",
            ],
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        try:
            until = time.monotonic() + 25
            while not (profile / "DevToolsActivePort").exists():
                if time.monotonic() > until:
                    raise TimeoutError("Chrome startup")
                time.sleep(0.1)
            port = (profile / "DevToolsActivePort").read_text().splitlines()[0]
            tab = json.load(urllib.request.urlopen(f"http://127.0.0.1:{port}/json/list"))[0]
            ws = websocket.create_connection(tab["webSocketDebuggerUrl"], suppress_origin=True, timeout=45)
            serial = 0

            def call(method, **params):
                nonlocal serial
                serial += 1
                ws.send(json.dumps(dict(id=serial, method=method, params=params)))
                while True:
                    msg = json.loads(ws.recv())
                    if msg.get("id") == serial:
                        if "error" in msg:
                            raise RuntimeError(msg["error"])
                        return msg.get("result")

            call("Page.enable")
            for mid in maps:
                size = 60 if mid == 17 else SIZE
                out = REVIEW / str(mid)
                out.mkdir(exist_ok=True, parents=True)
                for variant, override, roster, positions in shots(mid):
                    state["override"] = override
                    state["portals"] = (
                        None
                        if mid == 17
                        else (mid, read_json(HERE / f"{mid}.json")["variants"][variant]["return"])
                    )
                    for label, (x, y) in positions.items():
                        state["mapOnly"] = label == "overview"
                        state["portraits"] = label == "roster"
                        actors = (
                            [(npc, [17.5 + j * 5, 30]) for j, (npc, _) in enumerate(roster)]
                            if state["portraits"]
                            else roster
                        )
                        state["snap"] = dict(
                            zone=dict(mapId=mid, channel=0, mapWidth=size, mapHeight=size, sectorSize=20),
                            self=dict(id=1, disp=87, color=0, x=x, y=y, dir=2, moveState=0, speed=7),
                            players=[
                                dict(
                                    id=1000 + i,
                                    defId=i,
                                    disp=2,
                                    color=0,
                                    x=p[0],
                                    y=p[1],
                                    dir=2,
                                    moveState=0,
                                    speed=0,
                                )
                                for i, p in actors
                            ],
                        )
                        rows = size if label == "overview" else 22
                        url = f"http://127.0.0.1:{server.server_port}/live.html?snap&ui=1&rows={rows}&file=qa-snapshot.json&case={mid}{variant}{label}"
                        call("Page.navigate", url=url)
                        end = time.monotonic() + 60
                        while True:
                            expression = "document.readyState==='complete'&&document.querySelector('[data-png]')?.getAttribute('data-png')"
                            r = call("Runtime.evaluate", expression=expression, returnByValue=True)[
                                "result"
                            ].get("value")
                            if isinstance(r, str) and r.startswith("data:image"):
                                break
                            if time.monotonic() > end:
                                raise TimeoutError(url)
                            time.sleep(0.15)
                        im = Image.open(io.BytesIO(base64.b64decode(r.split(",", 1)[1])))
                        if state["portraits"]:
                            zoom = im.height / 22
                            for ident, (px, _) in actors:
                                cx = round(im.width / 2 + (px - 30) * zoom)
                                cy = round(im.height / 2)
                                portrait = im.crop((cx - 58, cy - 103, cx + 58, cy + 13))
                                portrait.save(out / f"npc-{ident}.webp", lossless=True)
                            continue
                        im = im.convert("RGB")
                        if state["mapOnly"]:
                            left = (im.width - im.height) // 2
                            im = im.crop((left, 0, left + im.height, im.height))
                        im.save(out / f"{variant}-{label}.webp", quality=90)
                    print(mid, variant, flush=True)
            ws.close()
        finally:
            proc.terminate()
            proc.wait()
            server.shutdown()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("maps", type=int, nargs="+")
    with tempfile.TemporaryDirectory(prefix="village-layout-camera-", ignore_cleanup_errors=True) as p:
        capture(parser.parse_args().maps, Path(p))
