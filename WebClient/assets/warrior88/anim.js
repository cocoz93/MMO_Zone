// 1080px 화면(세로 30칸)에서 캐릭터 키 88px. 모든 동작은 160px 칸, 발 기준점 (80,133).
window.WARRIOR88 = {
  frame:160, sizeTiles:160/36, foot:133/160, top:45/160,
  images:{ idle:'assets/warrior88/idle.png', walkWest:'assets/warrior88/walk-west.png',
    walkEast:'assets/warrior88/walk-east.png',
    walkNorth:'assets/warrior88/walk-north.png', walkSouth:'assets/warrior88/walk-south.png',
    slashWest:'assets/warrior88/attack-west.png', trailWest:'assets/warrior88/trail-west.png',
    slashEast:'assets/warrior88/attack-east.png', trailEast:'assets/warrior88/trail-east.png',
    slashNorth:'assets/warrior88/attack-north.png', trailNorth:'assets/warrior88/trail-north.png', bladeNorth:'assets/warrior88/blade-north.png',
    slashSouth:'assets/warrior88/attack-south.png', trailSouth:'assets/warrior88/trail-south.png',
    fallNorth:'assets/warrior88/death-north.png', fallWest:'assets/warrior88/death-west.png',
    fallSouth:'assets/warrior88/death-south.png', fallEast:'assets/warrior88/death-east.png' },
  // 걷기 그림 — 정지 시트 칸 번호(위 0 · 왼쪽 1 · 아래 2 · 오른쪽 3) → images 이름. 없는 방향은 정지 그림으로 움직인다.
  //   오른쪽은 왼쪽을 칸마다 뒤집은 것(tools/warrior88/mirror.js)
  //   frameMs = 장 시간. 위·아래가 먼저 100ms가 됐다(그때는 frameMsByRow 로 방향별) — 이동 7칸/초(252px/초)에서 200ms면 한 걸음(3장)에 151px,
  //   키(88px)의 1.7배를 미끄러진다. 앞·뒤 모습은 발이 이동 방향으로 6~7px밖에 안 벌어져 옆모습보다 미끄러짐이 더 보여 반으로 줄였다.
  //   왼쪽·오른쪽도 100ms — 2026-11-17 칼이 손을 따라 흔들리는 옆 걷기(README)로 바꾸며 사용자가 100ms 미리보기로 골랐다.
  //   네 방향이 같아 frameMs 하나로 둔다. 방향마다 달라지면 frameMsByRow:{ 칸: ms } 를 다시 넣으면 된다(live.html rigPose 가 읽는다)
  walk:{ frames:6, frameMs:100, sheets:{ 0:'walkNorth', 1:'walkWest', 2:'walkSouth', 3:'walkEast' } },
  // 공격 그림 — 칸 번호 → { 몸 시트, 궤적 시트, behind }. 없는 방향은 정지 그림 + 기본 호. 오른쪽 궤적은 왼쪽을 칸마다 뒤집은 것,
  //   오른쪽 몸은 2026-11-17부터 따로 그린 것(뒤집으면 칼이 왼손이 되어 위·아래와 손이 바뀜 — README)
  //   behind = 궤적을 몸 뒤에 그린다. 위(등을 보임)는 칼이 몸 앞 = 화면 안쪽을 지나가므로 몸이 호의 가운데를 가린다
  slash:{ durationMs:360, frames:[0,1,2], frameDurationsMs:[160,20,180],
    sheets:{ 0:{ body:'slashNorth', trail:'trailNorth', behind:true }, 1:{ body:'slashWest', trail:'trailWest' },
      2:{ body:'slashSouth', trail:'trailSouth' }, 3:{ body:'slashEast', trail:'trailEast' } } },
  // 궤적 네 장 = 뻗는 중 · 다 뻗음 · 안쪽부터 갈라짐 · 조각(2026-12-23). 새 칼 26자루와 같은 모양 · 같은 박자다(assets/gear/gear.js trailBeats)
  //   bladeNorth = 위를 벨 때 칼날에 비치는 빛 — 궤적이 몸 뒤라 칼날 몫만 따로 두고 몸 위에 그린다
  trail:[
    { startMs:160, endMs:180, frame:0, alpha:1 },
    { startMs:180, endMs:240, frame:1, alpha:1 },
    { startMs:240, endMs:280, frame:2, alpha:1 },
    { startMs:280, endMs:320, frame:3, alpha:1 }
  ],
  // 쓰러짐 — 칸 번호 → images 이름. 7장을 장당 frameMs 로 한 번 돌고 끝장에 멈춘다(live.html rigPose). 125ms = 옛 사람 쓰러짐(lpc anim.js hurt)·몬스터(MON_DIE_MS)와 같은 값
  //   그림 = PixelLab skeleton-v3 「앞으로 쓰러져 엎드림」 → MyDocs/claude-plans/baram-hunt-work/pl/p88/build_fall.py
  //     (방향마다 첫 장 발끝을 133 에 맞춤 · 오른쪽 = 왼쪽을 장마다 뒤집기 · 아래는 6·7장에 칼이 하나 더 생겨 5장을 끝까지 유지)
  //   top = 장마다 머리 끝 y(160칸 기준 · 그림에서 잰 값) — 이름표가 쓰러지는 머리를 따라 내려간다
  fall:{ frames:7, frameMs:125, sheets:{ 0:'fallNorth', 1:'fallWest', 2:'fallSouth', 3:'fallEast' },
    top:{ 0:[47,51,53,59,74,76,75], 1:[54,53,59,69,81,82,83], 2:[45,54,63,71,102,102,102], 3:[54,53,59,69,81,82,83] } }
};
