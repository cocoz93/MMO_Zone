import base64
import csv
import json
import math
import sys
import time
import urllib.request
import subprocess
import tempfile

sys.stdout.reconfigure(encoding="utf-8")
from collections import deque
from pathlib import Path
import websocket
from build import LINKS, table_digest, village_tour_targets

root = Path(__file__).resolve().parents[4]
qa = Path(sys.argv[1])
loaded_tables = table_digest(qa / "bin")
ports = json.loads((qa / "ports.json").read_text())
output = root / "docs/art/maps/village-concepts/production"
tour_only = "--world" in sys.argv[2:]
targets = [int(arg) for arg in sys.argv[2:] if arg != "--world"] or [18]
http = ports["http"]
scratch = tempfile.TemporaryDirectory(prefix="browser-", dir=qa, ignore_cleanup_errors=True)
profile = Path(scratch.name)
chrome = subprocess.Popen(
    [
        r"C:\Program Files\Google\Chrome\Application\chrome.exe",
        "--headless=new",
        "--disable-gpu",
        "--disable-component-update",
        "--disable-background-networking",
        "--disk-cache-size=8388608",
        "--no-first-run",
        "--no-default-browser-check",
        "--disable-background-timer-throttling",
        "--disable-renderer-backgrounding",
        "--disable-backgrounding-occluded-windows",
        "--remote-debugging-address=127.0.0.1",
        "--remote-debugging-port=0",
        "--user-data-dir=" + str(profile),
        "--window-size=1280,850",
        "about:blank",
    ],
    stdout=subprocess.DEVNULL,
    stderr=subprocess.DEVNULL,
)


def until(fn, t=25):
    end = time.monotonic() + t
    val = None
    while time.monotonic() < end:
        val = fn()
        if val:
            return val
        time.sleep(0.07)
    raise RuntimeError("time limit: " + str(val))


def run():
    port = int(
        until(
            lambda: (
                (profile / "DevToolsActivePort").read_text().splitlines()[0]
                if (profile / "DevToolsActivePort").exists()
                else 0
            )
        )
    )
    tab = json.load(urllib.request.urlopen(f"http://127.0.0.1:{port}/json/list"))[0]
    ws = websocket.create_connection(tab["webSocketDebuggerUrl"], suppress_origin=True, timeout=35)
    seq = 0
    events = []
    errors = []

    def recv():
        obj = json.loads(ws.recv())
        if "method" in obj:
            if obj["method"] == "Debugger.paused":
                events.append(obj)
            if obj["method"] == "Runtime.exceptionThrown":
                errors.append(str(obj)[:1000])
        return obj

    def call(method, **p):
        nonlocal seq
        seq += 1
        n = seq
        ws.send(json.dumps({"id": n, "method": method, "params": p}))
        while True:
            msg = recv()
            if msg.get("id") == n:
                if "error" in msg:
                    raise RuntimeError(msg["error"])
                return msg.get("result", {})

    def evaluate(s):
        msg = call("Runtime.evaluate", expression=s, returnByValue=True)
        if "exceptionDetails" in msg:
            raise RuntimeError(msg)
        return msg["result"].get("value")

    call("Runtime.enable")
    call("Page.enable")
    call("Debugger.enable")
    line = next(
        i
        for i, l in enumerate((root / "WebClient/live.html").read_text(encoding="utf-8").splitlines())
        if "ctx.clearRect(0,0,W,H); PANELS.length=0" in l
    )
    bp = call(
        "Debugger.setBreakpointByUrl", urlRegex=rf"http://127\.0\.0\.1:{http}/live\.html.*", lineNumber=line
    )["breakpointId"]
    call(
        "Page.navigate",
        url=f"http://127.0.0.1:{http}/live.html?account=0&ui=1&ws=ws://127.0.0.1:{ports['ws']}",
    )
    while not events:
        recv()
    frame = events.pop()["params"]["callFrames"][0]["callFrameId"]
    # Only observe game state; every action below is a normal mouse click or key event.
    snap = call(
        "Debugger.evaluateOnCallFrame",
        callFrameId=frame,
        expression="""((tx, ty) => {
    const x = sx(tx), y = sy(ty), map = townMap();
    const button = jobPicking() && jobLayout().btns[0];
    const workers = [], res = [], roof = [];
    for (const actor of others.values()) {
        const look = npcOf(actor)?.look;
        if (!look) continue;
        if (map?.workers?.[look]) {
            const pose = charPose(actor, rowOf(actor.dir), performance.now() / 1000, null);
            workers.push([actor.defId, pose.sheet === TOWN_SPRITE[look]?.im, pose.frame]);
        } else if (map?.residents?.includes(look)) {
            res.push([actor.defId, charPose(actor, rowOf(actor.dir), 0, null).sheet === TOWN_SPRITE[look]?.im]);
        }
    }
    if (tx === -1 && self) {
        for (const [name, ox, oy] of map?.objects ?? []) {
            const sprite=TOWN_SPRITE[name];
            if(!sprite || sprite.flat) continue;
            const halfWidth=Math.ceil(sprite.w/(2*(sprite.ppu||24)))+1;
            const height=Math.ceil(sprite.h/(sprite.ppu||24))+1;
            for (let ix = Math.floor(ox) - halfWidth; ix <= ox + halfWidth; ix++) {
                for (let iy = Math.floor(oy) - height; iy < oy; iy++) {
                    if (walkFree(ix, iy) && coversBody({name, x: ox, y: oy}, ix+.5, iy+.5, SEE_BODY)) {
                        roof.push([name, ix, iy]);
                    }
                }
            }
        }
    }
    return {
        job: button && [(button.x + button.w/2) * UI_SCALE, (button.y + button.h/2) * UI_SCALE],
        map: ZONE.mapId, name: mapName(ZONE.mapId), self: self && [self.x, self.y], open: ws?.readyState,
        xy: [x*UI_SCALE, y*UI_SCALE], vis: x>5 && x<W-5 && y>5 && y<H-5 && !PANELS.some(r=>inRect(x,y,r)),
        walk: !!walk.path, menu: shop.mode, def: shopNpc()?.o.defId ?? 0, greeting: shopNpc()?.n?.greeting ?? '',
        portal: portalInReach()?.id ?? 0, err: document.documentElement.dataset.err ?? '',
        missing: map?.objects.filter(o => !TOWN_SPRITE[o[0]]).map(o => o[0]) ?? [],
        cover: self && map ? townProps(map).filter(o => o.kind === 'town' && o.y > self.ry && coversMe(o)).map(o=>o.name) : [],
        floor: TOWN_GROUND.has(ZONE.mapId) || !!huntMap(), workers, res, roof
    };
})""",
    )["result"]["objectId"]
    call("Debugger.removeBreakpoint", breakpointId=bp)
    call("Debugger.resume")

    def state(x=0, y=0):
        res = call(
            "Runtime.callFunctionOn",
            objectId=snap,
            functionDeclaration="function(x,y){return this(x,y)}",
            arguments=[{"value": x}, {"value": y}],
            returnByValue=True,
        )
        if "exceptionDetails" in res:
            raise RuntimeError(res)
        return res["result"]["value"]

    def key(code, down):
        k = {"KeyF": "f", "Escape": "Escape"}.get(code, code)
        vk = {"KeyF": 70, "Escape": 27, "ArrowUp": 38, "ArrowDown": 40, "ArrowLeft": 37, "ArrowRight": 39}[
            code
        ]
        call(
            "Input.dispatchKeyEvent",
            type="keyDown" if down else "keyUp",
            code=code,
            key=k,
            windowsVirtualKeyCode=vk,
            nativeVirtualKeyCode=vk,
        )

    def tap(code):
        key(code, True)
        time.sleep(0.08)
        key(code, False)

    def screenshot(name):
        image = call("Page.captureScreenshot", format="png")["data"]
        dest = output / str(state()["map"])
        dest.mkdir(parents=True, exist_ok=True)
        from PIL import Image
        import io

        Image.open(io.BytesIO(base64.b64decode(image))).convert("RGB").save(
            dest / (name + ".webp"), quality=90
        )

    def rows(name):
        with (root / "Run/bin" / (name + ".csv")).open(encoding="utf-8-sig") as f:
            return list(csv.DictReader(l for l in f if l.strip() and not l.startswith("#")))

    map_sizes = {int(r["mapId"]): (int(r["width"]), int(r["height"])) for r in rows("MapTable")}
    blocks = {mid: set() for mid in map_sizes}
    for r in rows("BlockTable"):
        mid = int(r["mapId"])
        bb = blocks[mid]
        for y in range(int(r["y0"]), int(r["y1"]) + 1):
            for x in range(int(r["x0"]), int(r["x1"]) + 1):
                bb.add((x, y))

    def path(mid, a, b):
        prev = {a: None}
        q = deque([a])
        width, height = map_sizes[mid]
        while q and b not in prev:
            x, y = q.popleft()
            for c in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
                if 0 <= c[0] < width-1 and 0 <= c[1] < height-1 and c not in blocks[mid] and c not in prev:
                    prev[c] = (x, y)
                    q.append(c)
        assert b in prev, (a, b)
        out = []
        pt = b
        while pt != a:
            out.append(pt)
            pt = prev[pt]
        return out[::-1]

    def pos(s):
        return tuple(int(v) for v in s["self"])

    def move(x, y):
        target = (x, y)
        for _ in range(70):
            s = state()
            current = pos(s)
            if current == target:
                return
            if s["menu"]:
                tap("Escape")
            cells = path(s["map"], current, target)
            for pt in reversed(cells[:9]):
                z = state(pt[0] + 0.5, pt[1] + 0.5)
                if z["vis"]:
                    break
            else:
                pt = cells[0]
                z = {"vis": False}
            if z["vis"]:
                X, Y = z["xy"]
                call("Input.dispatchMouseEvent", type="mousePressed", x=X, y=Y, button="left", clickCount=1)
                call("Input.dispatchMouseEvent", type="mouseReleased", x=X, y=Y, button="left", clickCount=1)
                time.sleep(0.12)
                until(lambda: not state()["walk"], 12)
            if pos(state()) == current:
                adj = cells[0]
                dx = adj[0] - current[0]
                dy = adj[1] - current[1]
                code = (
                    "ArrowRight"
                    if dx == 1
                    else "ArrowLeft"
                    if dx == -1
                    else "ArrowDown"
                    if dy == 1
                    else "ArrowUp"
                )
                if state()["menu"]:
                    tap("Escape")
                key(code, True)
                try:
                    until(lambda: pos(state()) != current, 1.8)
                finally:
                    key(code, False)
        raise RuntimeError(("could not reach", target, state()))

    def visit(id, x, y, name, greeting):
        move(x, y)
        s = state()
        if s["menu"]:
            tap("Escape")
        tap("KeyF")
        until(
            lambda: state()["def"] == id and state()["menu"] == "menu" and state()["greeting"] == greeting, 3
        )
        print("대화", name, state()["self"], flush=True)
        if id in first_ids and not tour_only:
            screenshot("dialog")
        tap("Escape")

    until(lambda: state()["self"] is not None, 25)
    job_button = state()["job"]
    if job_button:
        x, y = job_button
        call("Input.dispatchMouseEvent", type="mousePressed", x=x, y=y, button="left", clickCount=1)
        call("Input.dispatchMouseEvent", type="mouseReleased", x=x, y=y, button="left", clickCount=1)
        until(lambda: not state()["job"])
    portals = rows("PortalTable")
    npcrows = rows("NpcTable")
    hops = []
    all_dialogs = []
    start_map = state()["map"]
    first_ids = {4, 10, 15, 20, 24, 29, 34, 39}

    def portal_to(dest):
        mid = state()["map"]
        opts = [r for r in portals if int(r["mapId"]) == mid and int(r["targetMapId"]) == dest]
        assert len(opts) == 1, (mid, dest)
        r = opts[0]
        move(int(r["x"]), int(r["y"]))
        assert state()["portal"] == int(r["portalId"]), (r, state())
        tap("KeyF")
        until(
            lambda: (
                state()["map"] == dest
                and math.dist(state()["self"], (int(r["targetX"]), int(r["targetY"]))) < 2.1
            ),
            12,
        )
        if dest >= 17:
            until(lambda: state()["floor"] and not state()["missing"], 8)
        hops.append([mid, dest, int(r["portalId"])])
        print("PORTAL", mid, dest, flush=True)

    def travel(dest):
        start = state()["map"]
        q = deque([start])
        prev = {start: None}
        while q and dest not in prev:
            a = q.popleft()
            for r in portals:
                t = int(r["targetMapId"])
                if int(r["mapId"]) == a and t not in prev:
                    prev[t] = a
                    q.append(t)
        seq = []
        t = dest
        while t != start:
            seq.append(t)
            t = prev[t]
        for t in reversed(seq):
            portal_to(t)

    def collision(mid, at, corner=False):
        options = []
        n = 60 if mid == 17 else 84
        for x, y in blocks[mid]:
            for dx, dy, code in [
                (1, 0, "ArrowRight"),
                (-1, 0, "ArrowLeft"),
                (0, 1, "ArrowDown"),
                (0, -1, "ArrowUp"),
            ]:
                pt = x - dx, y - dy
                if 1 <= pt[0] < n - 2 and 1 <= pt[1] < n - 2 and pt not in blocks[mid]:
                    exits = []
                    for sx, sy in ((dy, -dx), (-dy, dx)):
                        side = pt[0] + sx, pt[1] + sy
                        if side not in blocks[mid] and (side[0]+dx, side[1]+dy) not in blocks[mid]:
                            exits.append(side)
                    if (len(exits) == 1) != corner:
                        continue
                    if corner and (code != "ArrowUp" or (exits[0][0], exits[0][1]-2) in blocks[mid]):
                        continue
                    options.append((math.dist(pt, at), pt, code, exits))
        for _, pt, code, exits in sorted(options)[:20]:
            try:
                path(mid, pos(state()), pt)
            except AssertionError:
                continue
            move(*pt)
            key(code, True)
            try:
                if corner:
                    until(lambda: pos(state())[0] == exits[0][0] and pos(state())[1] < pt[1], 2.5)
                else:
                    time.sleep(0.55)
            finally:
                key(code, False)
            time.sleep(0.22)
            if corner:
                end = pos(state())
                assert end[0] == exits[0][0] and end[1] < pt[1] and end not in blocks[mid], (pt, end)
                time.sleep(0.22)
                assert pos(state()) == end, ("key release", mid, end, state()["self"])
                return [list(pt), code, list(end)]
            assert pos(state()) == pt, (mid, pt, code, state()["self"])
            return [list(pt), code]
        raise RuntimeError("no adjacent boundary")

    if set(targets) == set(range(17, 25)) and start_map != 0:
        travel(0)
        hops.clear()
        start_map = state()["map"]
    for mid in targets:
        travel(mid)
        if tour_only:
            for npc in (r for r in npcrows if int(r["mapId"]) == mid):
                ident = int(npc["npcId"])
                visit(ident, int(npc["x"]), int(npc["y"]), npc["name"], npc["greeting"])
                all_dialogs.append(ident)
            continue
        s = state()
        assert s["map"] == mid and s["open"] == 1 and not s["err"], s
        print("ENTER", mid, s["name"], s["self"], flush=True)
        screenshot("entry")
        if mid == 17:
            routes = [
                [(6, 33), (5, 30), (6, 28), (10, 26), (16, 25), (20, 25), (23, 27), (26, 29), (27, 34)],
                [
                    (48, 33),
                    (52, 33),
                    (50, 27),
                    (50, 24),
                    (52, 19),
                    (54, 15),
                    (53, 13),
                    (46, 12),
                    (36, 11),
                    (26, 11),
                    (20, 13),
                    (18, 17),
                    (17, 20),
                    (16, 22),
                ],
            ]
            feature = [27, 34]
        else:
            d = json.loads((root / f"WebClient/tools/town/villages/{mid}.json").read_text(encoding="utf-8"))
            assert s["name"] == d["name"], (s["name"], d["name"])
            chosen = d["variants"][d["selected"]]
            routes = chosen["routes"]
            feature = chosen["feature"]
        for idx, route in enumerate(routes):
            if mid != 17:
                move(*chosen["entry"])
            for pt in route:
                move(*pt)
            print("WALK", mid, idx, flush=True)
        move(*feature)
        time.sleep(0.25)
        screenshot("feature")
        if mid == 17:
            workers = {}
            for _ in range(18):
                for ident, custom, phase in state()["workers"]:
                    assert custom, (ident, phase)
                    workers.setdefault(ident, set()).add(phase)
                time.sleep(0.1)
            assert workers == {5: {0, 1}, 6: {0, 1}, 9: {0, 1}}, workers
        if mid == 21:
            move(39, 50)
            screenshot("whirlpool")
        residents = []
        for r in npcrows:
            if int(r["mapId"]) != mid:
                continue
            ident = int(r["npcId"])
            x, y = int(r["x"]), int(r["y"])
            options = [(x, y + 1), (x - 1, y), (x + 1, y), (x, y - 1), (x, y)]
            pt = next(
                (
                    p
                    for p in options
                    if p not in blocks[mid]
                    and all(
                        int(n["npcId"]) == ident
                        or int(n["mapId"]) != mid
                        or math.dist(p, (int(n["x"]), int(n["y"]))) > math.dist(p, (x, y))
                        for n in npcrows
                    )
                ),
                (x, y),
            )
            visit(ident, *pt, r["name"], r["greeting"])
            if mid != 17:
                assert [ident, True] in state()["res"], (ident, state()["res"])
            residents.append(ident)
        boundary = collision(mid, feature)
        boundary_checks = [boundary]
        if mid != 17:
            boundary_checks.extend(collision(mid, pt) for pt in d.get("boundaryProbes", []))
        corner_check = collision(mid, feature, corner=True)
        all_dialogs.extend(residents)
        roof = state(-1)["roof"]
        assert roof, (mid, "no cover points")
        inspected = d.get("coverProbe") if mid != 17 else None
        if inspected:
            roof = [r for r in roof if r[0] == inspected]
        for name, x, y in sorted(roof, key=lambda r: math.dist(r[1:], feature)):
            move(x, y)
            time.sleep(0.22)
            if name in state()["cover"]:
                break
        else:
            raise RuntimeError((mid, "no actual occlusion"))
        screenshot("cover")
        assert not errors and not state()["err"], (errors, state())
        parent = next(p for p, child, _ in [(0, 17, 33), *LINKS] if child == mid)
        travel(parent)
        (output / str(mid) / "play.json").write_text(
            json.dumps(
                dict(
                    map=mid,
                    dialogs=residents,
                    routeWaypoints=routes,
                    blockedInput=boundary,
                    boundaryChecks=boundary_checks,
                    heldUpCorner=corner_check,
                    occlusion=[name, x, y],
                    returnedTo=parent,
                ),
                ensure_ascii=False,
                indent=2,
            )
            + "\n",
            encoding="utf-8",
        )
    full_tour = set(targets) == set(range(17, 25))
    if full_tour:
        links, expected_residents = village_tour_targets(set(targets))
        for ident, (source, destination) in links.items():
            if not any(used == ident for _, _, used in hops):
                travel(source)
                portal_to(destination)
    travel(0)
    if full_tour:
        assert loaded_tables == table_digest(qa / "bin"), "Tables changed during the world tour"
        assert start_map == 0 and state()["map"] == 0 and set(all_dialogs) == expected_residents
        assert {hop[2] for hop in hops} == set(links), hops
        (output / ("world-portals.json" if tour_only else "world.json")).write_text(
            json.dumps(
                dict(
                    start=start_map,
                    finish=state()["map"],
                    portals=hops,
                    dialogs=all_dialogs,
                    tableSHA256=loaded_tables,
                ),
                indent=2,
            )
            + "\n",
            encoding="utf-8",
        )
    print("HOME", targets, state()["self"], flush=True)
    ws.close()


try:
    run()
finally:
    chrome.terminate()
    chrome.wait()
    scratch.cleanup()
