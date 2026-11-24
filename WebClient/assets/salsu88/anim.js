// 살수 그림(직업 2 — live.html RIGS · ?salsu 는 내 캐릭터를 직업과 상관없이 이 그림으로) — warrior88/anim.js 와 같은 꼴. 칸 160px, 발 기준점 (80,133).
//   그림 = MyDocs/claude-plans/art-tone/salsu-20261119/build_game_s3n.py 가 만든다(쿠나이 F 묶음 s3n_kunai_final_f → 정지 네 방향 + 걷기 네 방향 여섯 장씩).
//     (11-22) 그 전 그림(원화 s3i · 칼 없음 · 아래 걷기만)은 같은 폴더 s3n/game_backup_1122/ 에 있다. 더 전(s5)은 s5/game_backup/.
//   쿠나이는 왼손 역수 — 앞은 날이 등 뒤라 주먹 · 고리만. 오른쪽은 왼쪽을 칸마다 좌우로 뒤집은 것이라 칼이 오른손에 있다(11-22 「좌우 대칭으로 통일」).
//   걷기에는 몸 들썩임을 구워 넣었다 — 앞 · 뒤 = 검사와 같은 [0,-2,-1,0,-2,-1], 옆 = [-2,-1,0,-2,-1,0](두 발이 겹치는 0 · 3번이 가장 높음, 11-22 저녁).
//   공격 = 던지기 세 장(준비 · 놓기 · 마무리). 장 시간 180/60/120 — 놓는 장이 검사처럼 20ms 면 눈에 안 띈다. 합 360 은 검사와 같다(slashLen).
//     궤적(trail)은 없다 — 손에서 떠난 뒤는 수리검이 맡는다(11-23 사냥터 조각 11 · 평타가 원거리가 됐다).
//   수리검 = kunai.png — 24px 칸 한 장(손에 쥔 쿠나이와 같은 꼴 · 끝이 오른쪽 · 날아가는 쪽으로 돌려 그림). 11-24 판정 결과 #1 로
//     네 날 별 shuriken.png(16px 4장 회전)에서 바꿨다. MyDocs/claude-plans/baram-hunt-work/j/12/build_kunai.py 가 점을 직접 찍어 만든다(외부 그림 없음).
//     live.html 이 S2C_ATTACK targetId 로 던진 이 → 대상 사이를 날린다(throwShot · drawShots). 이 표(SALSU88)에는 안 싣는다 — 직업이 아니라 원거리 평타가 쓰는 그림.
window.SALSU88 = {
  frame:160, sizeTiles:160/36, foot:133/160, top:46/160,
  images:{ idle:'assets/salsu88/idle.png',
    walkNorth:'assets/salsu88/walk-north.png', walkWest:'assets/salsu88/walk-west.png',
    walkSouth:'assets/salsu88/walk-south.png', walkEast:'assets/salsu88/walk-east.png',
    slashNorth:'assets/salsu88/attack-north.png', slashWest:'assets/salsu88/attack-west.png',
    slashSouth:'assets/salsu88/attack-south.png', slashEast:'assets/salsu88/attack-east.png',
    fallNorth:'assets/salsu88/death-north.png', fallWest:'assets/salsu88/death-west.png',
    fallSouth:'assets/salsu88/death-south.png', fallEast:'assets/salsu88/death-east.png' },
  walk:{ frames:6, frameMs:100, sheets:{ 0:'walkNorth', 1:'walkWest', 2:'walkSouth', 3:'walkEast' } },
  slash:{ durationMs:360, frames:[0,1,2], frameDurationsMs:[180,60,120],
    sheets:{ 0:{ body:'slashNorth' }, 1:{ body:'slashWest' }, 2:{ body:'slashSouth' }, 3:{ body:'slashEast' } } },
  trail:[],
  // 쓰러짐 — warrior88/anim.js fall 과 같은 꼴(그림 = 같은 대본 build_fall.py · 여섯 방향 다 깨진 장 없음 · top = 장마다 머리 끝 y)
  fall:{ frames:7, frameMs:125, sheets:{ 0:'fallNorth', 1:'fallWest', 2:'fallSouth', 3:'fallEast' },
    top:{ 0:[46,51,57,66,80,82,81], 1:[55,60,70,84,97,97,97], 2:[45,57,72,88,103,106,106], 3:[55,60,70,84,97,97,97] } }
};
