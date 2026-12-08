"""Build the offline Korean map gallery, contact sheet and restart record."""

import argparse
import csv
import html
import json
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont, ImageChops
from build import HERE, DATA, REVIEW, read_json, compile_all, table_digest, village_tour_targets

ORDER = [18, 19, 20, 21, 22, 23, 24, 17]
FONT = Path("C:/Windows/Fonts/malgunbd.ttf")
CSS = """
*{box-sizing:border-box}html{background:#172221;color:#eeeade;font:16px/1.6 'Malgun Gothic',sans-serif}
body{margin:0}main{width:min(1320px,95%);margin:auto;padding:30px 0 64px}
header{display:flex;align-items:baseline;gap:24px;flex-wrap:wrap}h1,h2,h3,p{margin:0}h1{font-size:clamp(1.6rem,3.5vw,2.8rem);letter-spacing:-.06em}
h2{font-size:1.8rem;letter-spacing:-.04em}header p,figcaption,small,.muted{color:#c3c9bd}header a{margin-left:auto}
a{color:#f1d39b;text-decoration-thickness:1px;text-underline-offset:3px}nav{display:grid;grid-template-columns:repeat(8,1fr);gap:8px;margin:22px 0 26px}
nav a{background:#253432;text-decoration:none;color:#f3eddc;border:2px solid transparent;border-radius:6px;padding:4px;overflow:hidden}
nav img{width:100%;display:block;aspect-ratio:1;object-fit:cover;border-radius:3px}nav span{display:block;font-weight:700;padding:5px 3px 0;font-size:.9rem;white-space:nowrap}
nav [aria-current=true]{border-color:#dfb476}article{border-top:1px solid #48534c;padding:18px 0}article[hidden],[data-panel][hidden]{display:none}
figure{margin:0}figure img{width:100%;display:block;border-radius:4px}figcaption{margin:.4rem 0 .7rem}.pair{display:grid;grid-template-columns:1fr 1fr;gap:14px}
.controls{display:flex;gap:6px;margin:14px 0}.controls button{font:inherit;background:#263631;color:#e6e9dd;border:1px solid #5b6a5f;border-radius:6px;padding:5px 15px;cursor:pointer}
.controls [aria-pressed=true]{color:#1d2925;background:#e0d5af}.sub{margin:4px 0 10px}.lineup{display:grid;grid-template-columns:repeat(auto-fit,minmax(145px,1fr));gap:12px;margin:12px 0}
.person{padding:10px 12px;background:#24332f;border-radius:5px}.person img{image-rendering:pixelated;width:96px;height:96px;display:block;margin:0 auto}
.person b{display:block;margin:4px 0}.person p{font-size:.9rem;color:#d5dace}.sheet{max-width:850px;background:#34443e}
details{margin:8px 0}summary{cursor:pointer;color:#e6d7b9}a:focus-visible,button:focus-visible,summary:focus-visible{outline:3px solid #ffe1a0}
@media(max-width:900px){nav{grid-template-columns:repeat(4,1fr)}nav img{aspect-ratio:1.6}.pair{gap:8px}}
@media(max-width:620px){main{width:94%;padding-top:14px}.pair{grid-template-columns:1fr}header{gap:3px 14px}header a{margin-left:0}nav{gap:4px;margin:14px 0}nav span{font-size:.76rem}.controls{gap:4px}.controls button{padding:5px 10px}}
"""
JS = """
const articles=[...document.querySelectorAll('article')], links=[...document.querySelectorAll('nav a')];
function tab(a,id){for(const b of a.querySelectorAll('[data-tab]'))b.setAttribute('aria-pressed',String(b.dataset.tab===id));for(const p of a.querySelectorAll('[data-panel]'))p.hidden=p.dataset.panel!==id;}
function show(){let id=location.hash.slice(1);if(!articles.some(a=>a.id===id))id=articles[0].id;for(const a of articles){a.hidden=a.id!==id;if(!a.hidden)tab(a,a.querySelector('[aria-pressed=true]')?.dataset.tab||'play');}for(const l of links)l.setAttribute('aria-current',String(l.hash==='#'+id));}
for(const b of document.querySelectorAll('[data-tab]'))b.onclick=()=>tab(b.closest('article'),b.dataset.tab);
for(const l of links)l.onclick=e=>{e.preventDefault();history.replaceState(null,'',l.hash);show();};
window.addEventListener('hashchange',show);show();
"""


def figure(mid, file, caption):
    href = f"{mid}/{file}.webp"
    return f'<figure><a href="{href}"><img loading="lazy" src="{href}" alt="{html.escape(caption)}"></a><figcaption>{html.escape(caption)}</figcaption></figure>'


def smith_data():
    names = []
    with (DATA / "NpcTable.csv").open(encoding="utf-8-sig") as f:
        for r in csv.DictReader(l for l in f if l.strip() and not l.startswith("#")):
            if r["mapId"] == "17":
                names.append([int(r["npcId"]), r["name"], r["greeting"]])
    selects = dict(A="기존 바위터", B="모루 발치 쇳가루")
    return dict(
        id=17,
        name="숯고개",
        selected="B",
        source="charcoal-pass-play/quarry-workshops.webp",
        roster=names,
        reason="모루 밑동에 떨어진 검은 쇳가루와 쇳조각으로 작업 자리를 표시했다.",
        variants={k: {"label": v} for k, v in selects.items()},
    )


def anvil_detail():
    folder = REVIEW / "17"
    a, b = [Image.open(folder / f"{k}-feature.webp").convert("RGB") for k in "AB"]
    # Both frames use the same pose, so their only persistent local difference is under the anvil.
    delta = ImageChops.difference(a, b).convert("L").point(lambda v: 255 if v >= 17 else 0)
    box = delta.getbbox()
    if not box:
        raise ValueError("No visible anvil difference")
    cx = (box[0] + box[2]) // 2
    cy = (box[1] + box[3]) // 2
    crop = (cx - 110, cy - 102, cx + 110, cy + 64)
    for k, im in zip("AB", (a, b)):
        im.crop(crop).resize((440, 332), Image.Resampling.NEAREST).save(
            folder / f"{k}-anvil.webp", quality=96
        )


def build_review(qa=None):
    docs = [smith_data() if mid == 17 else read_json(HERE / f"{mid}.json") for mid in ORDER]
    world_file = REVIEW / "world.json"
    world = read_json(world_file) if world_file.exists() else {}
    portal_test = REVIEW / "world-portals.json"
    if (
        qa
        and portal_test.exists()
        and (not world_file.exists() or portal_test.stat().st_mtime >= world_file.stat().st_mtime)
    ):
        world = read_json(portal_test)
    links, residents = village_tour_targets(set(ORDER))
    complete = (
        world.get("start") == world.get("finish") == 0
        and {r[2] for r in world.get("portals", [])} == set(links)
        and set(world.get("dialogs", [])) == residents
    )
    if qa:
        compile_all(True)
        if not complete:
            raise ValueError("World tour incomplete")
        checksum = table_digest(qa / "bin")
        if world.get("tableSHA256", checksum) != checksum:
            raise ValueError("World tour used different server tables")
        world["tableSHA256"] = checksum
        world_file.write_text(json.dumps(world, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    anvil_detail()
    card = Image.new("RGB", (1128, 616), "#172322")
    pen = ImageDraw.Draw(card)
    font = ImageFont.truetype(str(FONT), 20)
    nav = []
    articles = []
    progress = []
    for i, d in enumerate(docs):
        mid = d["id"]
        name = d["name"]
        chosen = d["selected"]
        folder = REVIEW / str(mid)
        pp = folder / "play.json"
        proof = read_json(pp) if pp.is_file() else None
        if qa:
            if (
                not proof
                or proof["dialogs"] != [r[0] for r in d["roster"]]
                or not proof["blockedInput"]
                or not proof.get("heldUpCorner")
                or not proof["occlusion"]
            ):
                raise ValueError(("incomplete evidence", mid))
        assets = [
            "entry",
            "feature",
            "dialog",
            "cover",
            *[f"{k}-{s}" for k in "AB" for s in ("entry", "feature", "overview")],
        ]
        if qa and any(not (folder / (a + ".webp")).is_file() for a in assets):
            raise FileNotFoundError(mid)
        cover = Image.open(folder / (chosen + "-overview.webp")).convert("RGB")
        # Native whole-map renderer export. Keep the full square area in each thumbnail.
        tile = cover.resize((256, 256), Image.Resampling.LANCZOS)
        x = 16 + (i % 4) * 279
        y = 12 + (i // 4) * 304
        card.paste(tile, (x, y))
        pen.text((x, y + 261), name, font=font, fill="#f4edd7")
        nav.append(
            f'<a href="#town-{mid}"><img src="{mid}/{chosen}-overview.webp" alt=""><span>{name}</span></a>'
        )
        feature = "whirlpool" if mid == 21 and (folder / "whirlpool.webp").exists() else "feature"
        buttons = "".join(
            f'<button type="button" data-tab="{k}" aria-pressed="{str(k == "play").lower()}">{v}</button>'
            for k, v in [("play", "플레이 화면"), ("compare", "배치 비교"), ("npc", "주민")]
        )
        play = (
            '<div class="pair">'
            + figure(mid, "entry", "실제 입구")
            + figure(mid, feature, "대표 장면")
            + '</div><details><summary>주민 대화와 가림 처리</summary><div class="pair">'
            + figure(mid, "dialog", "F 대화")
            + figure(mid, "cover", "소품 뒤에서 본 캐릭터")
            + "</div></details>"
        )
        pair = []
        for variant in "AB":
            title = (
                variant + " · " + d["variants"][variant]["label"] + (" · 채택" if variant == chosen else "")
            )
            metric = ""
            if mid != 17:
                mv = read_json(folder / "layouts.json")["variants"][variant]["metrics"]
                metric = f"<small>보행 {mv['openCells']:,}칸 · 두 길 {mv['routeSteps'][0]} / {mv['routeSteps'][1]}칸 · 측정 길목 최소 {min(mv['passageWidths'])}칸</small>"
            zoom = figure(mid, variant + "-anvil", "모루 발치 확대") if mid == 17 else ""
            pair.append(
                "<div><h3>"
                + title
                + "</h3>"
                + metric
                + zoom
                + figure(mid, variant + "-overview", "전체 배치")
                + figure(mid, variant + "-entry", "입구 · 기본 카메라")
                + figure(mid, variant + "-feature", "대표 장면 · 기본 카메라")
                + "</div>"
            )
        chars = []
        for j, (ident, actor, line) in enumerate(d["roster"], 1):
            img = (
                f'<img src="../../../../../WebClient/assets/villages/{mid}/v{mid}_npc{j}.webp" alt="">'
                if mid != 17
                else f'<img src="17/npc-{ident}.webp" alt="">'
            )
            chars.append(
                f'<div class="person">{img}<b>{html.escape(actor)}</b><p>{html.escape(line)}</p></div>'
            )
        sheet = (
            f'<a href="{mid}/sheet.webp"><img loading="lazy" class="sheet" style="width:100%" src="{mid}/sheet.webp" alt="{name} 주민과 소품 원화"></a>'
            if mid != 17
            else ""
        )
        comparison = (
            '<p class="sub">' + html.escape(d["reason"]) + '</p><div class="pair">' + "".join(pair) + "</div>"
        )
        articles.append(
            f'<article id="town-{mid}"><h2>{name}</h2><div class="controls">{buttons}</div><section data-panel="play">{play}</section><section data-panel="compare" hidden>{comparison}</section><section data-panel="npc" hidden><div class="lineup">{"".join(chars)}</div>{sheet}</section></article>'
        )
        progress.append(
            f"| {mid} {name} | [{chosen} · {d['variants'][chosen]['label']}]({mid}/{chosen}-overview.webp) | "
            + (
                f"[대화 {len(proof['dialogs'])}명·두 동선·경계·모서리 이동·가림·귀환]({mid}/play.json)"
                if proof
                else "서버 플레이 대기"
            )
            + f" | [원화](../{d['source']}) |"
        )
    htmltext = (
        '<!doctype html><html lang="ko"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>마을 지도첩</title><style>'
        + CSS
        + f'</style><main><header><h1>마을 지도첩</h1><p>마을 8곳 · 배치 16안 · 주민 {len(residents)}명</p><a href="progress.md">검증 기록</a></header><nav aria-label="마을 선택">'
        + "".join(nav)
        + '</nav><details><summary>같은 살수와 배율로 본 여덟 마을</summary><figure><img loading="lazy" src="tone32.webp" alt="살수와 마을별 주민의 인게임 크기 비교"></figure></details>'
        + '<details><summary>방향키를 누른 채 모서리 돌기</summary><img loading="lazy" src="corner-walk.webp" alt="뱃집 골목에서 위 방향키 하나로 모서리를 돌아가는 플레이 화면"></details>'
        + "<details><summary>초가마을에서 가는 길</summary><p>서쪽 나루 입구 (15, 43)에서 물때나루로, 북쪽 길 (42, 29)에서 안개재 역참으로 간다. 숯고개 입구는 (46, 18)이다. 포털 곁에서 F를 누르면 이동한다.</p><p>물때나루 → 뱃집 골목·소라궁<br>안개재 역참 → 구름 층마을·대숲굽이<br>대숲굽이 → 둥근 토루</p></details>"
        + "".join(articles)
        + "</main><script>"
        + JS
        + "</script></html>"
    )
    (REVIEW / "index.html").write_text(htmltext, encoding="utf-8")
    card.save(REVIEW / "villages.webp", quality=94, method=6)
    line = (
        f"초가마을에서 출발해 8곳을 방문하고 초가마을로 귀환했다. 포털 {len(links)}방향과 주민 {len(residents)}명의 고유 대화를 확인했다."
        if complete
        else "개별 마을 검수 후 전체 왕복 검사를 진행 중이다."
    )
    contents = [
        "# 마을 제작 기록",
        "",
        line,
        "",
        "[게임 화면과 배치 비교](index.html) · [마을별 원본과 자산 경로](sources.json)"
        + (" · [전체 왕복 기록](world.json)" if complete else ""),
        "",
        "| 맵 | 채택 배치 | 실제 플레이 | 미술 기준 |",
        "|---|---|---|---|",
        *progress,
        "",
        "## 재개와 재검사",
        "",
        "맵 "
        + ", ".join(str(m) for m in ORDER[:-1])
        + "의 배치 원본은 \u0060WebClient/tools/town/villages/<번호>.json\u0060이고 이미지와 스프라이트는 \u0060WebClient/assets/villages/<번호>/\u0060에 있다. 각 마을 폴더의 layouts.json에 양쪽 동선과 보행 칸 수가 있다. 숯고개는 기존 town17.js와 build-charcoal-pass.js를 사용한다.",
        "",
        "1. 저장소 루트에서 \u0060python WebClient/tools/town/villages/build.py --check\u0060와 \u0060node WebClient/tools/town/build-charcoal-pass.js --check\u0060로 표와 자산을 확인한다.",
        "2. \u0060python WebClient/tools/town/villages/qa_server.py\u0060로 별도 게임 서버를 띄우고 출력된 QA 폴더를 사용한다. Windows의 Chrome, Node, MySQL 8.0과 Python의 Pillow·NumPy·websocket-client를 사용한다.",
        "3. \u0060python WebClient/tools/town/villages/verify_play.py <QA폴더> 17 18 23 21 19 24 20 22\u0060로 월드를 왕복한다. 개별 재검사는 마지막 인수에 해당 맵 번호만 준다.",
        "4. \u0060python WebClient/tools/town/villages/capture_variants.py 17 18 19 20 21 22 23 24\u0060와 \u0060python WebClient/tools/town/villages/review.py --verified-run <QA폴더>\u0060로 비교 화면과 검증 기록을 갱신한다. QA 폴더에 stop 파일을 만들면 해당 실행이 끝난다.",
        "",
    ]
    (REVIEW / "progress.md").write_text("\n".join(contents), encoding="utf-8")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--verified-run", type=Path)
    build_review(p.parse_args().verified_run)
