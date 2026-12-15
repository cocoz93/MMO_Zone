// 도사 그림(직업 4 — assets/job-appearance.js · live.html RIGS) — warrior88/anim.js · salsu88/anim.js 와 같은 꼴. 칸 160px, 발 기준점 (80,133).
//   그림 = ComfyUI/_setup/sprite 파이프라인 확정본을 그대로 옮김(12-08 · 출처 목록 = MyDocs/claude-plans/dosa-ingame-progress.md 「기록 D-0」).
//     서 있기 = 원화 줄인 판 dosa88_idle_o · 걷기 = first_test A2 판 · 쓰러짐 = M_fallk · 주문 = M_chant(한 손 반합장) · 공격 = M_atk B판.
//   동쪽 시트는 서쪽을 발 기준선 x=80 둘레로 장마다 뒤집은 것(궤적까지).
//   공격 = 지팡이 내려치기 세 장(든 채 · 휘두르는 중 · 내려친 끝). 장 시간 180/40/220 — 12-08 사용자가 게임 크기로 보고 고름(「3장을 약간 느리게」).
//     합 440 은 검사(360)보다 길지만 서버 평타 간격 480ms(MMOServer Combat.h ATTACK_COOLDOWN_FRAMES 12 × 40ms)보다 짧아 다음 공격 전에 끝난다.
//   궤적 = 금빛 호 + 구슬이 닿은 바닥 고리(12-08 「황금색으로 가자」 · 시안 D). sprite/M/trail/make_gold.py 가 세 장의 구슬 가운데를 지나는 원으로 그린다(외부 그림 없음).
//     박자는 검사 표를 도사 박자로 옮김 — 휘두르는 장(180~220)에 0번 · 내려친 끝(220~)에 1번이 80ms 그대로 → 40ms 씩 0.55 · 0.25 로 옅어짐(검사와 같은 길이).
//     위 방향은 검사처럼 몸 뒤에(behind) — 등 너머 앞쪽에서 휘두르는 호다.
//   주문(cast) = 스킬을 쓸 때 공격 대신 한 번 도는 일곱 장(12-08 「주문동작은 주문할때 나오면되지」 · live.html S2C_SKILL_CAST).
//     장당 100ms = 합 700 — 몬스터 주문 동작 한 바퀴(live.html CAST_ANIM_LIFE 0.7초)와 같은 길이에서 출발.
//     holdFrames = 손을 모은 두 장(2 · 3번). 스킬 표 castMs 가 700 보다 길면 이 두 장만 똑같이 늘려 합을 castMs 로 맞춘다(12-09 시전 시간 —
//       「오래 주문을 외워야 하면 그만큼 길게」 · live.html castFrameAt). 앞 두 장(손 들기) · 뒤 세 장(내리기)은 100ms 그대로.
//   쓰러짐 top = 장마다 머리 끝 y(알파가 처음 나오는 줄) — 검사 · 살수 값과 같은 방법으로 잼. 지팡이가 머리 위로 나온 장은 지팡이 끝이 잡힌다.
window.DOSA88 = {
  frame:160, sizeTiles:160/36, foot:133/160, top:45/160,
  images:{ idle:'assets/dosa88/idle.png',
    walkNorth:'assets/dosa88/walk-north.png', walkWest:'assets/dosa88/walk-west.png',
    walkSouth:'assets/dosa88/walk-south.png', walkEast:'assets/dosa88/walk-east.png',
    slashNorth:'assets/dosa88/attack-north.png', trailNorth:'assets/dosa88/trail-north.png',
    slashWest:'assets/dosa88/attack-west.png', trailWest:'assets/dosa88/trail-west.png',
    slashSouth:'assets/dosa88/attack-south.png', trailSouth:'assets/dosa88/trail-south.png',
    slashEast:'assets/dosa88/attack-east.png', trailEast:'assets/dosa88/trail-east.png',
    fallNorth:'assets/dosa88/death-north.png', fallWest:'assets/dosa88/death-west.png',
    fallSouth:'assets/dosa88/death-south.png', fallEast:'assets/dosa88/death-east.png',
    castNorth:'assets/dosa88/cast-north.png', castWest:'assets/dosa88/cast-west.png',
    castSouth:'assets/dosa88/cast-south.png', castEast:'assets/dosa88/cast-east.png' },
  walk:{ frames:6, frameMs:100, sheets:{ 0:'walkNorth', 1:'walkWest', 2:'walkSouth', 3:'walkEast' } },
  slash:{ durationMs:440, frames:[0,1,2], frameDurationsMs:[180,40,220],
    sheets:{ 0:{ body:'slashNorth', trail:'trailNorth', behind:true }, 1:{ body:'slashWest', trail:'trailWest' },
      2:{ body:'slashSouth', trail:'trailSouth' }, 3:{ body:'slashEast', trail:'trailEast' } } },
  trail:[
    { startMs:180, endMs:220, frame:0, alpha:1 },
    { startMs:220, endMs:300, frame:1, alpha:1 },
    { startMs:300, endMs:340, frame:1, alpha:0.55 },
    { startMs:340, endMs:370, frame:1, alpha:0.25 }
  ],
  cast:{ frames:7, frameMs:100, holdFrames:[2,3], sheets:{ 0:'castNorth', 1:'castWest', 2:'castSouth', 3:'castEast' } },
  fall:{ frames:7, frameMs:125, sheets:{ 0:'fallNorth', 1:'fallWest', 2:'fallSouth', 3:'fallEast' },
    top:{ 0:[44,43,48,59,69,66,73], 1:[44,45,47,59,70,92,98], 2:[45,44,41,55,79,91,92], 3:[44,45,47,59,70,92,98] } }
};
