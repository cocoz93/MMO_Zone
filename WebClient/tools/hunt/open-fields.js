'use strict';
// 마을 사이 오픈던전. 같은 통행 마스크에서 사냥터 바닥과 서버 차단 칸을 만든다.
// 사용: node WebClient/tools/hunt/open-fields.js [--check]
const fs = require('fs');
const path = require('path');
const png = require('../lpc/png');
const bin = path.resolve(__dirname, '../../../Run/bin');
const asset = path.resolve(__dirname, '../../assets/open-fields.js');
const size = 48;
const fields = [
  // 맵, 이름, 양쪽 마을의 포탈 번호, 큰길 방향, 권장 레벨, 월드맵 위치(1080×720), 바닥, 소품, 몬스터
  [25,'숯가마 옛길',[33,34],'e',[1,10],[520,381],['grass','dirt'],['f_tree','f_cart_ruts','c_minecart','h_campfire'],101],
  [26,'갈대둑길',[35,36],'w',[5,15],[300,446],['water','grass'],['f_reeds','f_rocks_flat','f_fence_broken','f_puddle'],103],
  [27,'안개 솔숲길',[37,38],'n',[15,25],[426,268],['forest_a','forest_b'],['w_pine','w_pine_pair','w_fern','w_log_moss'],111],
  [28,'죽순 오솔길',[49,50],'s',[15,25],[507,538],['grass','forest_b'],['w_bamboo','w_bush_pair','w_grass_tall','w_stump'],113],
  [29,'대숲 벼랑길',[39,40],'s',[25,35],[934,370],['forest_b','dirt'],['w_bamboo','w_rock_moss','h_ledge_ladder','w_tent'],115],
  [30,'구름돌 층계',[47,48],'n',[75,90],[613,171],['ruins_b','ruins_c'],['r_lantern','r_stairs','r_pillar_fallen','r_pavilion'],144],
  [31,'진주 여울',[41,42],'s',[35,50],[324,467],['water','dirt'],['s_rocks_small','c_crystal_blue','f_reeds','s_puddle'],121],
  [32,'난파선 모래톱',[45,46],'e',[50,65],[653,586],['water','dirt'],['w_barrels','f_fence_broken','r_cart_down','f_reeds'],131],
  [33,'붉은 흙성길',[43,44],'w',[65,80],[172,346],['ruins_a','dirt'],['r_wall_h','r_banner','r_jar_broken','r_lion'],134],
  [34,'잿길 고개',null,'e',[5,10],[637,377],['grass','dirt'],['f_rocks_flat','c_minecart','h_campfire','w_stump'],103],
  [35,'폐가마 굴',null,'n',[6,10],[593,286],['cave_a','cave_b'],['c_rock_big','c_minecart','c_crystal_blue','r_jar_broken'],103]
];
// 굴 끝 방에 사는 몬스터 — 맵: [몬스터, 수, 주기(초)]. 주머니 구역의 몬스터(fields 끝 칸)와 따로 한 구역을 더 쓴다(12-16 폐가마 굴 뱀)
const chamberMobs = { 35: [5, 3, 15] };
const CHAMBER_U = 39;   // 맵 35 굴 끝 방 중심의 u — 열린 칸 계산 · 바닥 곡선 · 방 구역이 같은 값을 쓴다
function terrain(id, direction, props, base) {
  function cell(u,v) {
    if(direction==='n') return [v, size-1-u];
    if(direction==='s') return [size-1-v, u];
    if(direction==='w') return [size-1-u, size-1-v];
    return [u,v];
  }
  const phase=(id-25)*.67;
  const bend=u=>3.5*Math.sin(u*.12+phase)+1.8*Math.sin(u*.21-phase);
  const road=u=>24+Math.round(bend(u));
  const pockets=[[16, road(16)-9],[33, road(33)+9]];
  const objects=[], open=new Uint8Array(size*size), blocks=[], spawns=[];
  function prop(name,u,v,scale) {
    const [x,y]=cell(u,v);
    objects.push([name,x+.5,y+.5,scale]);
  }
  for(let u=0;u<size;u++) for(let v=0;v<size;v++) {
    const [x,y]=cell(u,v), distance=Math.abs(v-road(u));
    const clearing=pockets.some(([a,b])=>Math.hypot((u-a)*.82,v-b)<4.8);
    const spur=pockets.some(([a,b])=>Math.abs(u-a)<=2 && v>=Math.min(road(a),b) && v<=Math.max(road(a),b));
    const chamber=id===35 && Math.hypot((u-CHAMBER_U)*.77,v-road(CHAMBER_U))<6;
    if((distance<=4 || clearing || spur || chamber) && (id!==35 || u<=44)) open[y*size+x]=1;
    else if(distance<14 && (u*67+v*31+id*11)%29===0){
      const name=props[(u+v)%props.length];
      if(id===34 && (name==='c_minecart' || name==='h_campfire')) continue;
      if(id===31 && name==='s_puddle') continue;
      if(id===25 && name==='f_cart_ruts') continue;
      prop(name,u,v,.52+.12*((u+2*v)%4));
    }
  }
  for(let y=0;y<size;y++) {
    for(let x=0;x<size;x++) {
      if(open[y*size+x]) continue;
      const start=x;
      while(x+1<size && !open[y*size+x+1]) x++;
      blocks.push([id,start,y,x,y,'field_edge']);
    }
  }
  for(const [i,[u,v]] of pockets.entries()) {
    const [x,y]=cell(u,v);
    spawns.push([x-2,y-2,x+3,y+3]); // SpawnRegion의 오른쪽·아래쪽은 제외된다.
    if(id!==25 || i) prop(i?'h_milestone':'f_stakes',u-2,road(u)+(i?4:-4),.8);
  }
  if(id===25){
    objects.push(['sign_kiln_fork',18.9,25.35,1],['c_rock_big',14.45,17.65,.72],
      ['c_rock_big',17.55,17.65,.68],['s_hole',16,17.98,.95],['c_minecart',18.2,18.8,.62]);
    // 굴 입구 바로 앞에는 몬스터를 생성하지 않는다.
    spawns[0]=[12,27,16,30];
  }
  if(id===34) objects.push(['c_minecart',14,22,.84],['c_rock_big',12.5,23.8,.8],
    ['c_rock_big',11.6,24.5,.46],['w_stump',15.6,21.6,.61],['h_campfire',31.5,29.7,.65]);
  if(id===31) objects.push(['f_reeds',21,12,.8],['f_reeds',20.2,12.5,.63],
    ['s_rocks_small',26,8,.8],['s_rocks_small',26.7,8.7,.48]);
  const cartTracks=id===25 || id===34, shore=base==='water';
  const resolution=cartTracks || id===31 ? 12 : 8;
  const side=size*resolution, pixels=Buffer.alloc(side*side*4);
  const bound=n=>Math.max(0,Math.min(1,n));
  const indexAt=(x,y)=>Math.max(0,Math.min(size-1,y))*size+Math.max(0,Math.min(size-1,x));
  // 길과 빈터가 만나는 오목한 모서리도 둥글게 잇는다. 거리 단위는 타일이다.
  function join(a,b){
    const overlap=Math.max(0,1-Math.abs(a-b)/1.6);
    return Math.min(a,b)-.4*overlap*overlap;
  }
  function edgeDistance(x,y){
    // cell의 역변환. 모든 방향에서 같은 길·빈터 좌표를 사용한다.
    let u=x, v=y;
    if(direction==='w'){ u=size-1-x; v=size-1-y; }
    if(direction==='n'){ u=size-1-y; v=x; }
    if(direction==='s'){ u=y; v=size-1-x; }
    let edge=Math.abs(v-24-bend(u))-4.5;
    for(const [a,b] of pockets){
      const yard=Math.hypot((u-a)*.82,v-b)-4.8;
      const spur=Math.max(Math.abs(u-a)-2.5,Math.min(road(a),b)-v-.5,v-Math.max(road(a),b)-.5);
      edge=join(edge,join(yard,spur));
    }
    if(id===35){
      edge=join(edge,Math.hypot((u-CHAMBER_U)*.77,v-road(CHAMBER_U))-6);
      edge=Math.max(edge,u-44.5+.04*(v-road(44))**2);
    }
    // 큰 굴곡 위에 잔 굴곡을 포갠다. 맵 좌표에 고정해 바닥 조각 사이에서도 이어진다.
    return edge+.27*Math.sin(u*.94+v*.71+phase)+.15*Math.sin(v*2.9-u*1.71)
               +.07*Math.sin(u*5.4+v*3.3)*Math.cos(v*4.6-u);
  }
  // 연속 곡선과 반올림된 실제 통행 칸이 다른 곳만 보정해 해안·샛길의 판정을 맞춘다.
  const correction=new Float32Array(open.length);
  for(let y=0;y<size;y++) for(let x=0;x<size;x++){
    const i=y*size+x, edge=edgeDistance(x,y);
    correction[i]=(open[i] ? Math.min(-.12,edge) : Math.max(.12,edge))-edge;
  }
  for(let y=0;y<side;y++) for(let x=0;x<side;x++) {
    const index=(y*side+x)*4;
    const wx=(x+.5)/resolution-.5, wy=(y+.5)/resolution-.5;
    // R은 바닥 혼합, G는 수레 바퀴 자국, B는 얕은 물이다.
    const ix=Math.floor(wx), iy=Math.floor(wy), fx=wx-ix, fy=wy-iy;
    const a=correction[indexAt(ix,iy)]*(1-fx)+correction[indexAt(ix+1,iy)]*fx;
    const b=correction[indexAt(ix,iy+1)]*(1-fx)+correction[indexAt(ix+1,iy+1)]*fx;
    // 판정은 칸 전체를 열지만 곡선은 칸 중심을 지난다. 해안은 한 칸 바깥으로 보내 발밑까지 물이 들어오지 않게 한다.
    const edge=edgeDistance(wx,wy)+a*(1-fy)+b*fy-(shore ? 1 : 0);
    const ripple=Math.sin(wx*2.1+wy*.7+phase)*Math.cos(wy*1.2-wx*.4);
    const blend=bound(.5-edge/(1.25+.4*ripple));
    pixels[index]=Math.round(255*blend*blend*(3-2*blend));
    if(shore){
      if(open[Math.floor(y/resolution)*size+Math.floor(x/resolution)] && pixels[index]<128)
        throw Error('통행 칸에 물이 그려짐: 맵 '+id+' ('+x+', '+y+' px)');
      const shallows=bound(1-Math.abs(edge-.38)/(.72+.20*ripple));
      pixels[index+2]=Math.round((62+24*ripple)*shallows*shallows);
    }
    if(cartTracks) pixels[index+1]=Math.round(58*bound(1-Math.abs(Math.abs(wy-24-bend(wx))-.57)*5.5));
    pixels[index+3]=255;
  }
  const onRoad=u=>cell(u,road(u));
  // 굴 끝 방 구역 — 방 중심 칸에 주머니 구역과 같은 5×5 꼴. 네모 칸이 다 열려 있어야 한다(SpawnRegion 의 오른쪽·아래쪽은 제외)
  let chamberSpawn=null;
  if(id===35){
    const [cx,cy]=onRoad(CHAMBER_U);
    chamberSpawn=[cx-2,cy-2,cx+3,cy+3];
    for(let y=chamberSpawn[1];y<chamberSpawn[3];y++) for(let x=chamberSpawn[0];x<chamberSpawn[2];x++)
      if(!open[y*size+x]) throw Error('맵 35 굴 끝 방 구역이 막힌 칸에 닿음');
  }
  return {objects,blocks,spawns,chamberSpawn,center:onRoad(23),ends:[onRoad(3),onRoad(44)],landings:[onRoad(7),onRoad(40)],
    junctions:pockets.map(([u])=>onRoad(u)),resolution,mask:png.encode({w:side,h:side,data:pixels}).toString('base64')};
}
const ids=new Set(fields.map(f=>f[0]));
function table(name) {
  const file=path.join(bin,name+'.csv'), old=fs.readFileSync(file,'utf8');
  return {file,old,lines:old.trimEnd().split(/\r?\n/),newline:old.includes('\r\n')?'\r\n':'\n'};
}
const maps=table('MapTable'), portals=table('PortalTable'), blocks=table('BlockTable'), spawns=table('SpawnRegion');
const portalRows=new Map(portals.lines.filter(l=>/^\d+,/.test(l)).map(l=>[Number(l.split(',')[0]),l.split(',')]));
const graphics={}, layouts=new Map(), mapRows=[], blockRows=[], spawnRows=[];
for(const [id,name,ends,dir,level,pin,tex,props,mob] of fields) {
  const t=terrain(id,dir,props,tex[0]);
  layouts.set(id,t);
  mapRows.push([id,size,size,'dungeon',...t.center,...t.center,'',...level]);
  blockRows.push(...t.blocks);
  for(const rect of t.spawns) spawnRows.push([id,...rect,mob,3,15]);
  if(chamberMobs[id]) spawnRows.push([id,...t.chamberSpawn,...chamberMobs[id]]);
  graphics[id]={cells:size,zone:'open',base:tex[0],patch:tex[1],mask:t.mask,objects:t.objects,trees:[],
    name,worldPin:pin,overseas:id>=31 && id<=33,junctions:t.junctions};
  graphics[id].detailMaskPx=t.resolution;
  if(id===25 || id===34 || id===35) graphics[id].quietPortals=true;
  if(id===25){
    graphics[id].art={sign_kiln_fork:{src:'assets/entrances/sign-kiln-fork.webp',w:189,h:131,foot:126,ppu:38}};
    graphics[id].portalArt={820:'c_mine_frame'};
  }
  if(id===35) graphics[id].portalArt={821:'c_mine_frame'};
  if(id===31 || id===32) graphics[id].patchTint='#f1d59c60';
  if(!ends) continue;
  const townExits=ends.map(key=>portalRows.get(key));
  for(let i=0;i<2;i++) {
    const current=townExits[i], reverse=townExits[1-i], backId=800+(id-25)*2+i;
    // 최초 변환은 반대편 직행 포탈의 도착점을, 그 뒤부터는 필드→마을 포탈의 도착점을 보존한다.
    const split=id===25 && i===1 && portalRows.has(819);
    const back=portalRows.get(split?819:backId)||reverse;
    if(+back[5]!==+current[1] || (portalRows.has(backId) && +back[1]!== (split?34:id)))
      throw Error(name+' 마을 귀환 지점 불일치');
    portalRows.set(backId,[backId,id,...t.ends[i],2,current[1],...back.slice(6)]);
    portalRows.set(ends[i],[...current.slice(0,5),id,...t.landings[i],name]);
  }
}
const kiln=layouts.get(25), ridge=layouts.get(34), cave=layouts.get(35);
const townReturn=portalRows.get(801), townExit=portalRows.get(34);
portalRows.set(819,[819,34,...ridge.ends[1],2,...townReturn.slice(5)]);
portalRows.set(34,[...townExit.slice(0,5),34,...ridge.landings[1],graphics[34].name]);
portalRows.set(801,[801,25,...kiln.ends[1],2,34,...ridge.landings[0],graphics[34].name]);
portalRows.set(818,[818,34,...ridge.ends[0],2,25,...kiln.landings[1],graphics[25].name]);
portalRows.set(820,[820,25,16,18,2,35,...cave.landings[0],graphics[35].name]);
portalRows.set(821,[821,35,...cave.ends[0],2,25,16,22,graphics[25].name]);
function fieldRows(t,rows,prepend=false) {
  const kept=t.lines.filter(l=>!ids.has(Number(l.split(',')[0])));
  const at=prepend?kept.findIndex(l=>/^\d+,/.test(l)):kept.length;
  return [...kept.slice(0,at),...rows.map(r=>r.join(',')),...kept.slice(at)];
}
const portalLines=portals.lines.map(l=>{
  const key=Number(l.split(',')[0]);
  if(!portalRows.has(key)) return l;
  const row=portalRows.get(key); portalRows.delete(key); return row.join(',');
});
for(const row of portalRows.values()) portalLines.push(row.join(','));
const outputs=new Map();
for(const [t,rows] of [[maps,fieldRows(maps,mapRows)],[portals,portalLines],[blocks,fieldRows(blocks,blockRows,true)],[spawns,fieldRows(spawns,spawnRows)]])
  outputs.set(t.file,rows.join(t.newline)+t.newline);
const script='// WebClient/tools/hunt/open-fields.js 에서 생성\nif(window.HUNT){\n'+
  '  window.HUNT.tex.water=window.TOWN_PAINT?.tex.water || window.HUNT.tex.forest_c;\n'+
  '  Object.assign(window.HUNT.maps,'+JSON.stringify(graphics)+');\n}\n';
outputs.set(asset,script);
for(const [file,content] of outputs) {
  if(fs.existsSync(file) && fs.readFileSync(file,'utf8')===content) continue;
  if(process.argv.includes('--check')) throw Error('다시 생성할 파일: '+file);
  fs.writeFileSync(file,content);
}
