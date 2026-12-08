// 초가마을 서쪽 포목점과 다리. 같은 소품을 쓰는 다른 자리는 기존 그림을 쓴다.
if (window.TOWN?.maps[0]) {
  const town = window.TOWN;
  const map = town.maps[0];
  const folder = 'assets/choga/west-bridge/';
  const placements = [
    ["bridge_h", 28, 44.4],
    ["willow", 23.6, 33.4],
    ["bush_yellow", 7.6, 34.2],
    ["baskets", 18.8, 36.4],
    ["zelkova", 35.5, 36.5],
    ["bush_mid", 22.4, 36.6],
    ["stone_tower", 31.4, 37.8],
    ["pyeongsang", 36.8, 38.4],
    ["cloth", 12, 38.5],
    ["jars2", 18.4, 38.8],
    ["lantern", 21.6, 39.8],
    ["grass_tall", 36.6, 45.6],
    ["bush_mid", 31.4, 45.8],
    ["reeds", 22.6, 47.4],
    ["bush_big", 6.4, 47.6],
    ["bench", 34.8, 48.2],
    ["bush_small", 8.4, 48.2],
    ["flowers_pink", 38.4, 49.4],
    ["lantern", 38.8, 49.8],
    ["jangdok", 20.2, 50.6],
    ["grass_tall", 30, 52.4],
    ["willow", 23.4, 52.6],
    ["house_walled", 13, 53],
    ["house_porch", 34, 55.5],
  ];
  const byPosition = new Map();
  for (const [name, x, y] of placements) {
    const file = [name, x, y].join('-').replace(/\./g, '_');
    const sprite = 'choga-west-' + file;
    const base = town.sprites[name];
    if (!base) continue;
    town.sprites[sprite] = {w:base.w, h:base.h, foot:base.foot, ppu:base.ppu, flat:base.flat, src:folder + file + '.webp'};
    byPosition.set([name, x, y].join('|'), sprite);
  }
  map.objects = map.objects.map(placement => {
    const sprite = byPosition.get(placement.join('|'));
    return sprite ? [sprite, placement[1], placement[2]] : placement;
  });

  // 시안의 중심은 월드 (24, 43), 세로로 보이는 범위는 22칸이다.
  const ppu = 729 / 22;
  town.sprites.choga_west_ground = {src:folder + 'ground.webp', w:1080, h:729, ppu};
  map.groundDetail = {sprite:'choga_west_ground', x:24 - 540 / ppu, y:32};
}
