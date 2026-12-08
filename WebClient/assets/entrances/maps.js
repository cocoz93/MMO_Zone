// 마을 입구의 길표·지형 소품. 월드 좌표와 발밑 기준은 PortalTable 및 townProps와 같다.
(() => {
  'use strict';
  if (!window.TOWN) return;
  const maps = window.TOWN.maps;
  const scenery = {
    0: [
      ["flag", 48.9, 6.8],
      ["sign_north", 53, 7.7],
      ["trough", 54.8, 7.8],
      ["f_stakes", 48.1, 8.3],
      ["sign_west", 5, 39.6],
      ["w_barrels", 3.3, 44.4],
      ["sacks", 5.3, 45],
      ["c_minecart", 77.6, 39.4, 0.89],
      ["woodpile", 80.1, 46.4, 0.72],
      ["w_bamboo", 36.9, 83.4, 0.74],
      ["w_bamboo", 47, 83.2, 0.74],
      ["gate_brush", 73, 64.2, 1.12],
      ["f_cart_ruts", 73.3, 66.9, 0.72],
      ["f_hay_small", 68.2, 63.9, 0.84],
      ["f_stakes", 77.1, 64.3, 0.78],
      ["sign_field", 70.4, 63.1],
      ["s_hole", 27, 59.8, 2.1018],
      ["s_eggs", 29.5, 59.8],
      ["s_rubble_moss", 25.3, 60.2, 0.64],
      ["w_fern", 25.2, 58.6, 0.7],
      ["s_skin", 29.3, 61, 0.65],
      ["w_tree_hollow", 9.9, 8.8, 0.93],
      ["w_tree_vine", 16, 9, 0.88],
      ["w_fern", 10.9, 9.7],
      ["w_mushrooms", 15, 9.9, 0.68],
      ["w_pine_pair", 8, 5.5, 0.62],
      ["w_bush_pair", 17.8, 6.2, 0.7],
      ["sign_field", 47.5, 44.9],
      ["sign_fork", 62.9, 44.55],
      ["sign_snake", 24.8, 61.6],
      ["sign_forest", 10.7, 10.1],
      ["tracks", 60.403, 53.295],
    ],
    17: [
      ["s_hole", 46, 24.8, 2.2],
      ["c_mine_frame", 46, 25.05, 1.4],
      ["c_minecart", 48.2, 26.3, 0.79],
      ["c_torch", 43.7, 25.8, 0.81],
      ["c_rubble", 44.4, 26.4, 0.68],
      ["sign_kilnroad", 5.5, 51.7],
      ["sacks", 2.1, 53.6, 0.71],
      ["sign_mine", 43.5, 26.5],
    ],
    18: [
      ["sign_tideland", 77.6, 30.9],
      ["f_stakes", 74.6, 30.4, 0.6],
      ["v21_prop4", 58.1, 61.5, 0.85],
      ["v21_prop2", 58, 62, 0.57],
      ["v23_prop5", 41, 41.8, 0.8],
      ["v18_prop4", 36.7, 42.4, 0.67],
    ],
    19: [
      ["sign_postsouth", 31.7, 73.3],
      ["v19_prop3", 25.8, 72.9, 0.83],
      ["v20_prop2", 67.8, 52.4, 0.85],
      ["v24_prop3", 75.4, 14.8, 0.78],
    ],
    20: [
      ["gate_brush", 64, 5.4, 0.93],
      ["sign_bamboohome", 66.9, 5.5],
      ["v19_prop1", 17.2, 12.1, 0.91],
      ["v19_prop3", 21.1, 11.8, 0.84],
      ["v22_prop5", 13.4, 62.3, 1],
      ["v20_prop3", 10.7, 61.7, 0.7],
    ],
    21: [
      ["v21_prop4", 53.4, 35.1, 0.81],
      ["v21_prop2", 54.8, 37.1, 0.6],
    ],
    22: [
      ["r_gate", 52, 78.7, 0.78],
      ["r_pillar_fallen", 55.7, 79.1, 0.85],
      ["r_tiles", 52.2, 80.2, 0.68],
      ["r_bush_dry", 48.7, 78.8, 0.68],
      ["r_jar_broken", 54.8, 80.2, 0.63],
      ["v20_prop2", 38.2, 75.8, 0.74],
      ["v20_prop3", 45, 75.6, 0.68],
      ["sign_ruin", 48.8, 80.6],
      ["trail", 46.0, 83.0],
    ],
    23: [
      ["v23_prop5", 10.3, 31.2, 0.85],
      ["v23_prop3", 9.5, 32.8, 0.73],
    ],
    24: [
      ["v24_prop3", 17.7, 77.6, 0.63],
      ["v19_prop4", 12.3, 77.1, 0.58],
    ],
  };
  const artwork = {
    0: {
      sign_north: {"src": "assets/entrances/sign-north.webp", "w": 214, "h": 131, "foot": 126, "ppu": 38},
      sign_west: {"src": "assets/entrances/sign-west.webp", "w": 164, "h": 131, "foot": 126, "ppu": 38},
      sign_field: {"src": "assets/entrances/sign-field.webp", "w": 127, "h": 131, "foot": 126, "ppu": 38},
      sign_fork: {"src": "assets/entrances/sign-fork.webp", "w": 127, "h": 131, "foot": 126, "ppu": 38},
      sign_snake: {"src": "assets/entrances/sign-snake.webp", "w": 152, "h": 131, "foot": 126, "ppu": 38},
      sign_forest: {"src": "assets/entrances/sign-forest.webp", "w": 152, "h": 131, "foot": 126, "ppu": 38},
      tracks: {"src": "assets/entrances/tracks.webp", "w": 175, "h": 414, "foot": 413, "ppu": 38, "flat": true},
    },
    17: {
      sign_kilnroad: {"src": "assets/entrances/sign-kilnroad.webp", "w": 164, "h": 131, "foot": 126, "ppu": 38},
      sign_mine: {"src": "assets/entrances/sign-mine.webp", "w": 152, "h": 131, "foot": 126, "ppu": 38},
    },
    18: {
      sign_tideland: {"src": "assets/entrances/sign-tideland.webp", "w": 164, "h": 131, "foot": 126, "ppu": 38},
      v21_prop4: maps[21]?.art?.v21_prop4,
      v21_prop2: maps[21]?.art?.v21_prop2,
      v23_prop5: maps[23]?.art?.v23_prop5,
    },
    19: {
      sign_postsouth: {"src": "assets/entrances/sign-postsouth.webp", "w": 164, "h": 131, "foot": 126, "ppu": 38},
      v20_prop2: maps[20]?.art?.v20_prop2,
      v24_prop3: maps[24]?.art?.v24_prop3,
    },
    20: {
      sign_bamboohome: {"src": "assets/entrances/sign-bamboohome.webp", "w": 164, "h": 131, "foot": 126, "ppu": 38},
      v19_prop1: maps[19]?.art?.v19_prop1,
      v19_prop3: maps[19]?.art?.v19_prop3,
      v22_prop5: maps[22]?.art?.v22_prop5,
    },
    22: {
      r_gate: {"src": "assets/entrances/r_gate.webp", "w": 288, "h": 281, "foot": 277, "ppu": 36},
      sign_ruin: {"src": "assets/entrances/sign-ruin.webp", "w": 152, "h": 131, "foot": 126, "ppu": 38},
      trail: {"src": "assets/entrances/trail.webp", "w": 384, "h": 168, "foot": 167, "ppu": 24, "flat": true},
      v20_prop2: maps[20]?.art?.v20_prop2,
      v20_prop3: maps[20]?.art?.v20_prop3,
    },
    24: {
      v19_prop4: maps[19]?.art?.v19_prop4,
    },
  };
  for (const [id, objects] of Object.entries(scenery)) {
    const map = maps[id];
    if (!map) continue;
    map.landmarkEntrances = true;
    map.objects.push(...objects);
    map.art ||= {};
    for (const [name, sprite] of Object.entries(artwork[id] || {})) {
      if (sprite) map.art[name] = sprite;
    }
  }
})();
