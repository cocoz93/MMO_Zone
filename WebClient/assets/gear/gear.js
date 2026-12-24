// 옷 · 무기 겹 그림(12-23 첫 시험 — 직업마다 옷 하나 · 무기 하나). live.html gearSheets 가 몸 겹 위에 무기 겹을 얹어 한 벌을 만든다.
//   몸 겹 body-<이름> = 옷 입은 몸에서 원래 무기를 지운 것(손은 남김) · 무기 겹 hold-<이름> = 무기만(손과 몸에 가린 점은 빠져 있음) · base = 처음 옷 · 처음 무기
//   그래서 옷 N벌 × 무기 M자루를 따로 그려 두지 않고 N + M 벌만 둔다. 만드는 법 = MyDocs/claude-plans/art-tone/item-pipeline-20261220/ingame-1223/layers.py
//   이름 = 아이템 표 look 칸(ItemTable.csv). 새 옷 · 무기는 폴더를 넣고 아래 목록에 이름만 더한다
//   sheets = 겹이 있는 그림(anim.js images 의 이름 → 파일). 없는 그림(궤적 · 쓰러짐)은 처음 그림 그대로다 — 쓰러질 때는 처음 옷으로 보인다
//   slashAs = 공격 겹이 없는 직업이 공격 때 대신 도는 동작 — 도사는 평타를 주문으로 바꾸기로 해(12-17) 내려치는 그림을 새 옷으로 안 만들었다
//   trailSheets · trailBeats = 무기마다 다른 휘두르기 궤적(12-23) — 무기 겹 폴더에 trail-<방향>.png(160칸 × 4장)를 같이 넣는다. 처음 무기(base)도 같은 모양 · 같은 박자이고 그림과 박자는 warrior88/anim.js 에 있다
//     네 장 = 뻗는 중 · 다 뻗음 · 안쪽부터 비며 갈라짐 · 조각. 옅어지며 사라지지 않고 조각나며 끝난다. 만드는 법 = 같은 작업 폴더의 trail-1223/trail.py · styles.py
//     모양은 모두 같은 초승달 하나 · 색은 칼날 색. 칼날에 비치는 궤적 빛도 같은 그림에 들어 있고, 위를 볼 때만 궤적이 몸 뒤라 칼날 몫을 blade-north.png 로 따로 둔다(몸 위에 그림)
//   icons = 가방 · 바닥 그림이 따로 있는 이름(assets/gear/icon/<이름>_bag.png · _ground.png) — 없으면 아이템 표 icon 칸의 시트 그림
(()=>{
  const files=act=>Object.fromEntries([['idle','idle'],...['walk',act].flatMap(a=>['North','West','South','East'].map(d=>[(a==='attack' ? 'slash' : a)+d, a+'-'+d.toLowerCase()]))]);
  const swords=['mokgeom','jeonjik','bakdo','topni','cheonggangA','cheonggangB','seolmae','songmunA','songmunB',
        'pahyeong','mukbit','chilji','chamma','wolha','horangA','horangB','hyeorin','bingjeong',
        'yeonmi','dragon','hodu','pacheonB','pacheonC','pacheonD','pacheonE','pacheonH','redflame'];   // 전사 칼 27자루(12-23) — A · B 처럼 갈린 것은 둘 다 합격한 그림. redflame 의 불꽃은 무기 겹에 같이 들어 있다
  const armors=['constable','trainee','hunter','ironscale','quilted','bronzeA','bronzeB','blackironA',
        'blackironB','whitewolf','vermilion','bluesea','blackdragon','suncrow','pacheonarmor'];   // 전사 옷 15벌
  const robes=['herbalist','hemp','inktalisman','bluecloud','pinecraneA','pinecraneB','violetcloudA','violetcloudB',
        'redplum','darkheavenA','darkheavenB','whiteice','bluedragonrobe','taeeul','phoenix'];   // 도사 옷 15벌
  const staves=['lantern','sprout','bambooA','bambooB','inkfan','gourd','bronzestaff','silverring',
        'whitefeather','bagua','yeoui','banryong','redfan','cranehead','dragonclaw','jujak',
        'blackdragonstaff','taegeuk','ironfan'];   // 도사 무기 19자루 — 지팡이 · 부적장 · 부채
  const trinkets=['jadering','amberearring','gogok','amberring','coral','dragonscale','dragonclawring','dragonbone'];   // 장신구 8개 — 입은 그림은 없고 가방 · 바닥 그림만
  window.GEAR={
    1:{ dir:'assets/gear/warrior88/', body:armors, hold:swords, sheets:files('attack'),
      trailSheets:{ ...Object.fromEntries(['North','West','South','East'].map(d=>['trail'+d, 'trail-'+d.toLowerCase()])), bladeNorth:'blade-north' },
      trailBeats:[ { startMs:160, endMs:180, frame:0, alpha:1 }, { startMs:180, endMs:240, frame:1, alpha:1 }, { startMs:240, endMs:280, frame:2, alpha:1 }, { startMs:280, endMs:320, frame:3, alpha:1 } ] },
    4:{ dir:'assets/gear/dosa88/', body:robes, hold:staves, sheets:files('cast'), slashAs:'cast' },
    icons:[...swords,...armors,...robes,...staves,...trinkets],
  };
})();
