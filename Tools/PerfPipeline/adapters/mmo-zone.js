'use strict';
// MMO_Zone 연결부(플랜 7절 조각 16) — 몸통이 부르는 약속 열넷을 존 서버(MMOServer)와 부하 더미(MMOStressClient)에 맞춰 채운다. 서버를 아는 곳은 연결부뿐이다
//   작업 폴더 = 리포 뿌리(이 워크트리). 수정기는 .git 이 있는 작업 폴더를 git 목록으로 본다(lib/fix.js — 빌드 폴더 · .git 을 안 걷는다)
//   실행 묶음 = <판 묶음>/bundles/<성능 지문>/ — Run/bin 의 실행 파일 · pdb · 표(csv) · DLL · 설정(ini)을 사본으로 뜬다(봇 테스트 Sandbox.h:136 의 확장자 넷에 pdb 를 더하고 다른 서버 · 클라 실행 파일은 뺀다)
//     묶음 지문(bundle.json)은 실행 파일 · pdb · 표 · DLL 만 본다 — 설정 사본은 판마다 포트를 넣어 다시 쓰기 때문이다. 암호 파일(DbPassword.local.ini)은 사본만 두고 지문도 안 적는다
//   설정은 묶음 안의 사본만 고친다 — 바이트를 latin1 로 읽어 [절] 안의 ASCII 열쇠 줄 값만 바꾸고 그대로 쓴다(CP949 본문 · 무BOM · 줄 끝 유지).
//     리포의 Run/bin/*.ini 는 열기만 하고 쓰지 않는다. 서버에는 --config 로 사본 이름을 넘긴다(main.cpp:42 — 실행 파일 옆의 파일 이름) · 로그는 --log-dir 로 판 폴더에
//     사본 값 = 공정 전용 DB(gamedb_perf — 판마다 schema.sql 로 새로 만든다. 봇 시험의 gamedb_test 는 안 건드린다) · 빈 포트 넷(존 · 존 감시 · 더미 감시 · Prometheus) · 혼자 뜨는 존(Run/3. MMO_stress.bat:41 과 같은 Mode · MonitorEnabled · UseServerLink).
//     저장 주기 SavePeriodSec(MMOServerConfig.ini:70 = 300)는 안 바꾼다(MMO_Zone/CLAUDE.md — 끄지 말 것)
//   적용 확인 셋(띄운 뒤 · 더미를 붙이기 전) — ① 사본을 다시 읽어 넣은 값인가 ② 존 포트가 띄운 pid 로 열렸나(netstat) ③ MySQL 접속 목록에서 그 pid 의 접속이 시험 DB 인가(가정 — 조각 16 에서 관측해 굳힘)
//     하나라도 거짓이면 더미를 안 붙이고 끄고 「띄우지 못함」 — 실제 DB 에 쓰는 일을 막는 쪽이 먼저다
//   지표 = 판마다 Prometheus(지표 저장 프로그램 · 내 PC · 무료)를 띄워 사본 포트를 긁게 하고(Run/3. MMO_stress.bat:78 의 명령 · 긁는 대상만 사본 포트로),
//     식은 Monitoring/queries.json 것을 그대로 쓴다($W = 장면의 측정 구간 초). 판정 지표 = gameloop_cpu(:32) · 보조 = system_cpu_total(:38 — 가정)
//   시험 전용 — 환경 변수 PERF_MMO_FAKE=<가짜.js> 면 서버 · 더미 · Prometheus 대신 node <가짜.js> <역할> 을 띄운다(명령줄 기록은 묶음의 실행 파일 그대로).
//     가짜 판에서는 ③ MySQL 접속 확인을 안 본다(가짜 서버는 DB 에 안 붙는다 — 판 기록에 「안 봄」으로 남긴다)
const fs = require('fs');
const net = require('net');
const http = require('http');
const path = require('path');
const crypto = require('crypto');
const cp = require('child_process');
const { repoRoot, runsDir, config } = require('../lib/paths');
const { perfHash, fileSha } = require('../lib/srchash');
const { writeBundle } = require('../lib/measure');
const lock = require('../lib/lock');
const READY = require('./mmo-zone-ready');

const EXE = 'MMOServer.exe';
const DUMMY = 'MMOStressClient.exe';
const SERVER_INI = 'MMOServerConfig.ini';
const STRESS_INI = 'MMOStressConfig.ini';
const PROM_REL = 'Monitoring/prometheus-3.4.1.windows-amd64/prometheus.exe';
const MYSQL_DIR = process.env.MYSQL_DIR || 'C:/Program Files/MySQL/MySQL Server 8.0';   // doctor.js 와 같은 기본값
// 공정 전용 DB — 판마다 지우고 리포의 schema.sql 로 새로 만든다(빈 DB = 원본). 더미는 자동 번호(1부터)로 들어와 앞 판이 남긴 레벨 · 돈 · 맵을 그대로 이어받기 때문이다
//   (12-17 사냥터 시험 판 — 300명이 다음 판을 맵 5 에서 시작하게 됨: MyDocs/claude-plans/perf-pipeline/hunt-pilot/result.md). 빈 DB 면 모두 1레벨 · 돈 0 · 시작 구역에서 들어온다
const PERF_DB = 'gamedb_perf';
const SCHEMA_REL = 'MMOServer/MMOServer/DB/schema.sql';
const TEST_DBS = [PERF_DB];
const FAKE = process.env.PERF_MMO_FAKE || '';
// 묶음 지문에 넣는 것 — 실행 파일 · pdb · 표 · DLL(설정 · 암호 파일은 사본만)
const BUNDLE_PICK = n => /\.(exe|pdb|csv|dll)$/i.test(n) && !/^(Lan|Echo|Accept|Game|Account|Character|World)/i.test(n);
const COPY_PICK = n => BUNDLE_PICK(n) || /\.ini$/i.test(n);

// 장면 — 판 하나는 부하 10분, 그 끝 5분을 본다(플랜 10절 4 · Run/membership-ab.ps1:171-174 · Monitoring/metrics-collect.ps1:8-11).
//   부하 크기는 리포 설정(MMOStressConfig.ini 의 ClientCount · ClientsPerThread — 커밋 기준 5599/1400) 그대로 — 연결부는 포트 · 끝 시간만 바꾼다.
//     예외 = 판 인자 perRun.load(한계 찾기 — lib/limit.js)가 있으면 그 값을 ClientCount 로 사본에 넣는다(ClientsPerThread 는 그대로)
//   장면 둘(12-17 사용자 결정) — 마을(맵 0 · 이동 · 채팅)과 사냥터(맵 5 · 더미 사냥 역할). 장면마다 더미 설정(stress — MMOStressConfig.ini [Scenario])을 사본에 넣는다
//     사냥터 = 맵 5(100×100 · 권장 레벨 1~5 · 몬스터 52). 더미는 1레벨 새 캐릭터라 맵 1(권장 15~21)에선 죽어 마을에서 되살아난다(CombatHandler.cpp:513)
//     — MyDocs/claude-plans/perf-pipeline/hunt-scene-plan.md. 두 장면 모두 무작위 존 이동은 끈다(ZoneChangeProbability 0 — 마을 판에 사냥터가 섞이지 않게)
const SCENES = [
  { name: 'town', warmup: 300, window: 300, required: true, kind: 'synthetic', map: 0, stress: { HuntMapId: 0, ZoneChangeProbability: 0 } },
  { name: 'hunt', warmup: 300, window: 300, required: true, kind: 'synthetic', map: 5, stress: { HuntMapId: 5, ZoneChangeProbability: 0 } },
];
const LONG_MIN = 60;   // 장시간 판(플랜 4.6 — 사용자 확정 60분)

// 지표 — queries.json 의 이름. 판정 · 보조 · 부하 통제 · 필수 조건(처리량 · 손실 · 지연)
const Q = {
  primary: 'gameloop_cpu', secondary: 'system_cpu_total',
  control: ['session_count', 'dummy_send_pps'],
  throughput: 'send_pps',
  loss: ['send_queue_overflow_rate', 'dummy_recv_overflow_rate', 'dummy_kicked_rate'],
  latency: ['tick_p99_ms', 'handle_p99_ms', 'dummy_rtt_p99_ms'],
  phases: ['network_ms_per_tick', 'gamelogic_ms_per_tick', 'broadcast_ms_per_tick'],
};
// queries.json 에 없는 것 — 창 안의 틱 수 · 40ms · 200ms 경계 아래 틱 수(DummyQaTest.cpp:129-130 의 le 값) · 서버가 버린 패킷(:473) · 받은 패킷(:474)
const EXTRA = {
  ticks: 'increase(mmo_tick_duration_seconds_count{job="mmo_server"}[$W])',
  upTo40: 'increase(mmo_tick_duration_seconds_bucket{job="mmo_server",le="0.04"}[$W])',
  upTo200: 'increase(mmo_tick_duration_seconds_bucket{job="mmo_server",le="0.2"}[$W])',
  dropped: 'sum(increase(mmo_packet_errors_total{job="mmo_server"}[$W]))',
  recv: 'sum(increase(mmo_recv_packets_total{job="mmo_server"}[$W]))',
  // 맵 사냥꾼(사냥터 장면) — 기록만. hunt_hit_person 은 0 이어야 한다(0 이 아니면 더미끼리 싸운 판이다)
  hunt_hit: 'sum(increase(mmo_dummy_map_hunt_attack_hit_total{job="stress_client"}[$W]))',
  hunt_hit_person: 'sum(increase(mmo_dummy_map_hunt_hit_person_total{job="stress_client"}[$W]))',
  hunt_self_death: 'sum(increase(mmo_dummy_map_hunt_self_death_total{job="stress_client"}[$W]))',
};

// ── INI 사본 — 바이트 그대로(latin1 = 바이트 하나가 글자 하나). [section] 안의 key= 줄 값만 바꾼다. 못 찾으면 예외(조용히 기본값으로 떨어지지 않게 — Sandbox.h:194)
function iniLines(text) { return text.split(/(?<=\n)/); }
function setIni(text, section, key, value) {
  if (!/^[\x20-\x7e]*$/.test(String(value)) || !/^[A-Za-z0-9_.]+$/.test(key)) throw new Error(`ASCII 열쇠 · 값만 넣는다: [${section}] ${key}`);
  let cur = null, hit = false;
  const out = iniLines(text).map(l => {
    const body = l.replace(/\r?\n$/, ''), end = l.slice(body.length);
    const s = body.replace(/^[ \t]+/, '');
    const m = /^\[([^\]]*)\]/.exec(s);
    if (m) { cur = m[1]; return l; }
    if (!hit && cur === section) {
      const k = new RegExp(`^${key.replace(/\./g, '\\.')}[ \\t]*=[ \\t]*`).exec(s);   // = 뒤 띄어쓰기까지 그대로 두고 값만 바꾼다
      if (k) { hit = true; return body.slice(0, body.length - s.length) + s.slice(0, k[0].length) + value + end; }
    }
    return l;
  });
  if (!hit) throw new Error(`설정 열쇠를 못 찾음: [${section}] ${key}`);
  return out.join('');
}
function getIni(text, section, key) {
  let cur = null;
  for (const l of iniLines(text)) {
    const s = l.replace(/\r?\n$/, '').replace(/^[ \t]+/, '');
    const m = /^\[([^\]]*)\]/.exec(s);
    if (m) { cur = m[1]; continue; }
    if (cur === section) { const k = new RegExp(`^${key}[ \\t]*=(.*)$`).exec(s); if (k) return k[1].trim(); }
  }
  return null;
}
const readLatin1 = f => fs.readFileSync(f, 'latin1');
const writeLatin1 = (f, s) => fs.writeFileSync(f, Buffer.from(s, 'latin1'));

// 장면 조건 지문 — 한계(몇 명에서 무너지나)가 묶인 조건. 바뀌면 lib/loadref.js 가 옛 한계 · 옛 흔들림 표본을 안 쓴다
//   넣는 것: 그 장면 맵의 줄(맵 크기 · 시작 구역 · 막힌 칸 · 몬스터 자리와 수와 리젠) + 더미 행동([Timing] · [Scenario]에 장면 값을 덮은 것). 줄 순서와 설명 칸(name · note)은 안 본다
//   안 넣는 것: 다른 맵의 줄 · 아이템 · 스킬 · 몬스터 능력치 · 서버 소스 · 더미 소스 — 넣으면 컨텐츠를 고칠 때마다 장면당 약 2시간짜리 한계 찾기를 다시 해야 한다.
//     그 변화는 옛 · 새를 같은 인원으로 견주는 교대 비교가 본다. 이것들로 한계가 크게 옮겨 갔다고 보이면 사람이 perf.js limit 을 다시 부른다
const BASIS_TABLES = ['MapTable.csv', 'BlockTable.csv', 'SpawnRegion.csv'];
function sceneBasis(dir, name) {
  const sc = SCENES.find(s => s.name === name);
  if (!sc) throw new Error(`모르는 장면: ${name}`);
  const parts = [];
  for (const t of BASIS_TABLES) {
    const rows = fs.readFileSync(path.join(dir, t), 'utf8').replace(/^\uFEFF/, '').split(/\r?\n/).filter(l => l.trim() && !/^\s*#/.test(l)).map(l => l.split(',').map(c => c.trim()));
    const head = rows.shift() || [], at = head.indexOf('mapId');
    if (at < 0) throw new Error(`${t} 머리 줄에 mapId 칸이 없음`);
    const keep = head.map((h, i) => i).filter(i => !['name', 'note'].includes(head[i]));
    const mine = rows.filter(r => r[at] === String(sc.map));
    if (t === 'MapTable.csv' && mine.length !== 1) throw new Error(`${t} 에 맵 ${sc.map} 줄이 ${mine.length}개(하나여야 함)`);
    parts.push(t, keep.map(i => head[i]).join(','), ...mine.map(r => keep.map(i => r[i]).join(',')).sort());
  }
  let cur = null;
  const ini = {};
  for (const l of readLatin1(path.join(dir, STRESS_INI)).split(/\r?\n/)) {
    const m = /^\s*\[([^\]]*)\]/.exec(l), kv = /^\s*([A-Za-z0-9_.]+)\s*=\s*([^;]*)/.exec(l);
    if (m) cur = m[1]; else if (kv && ['Timing', 'Scenario'].includes(cur)) ini[`${cur}.${kv[1]}`] = kv[2].trim();
  }
  if (!Object.keys(ini).length) throw new Error(`${STRESS_INI} 에서 [Timing] · [Scenario] 를 못 읽음`);
  for (const [k, v] of Object.entries(sc.stress)) ini[`Scenario.${k}`] = String(v);
  parts.push(...Object.keys(ini).sort().map(k => `${k}=${ini[k]}`));
  return crypto.createHash('sha256').update(parts.join('\n')).digest('hex').slice(0, 12);
}

// 사본에 넣는 값 — [파일, 절, 열쇠, 값]
function iniPlan(ports, load = null, scene = null) {
  const plan = [
    [SERVER_INI, 'Server', 'Mode', 'GameServer'],
    [SERVER_INI, 'Server', 'Port', ports.zone],
    [SERVER_INI, 'Server', 'MonitorPort', ports.zoneMon],
    [SERVER_INI, 'Server', 'MonitorEnabled', 1],
    [SERVER_INI, 'DB', 'Database', PERF_DB],
    [SERVER_INI, 'Zone', 'UseServerLink', 0],
    [STRESS_INI, 'Connection', 'ServerIp', '127.0.0.1'],
    [STRESS_INI, 'Connection', 'Port', ports.zone],
    [STRESS_INI, 'Monitor', 'MonitorPort', ports.dummyMon],
    [STRESS_INI, 'Test', 'TestDurationSec', 0],   // 끝은 연결부가 정한다(DummyQaTest.cpp:319 와 같음)
  ];
  if (load !== null) plan.push([STRESS_INI, 'Connection', 'ClientCount', load]);   // 판마다 더미 수(한계 찾기 · 한계 × 비율)
  for (const [k, v] of Object.entries((scene && scene.stress) || {})) plan.push([STRESS_INI, 'Scenario', k, v]);   // 장면의 더미 설정
  return plan;
}
// 부하 크기 — 판 인자의 load(양의 정수)만 받는다. 없으면 null(리포 값 그대로). 꼴이 틀리면 예외(조용히 리포 값으로 떨어지지 않게)
function loadOf(perRun) {
  if (!perRun || perRun.load === undefined || perRun.load === null) return null;
  if (!Number.isInteger(perRun.load) || perRun.load <= 0) throw new Error(`부하 크기는 양의 정수여야 함: ${perRun.load}`);
  return perRun.load;
}
// 넘긴 값(requested) · 사본을 다시 읽은 값(applied)의 열쇠 이름
const keyOf = (file, section, key) => `${file === SERVER_INI ? 'server' : 'stress'}.${section}.${key}`;

// ── 빈 포트 — 묶음 시작 + 0~3. 봇 테스트(Sandbox.h:82-84 = 30000~44397)와 윈도 동적 포트(49152~) 사이에서 pid 로 고르고, 하나라도 못 열면 다음 묶음
const PORT_BASE = 44400, PORT_STRIDE = 8, PORT_SLOTS = 590;
function portFree(port) {
  return new Promise(res => {
    const s = net.createServer();
    s.once('error', () => res(false));
    s.listen({ port, host: '0.0.0.0', exclusive: true }, () => s.close(() => res(true)));
  });
}
async function pickPorts() {
  for (let i = 0; i < PORT_SLOTS; i++) {
    const b = PORT_BASE + ((process.pid + i) % PORT_SLOTS) * PORT_STRIDE;
    let ok = true;
    for (let k = 0; k < 4 && ok; k++) ok = await portFree(b + k);
    if (ok) return { zone: b, zoneMon: b + 1, dummyMon: b + 2, prom: b + 3 };
  }
  throw new Error('빈 포트 묶음을 못 찾음');
}

// ── netstat — 듣는 포트의 pid · 그 pid 가 MySQL(3306)에 붙은 자기 쪽 포트
function netstat() {
  const r = cp.spawnSync('netstat', ['-ano', '-p', 'TCP'], { encoding: 'utf8', windowsHide: true });
  return (r.stdout || '').split(/\r?\n/).map(l => l.trim().split(/\s+/)).filter(c => c[0] === 'TCP' && c.length >= 5)
    .map(c => ({ local: c[1], remote: c[2], state: c[3], pid: Number(c[4]) }));
}
const portOf = a => Number(String(a).split(':').pop());
function listenerPid(port) { const l = netstat().find(x => x.state === 'LISTENING' && portOf(x.local) === port); return l ? l.pid : null; }
// MySQL 접속 목록(information_schema.PROCESSLIST)에서 그 pid 의 접속이 어느 DB 인가 — HOST 칸 = <주소>:<클라 쪽 포트>
function dbOfPid(pid) {
  const mine = netstat().filter(x => x.pid === pid && portOf(x.remote) === 3306 && x.state === 'ESTABLISHED').map(x => portOf(x.local));
  if (!mine.length) return { ok: false, conns: 0, dbs: [], why: `pid ${pid} 의 MySQL 접속이 netstat 에 없음` };
  const mysql = path.join(MYSQL_DIR, 'bin', 'mysql.exe');
  const r = cp.spawnSync(mysql, ['--login-path=mmo_root', '-N', '-B', '-e', 'SELECT HOST, IFNULL(DB, \'\') FROM information_schema.PROCESSLIST'], { encoding: 'utf8', windowsHide: true });
  if (r.status !== 0) return { ok: false, conns: mine.length, dbs: [], why: `MySQL 접속 목록을 못 읽음 — 끝 코드 ${r.status}` };
  const rows = r.stdout.split(/\r?\n/).filter(Boolean).map(l => l.split('\t')).filter(c => mine.includes(portOf(c[0])));
  const dbs = [...new Set(rows.map(c => c[1]))];
  const ok = rows.length > 0 && dbs.every(d => TEST_DBS.includes(d));
  return { ok, conns: mine.length, matched: rows.length, dbs, why: ok ? null : rows.length ? `시험 DB 가 아닌 접속: ${dbs.join(' · ')}` : '접속 목록에 그 pid 의 접속이 없음' };
}

// 공정 전용 DB 를 새로 만드는 SQL — schema.sql 의 DB 이름만 바꾼다. 게임 계정 권한은 실제 DB 와 같은 셋(읽기 · 넣기 · 고치기)
function freshDbSql(schema) {
  const body = schema.replace(/^\uFEFF/, '').replace(/\bgamedb\b/g, PERF_DB);
  if (!new RegExp(`^USE ${PERF_DB};`, 'm').test(body)) throw new Error(`${SCHEMA_REL} 에 USE gamedb 줄이 없음 — 다른 DB 를 건드릴 수 있어 멈춤`);
  return `DROP DATABASE IF EXISTS ${PERF_DB};\n${body}\nGRANT SELECT, INSERT, UPDATE ON \`${PERF_DB}\`.* TO \`game_server\`@\`127.0.0.1\`;\n`
    + `SELECT 'characters', COUNT(*) FROM ${PERF_DB}.characters;\n`;
}
// 새로 만들기 — 끝에 캐릭터 줄 수를 다시 읽어 0 인지 본다. { ms, characters }. 못 만들면 예외(앞 판의 흔적이 남은 DB 로 재지 않는다)
function freshDb(root) {
  const t0 = Date.now();
  const r = cp.spawnSync(path.join(MYSQL_DIR, 'bin', 'mysql.exe'), ['--login-path=mmo_root', '--default-character-set=utf8mb4', '-N', '-B'],
    { input: freshDbSql(fs.readFileSync(path.join(root, SCHEMA_REL), 'utf8')), encoding: 'utf8', windowsHide: true });
  if (r.status !== 0) throw new Error(`공정 전용 DB ${PERF_DB} 를 못 만듦 — ${r.error ? r.error.message : (r.stderr || '').trim().slice(-300)}`);
  const m = /^characters\t(\d+)$/m.exec(r.stdout.replace(/\r/g, ''));
  if (!m || m[1] !== '0') throw new Error(`공정 전용 DB ${PERF_DB} 가 비지 않음 — 캐릭터 ${m ? m[1] : '못 읽음'}줄`);
  return { db: PERF_DB, characters: 0, ms: Date.now() - t0 };
}

// ── Prometheus 질의 — 한 값(벡터 하나 · 스칼라). 결과가 비면 null(0 으로 읽지 않는다)
function promQuery(port, expr, atSec) {
  const q = `/api/v1/query?query=${encodeURIComponent(expr)}&time=${atSec}`;
  return new Promise(res => {
    const req = http.get({ host: '127.0.0.1', port, path: q, timeout: 10000 }, r => {
      let b = '';
      r.on('data', d => { b += d; });
      r.on('end', () => {
        try {
          const j = JSON.parse(b);
          if (j.status !== 'success') return res({ value: null, why: j.error || j.status });
          const d = j.data || {};
          const v = d.resultType === 'scalar' ? d.result[1] : d.resultType === 'vector' && d.result.length ? d.result[0].value[1] : null;
          const n = v === null ? null : Number(v);
          res({ value: Number.isFinite(n) ? n : null, why: v === null ? '결과 없음' : Number.isFinite(n) ? null : `숫자가 아님: ${v}` });
        } catch (e) { res({ value: null, why: `응답을 못 읽음 — ${e.message}` }); }
      });
    });
    req.on('timeout', () => req.destroy(new Error('10초 안에 답 없음')));
    req.on('error', e => res({ value: null, why: e.message }));
  });
}
function queries(root) {
  const list = JSON.parse(fs.readFileSync(path.join(root, 'Monitoring', 'queries.json'), 'utf8'));
  return Object.fromEntries(list.map(q => [q.name, q.promql]));
}

const sleep = ms => new Promise(r => setTimeout(r, ms));
async function until(fn, ms, step = 500) { const t = Date.now() + ms; for (;;) { const v = await fn(); if (v) return v; if (Date.now() > t) return null; await sleep(step); } }

function create(ctx = {}) {
  const root = ctx.root || repoRoot();
  const runRoot = ctx.runRoot || path.join(runsDir(root), 'adapter-check-mmo');
  const workDir = root;
  const bin = path.join(root, 'Run', 'bin');
  const prom = path.join(root, PROM_REL);
  const children = new Set();
  const iniSha0 = () => Object.fromEntries(fs.readdirSync(bin).filter(n => /\.ini$/i.test(n) && n !== READY.SECRET.split('/').pop()).map(n => [n, fileSha(path.join(bin, n))]));
  const repoIni0 = fs.existsSync(bin) ? iniSha0() : {};

  // 띄우기 — logs = [표준 출력 파일, 표준 오류 파일]. 파일 손잡이는 자식에게 넘긴 뒤 바로 닫는다(판마다 쌓이지 않게)
  function spawnRole(role, exe, args, opt, logs) {
    const real = FAKE ? process.execPath : exe;
    const argv = FAKE ? [FAKE, role, ...args] : args;
    const fds = logs ? logs.map(f => fs.openSync(f, 'w')) : null;
    let child;
    try { child = cp.spawn(real, argv, Object.assign({ windowsHide: true }, opt, fds ? { stdio: ['ignore', fds[0], fds[1]] } : {})); }
    finally { if (fds) fds.forEach(fd => fs.closeSync(fd)); }
    children.add(child);
    child.on('exit', () => children.delete(child));
    return child;
  }
  function stop() {
    let n = 0;
    for (const c of children) { if (c.exitCode === null && c.signalCode === null) { try { c.kill(); n++; } catch { /* 이미 끝남 */ } } }
    return n;
  }
  // 같은 이름 프로세스가 떠 있나 — 남이 띄운 서버 · 더미와 CPU 를 나눠 재면 값이 틀린다. 죽이지 않고 띄우기 전에 멈춘다(약속 4)
  function sameNameRunning() {
    const out = [];
    for (const name of [EXE, DUMMY]) {
      const r = cp.spawnSync('tasklist', ['/FI', `IMAGENAME eq ${name}`, '/FO', 'CSV', '/NH'], { encoding: 'utf8', windowsHide: true });
      for (const l of (r.stdout || '').split(/\r?\n/)) { const m = new RegExp(`^"${name.replace('.', '\\.')}","(\\d+)"`, 'i').exec(l); if (m) out.push(`${name} pid ${m[1]}`); }
    }
    return out;
  }

  // 실행 묶음 — 리포 build-vs 에서 Release 존 서버를 짓고(부하 더미는 CMake 밖 솔루션 — run-bot-tests.js:196 과 같은 MSBuild), Run/bin 에서 골라 사본을 뜬다
  function build(dir = workDir) {
    if (path.resolve(dir).toLowerCase() !== path.resolve(workDir).toLowerCase()) throw new Error(`작업 폴더는 리포 뿌리 하나다: ${dir}`);
    const miss = READY.ready(root, { build: false });
    if (miss.length) throw new Error('준비 안 됨 — ' + miss.join(' · '));
    if (!fs.existsSync(path.join(root, 'build-vs', 'CMakeCache.txt'))) { const c = READY.configure(root); if (!c.ok || !c.debug.ok) throw new Error(`build-vs 구성 실패 — ${c.tail}`); }
    const dbg = READY.releaseDebugFormat(root);
    if (!dbg.ok) throw new Error(dbg.why);
    const src = perfHash(root);
    if (!src.ok) throw new Error(`성능 지문을 못 읽음 — ${src.why}`);
    const b = cp.spawnSync('cmake', ['--build', path.join(root, 'build-vs'), '--config', 'Release', '--target', 'MMOServer'], { encoding: 'utf8', maxBuffer: 64 << 20, windowsHide: true });
    if (b.status !== 0) throw new Error(`서버 빌드 실패(끝 코드 ${b.status}) ${(b.stdout + b.stderr).slice(-600)}`);
    const ms = msbuild();
    if (!ms) throw new Error('MSBuild 를 못 찾음(vswhere) — 부하 더미를 못 지음');
    const d = cp.spawnSync(ms, [path.join(root, 'StressTest', '3. MMO_stress', 'MMOStressClient.sln'), '-p:Configuration=Release', '-p:Platform=x64', '-m', '-nologo', '-v:minimal'], { encoding: 'utf8', maxBuffer: 64 << 20, windowsHide: true });
    if (d.status !== 0) throw new Error(`부하 더미 빌드 실패(끝 코드 ${d.status}) ${(d.stdout + d.stderr).slice(-600)}`);
    const bundleDir = path.join(runRoot, 'bundles', src.hash);
    fs.mkdirSync(bundleDir, { recursive: true });
    const names = fs.readdirSync(bin).filter(n => fs.statSync(path.join(bin, n)).isFile() && COPY_PICK(n));
    for (const n of names) fs.copyFileSync(path.join(bin, n), path.join(bundleDir, n));
    const listed = names.filter(BUNDLE_PICK);
    for (const need of [EXE, 'MMOServer.pdb', DUMMY]) if (!listed.includes(need)) throw new Error(`Run/bin 에 ${need} 없음`);
    return writeBundle(bundleDir, listed, { source: src.hash, built_from: root, debug_format: dbg.value });
  }
  function msbuild() {
    const vswhere = 'C:/Program Files (x86)/Microsoft Visual Studio/Installer/vswhere.exe';
    if (!fs.existsSync(vswhere)) return null;
    const r = cp.spawnSync(vswhere, ['-latest', '-requires', 'Microsoft.Component.MSBuild', '-find', 'MSBuild\\**\\Bin\\MSBuild.exe'], { encoding: 'utf8', windowsHide: true });
    const p = (r.stdout || '').trim().split(/\r?\n/)[0];
    return p && fs.existsSync(p) ? p : null;
  }

  // 설정 사본 쓰기 · 다시 읽기 — { requested, applied, lines }(명령만 찍어 보기 · 판 기록이 같이 쓴다)
  function writeCopies(bundleDir, ports, load = null, scene = null) {
    const plan = iniPlan(ports, load, scene);
    const requested = {}, applied = {};
    const files = [...new Set(plan.map(p => p[0]))];
    for (const f of files) {
      let t = readLatin1(path.join(bundleDir, f));
      for (const [ff, s, k, v] of plan) if (ff === f) { t = setIni(t, s, k, String(v)); requested[keyOf(f, s, k)] = String(v); }
      writeLatin1(path.join(bundleDir, f), t);
    }
    for (const [f, s, k] of plan) applied[keyOf(f, s, k)] = getIni(readLatin1(path.join(bundleDir, f)), s, k);
    // 안 바꾸는 값 — 저장 주기 · 부하 크기는 리포 값 그대로인지 같이 적는다(넘긴 것 = 리포 사본의 값)
    for (const [f, s, k] of [[SERVER_INI, 'DB', 'SavePeriodSec'], [STRESS_INI, 'Connection', 'ClientCount'], [STRESS_INI, 'Connection', 'ClientsPerThread']]) {
      if (load !== null && k === 'ClientCount') continue;   // 한계 찾기 판 — 넣은 값으로 위에서 이미 적음
      requested[keyOf(f, s, k)] = getIni(readLatin1(path.join(bin, f)), s, k);
      applied[keyOf(f, s, k)] = getIni(readLatin1(path.join(bundleDir, f)), s, k);
    }
    return { requested, applied };
  }
  function promConfig(dir, ports) {
    const yml = [
      'global:', '  scrape_interval: 5s', '  evaluation_interval: 15s', '',   // Monitoring/config/prometheus/prometheus.yml 과 같은 간격
      'scrape_configs:',
      '  - job_name: mmo_server', '    static_configs:', `      - targets: ["127.0.0.1:${ports.zoneMon}"]`,
      '  - job_name: stress_client', '    static_configs:', `      - targets: ["127.0.0.1:${ports.dummyMon}"]`, '',
    ].join('\n');
    const f = path.join(dir, 'prometheus.yml');
    fs.writeFileSync(f, yml);
    return f;
  }
  // 명령줄 셋 — 서버 · 더미 · Prometheus(--print 가 찍고 run 이 띄운다)
  function commands(bundle, runDir, ports) {
    const out = path.join(runDir, 'out');
    return {
      server: [path.join(bundle.dir, EXE), '--config', SERVER_INI, '--log-dir', path.join(out, 'logs')],
      dummy: [path.join(bundle.dir, DUMMY)],
      prom: [prom, `--config.file=${path.join(out, 'prom', 'prometheus.yml')}`, `--storage.tsdb.path=${path.join(out, 'prom', 'data')}`, `--web.listen-address=127.0.0.1:${ports.prom}`],
    };
  }

  async function run(bundle, scene, runDir, perRun) {
    const busy = sameNameRunning();
    if (busy.length && !FAKE) throw new Error(`같은 이름 프로세스가 이미 떠 있음 — ${busy.join(' · ')} (죽이지 않음)`);
    const out = path.join(runDir, 'out');
    fs.mkdirSync(path.join(out, 'prom'), { recursive: true });
    fs.mkdirSync(path.join(out, 'logs'), { recursive: true });
    const load = loadOf(perRun);
    const ports = await pickPorts();
    const cfgs = writeCopies(bundle.dir, ports, load, scene);
    const bad = Object.keys(cfgs.requested).filter(k => cfgs.requested[k] !== cfgs.applied[k]);
    if (bad.length) throw new Error(`설정 사본을 다시 읽으니 넣은 값이 아님 — ${bad.join(' · ')}`);
    promConfig(path.join(out, 'prom'), ports);
    const cmd = commands(bundle, runDir, ports);
    const requested = Object.assign({ scene: scene.name }, cfgs.requested);
    const check = { ports, copies: { ok: true }, port: null, db: null, fresh_db: FAKE ? null : freshDb(root) };   // 서버를 띄우기 전 — 판마다 같은 DB 로 시작한다
    const logs = n => [path.join(out, `${n}.txt`), path.join(out, `${n}-err.txt`)];
    spawnRole('prom', cmd.prom[0], cmd.prom.slice(1), {}, logs('prom'));
    const sv = spawnRole('server', cmd.server[0], cmd.server.slice(1).concat(FAKE ? ['--port', String(ports.zone), '--mon', String(ports.zoneMon)] : []), { cwd: out }, logs('server'));
    let dm = null, settled = false, resolveDone;
    const done = new Promise(r => { resolveDone = r; });
    const finish = res => { if (settled) return; settled = true; stop(); fs.writeFileSync(path.join(out, 'checks.json'), JSON.stringify(check, null, 2) + '\n'); resolveDone(res); };
    sv.on('exit', (code, signal) => finish({ code: code === null ? -1 : code || -1, signal, why: '서버가 먼저 끝남' }));
    sv.on('error', e => finish({ code: -1, signal: null, error: e.message }));

    // 적용 확인 ② · ③ — 존 포트가 띄운 pid 로 열렸나 · 그 pid 의 DB 접속이 시험 DB 인가
    const listen = await until(() => { const p = listenerPid(ports.zone); return p === sv.pid ? p : null; }, 30000);   // 30초 = Run/3. MMO_stress.bat:100 의 기다림
    check.port = { port: ports.zone, pid: sv.pid, ok: !!listen, seen: listenerPid(ports.zone) };
    if (!listen) { finish({ code: -1, signal: null }); throw new Error(`존 포트 ${ports.zone} 이 띄운 pid ${sv.pid} 로 30초 안에 안 열림`); }
    if (FAKE) check.db = { ok: true, checked: false, why: '가짜 판(PERF_MMO_FAKE) — MySQL 접속 목록을 안 봄' };
    else {
      check.db = await until(() => { const d = dbOfPid(sv.pid); return d.ok || d.matched ? d : null; }, 15000) || dbOfPid(sv.pid);
      if (!check.db.ok) { finish({ code: -1, signal: null }); throw new Error(`시험 DB 확인 실패 — ${check.db.why}`); }
    }
    dm = spawnRole('dummy', cmd.dummy[0], FAKE ? ['--port', String(ports.zone), '--mon', String(ports.dummyMon)] : [], { cwd: out }, logs('dummy'));
    dm.on('exit', code => { if (!settled) check.dummy_exit = code; });
    const startedAt = Date.now();
    // 판 길이 — 준비 + 측정 구간(장시간 판이면 longrun.length 분). 가짜 판은 PERF_MMO_FAKE_SEC 초(기본 3 — 질의 창은 장면 값 그대로 넘긴다)
    const lengthSec = FAKE ? Number(process.env.PERF_MMO_FAKE_SEC || 3) : perRun && perRun.long ? LONG_MIN * 60 : scene.warmup + scene.window;
    setTimeout(async () => {
      if (settled) return;
      const at = Math.floor(Date.now() / 1000);
      const m = await collect(ports.prom, at, scene.window);
      fs.writeFileSync(path.join(out, 'metrics.json'), JSON.stringify(Object.assign({ at, window_sec: scene.window, ran_sec: (Date.now() - startedAt) / 1000, requested, applied: cfgs.applied }, m), null, 2) + '\n');
      finish({ code: 0, signal: null });
    }, lengthSec * 1000);
    return { pid: sv.pid, command: cmd.server, requested, done, ports };
  }

  // 지표 모으기 — 측정 구간이 끝난 시각에 queries.json 식과 EXTRA 를 묻는다
  async function collect(promPort, at, windowSec) {
    const qs = queries(root);
    const W = `${windowSec}s`;
    const names = [Q.primary, Q.secondary, ...Q.control, Q.throughput, ...Q.loss, ...Q.latency, ...Q.phases];
    const values = {}, why = {};
    for (const n of names) {
      if (!qs[n]) { values[n] = null; why[n] = 'queries.json 에 없음'; continue; }
      const r = await promQuery(promPort, qs[n].split('$W').join(W), at);
      values[n] = r.value; if (r.why) why[n] = r.why;
    }
    for (const [n, e] of Object.entries(EXTRA)) { const r = await promQuery(promPort, e.split('$W').join(W), at); values[n] = r.value; if (r.why) why[n] = r.why; }
    return { values, why };
  }

  // 판 보고 — out/metrics.json. 없거나 깨졌으면 「못 읽음」. 판정 · 보조 지표가 비면 못 읽음(0 으로 읽지 않는다)
  function report(runDir) {
    const f = path.join(runDir, 'out', 'metrics.json');
    if (!fs.existsSync(f)) return { unreadable: `지표 파일 없음: ${f}` };
    let m;
    try { m = JSON.parse(fs.readFileSync(f, 'utf8')); } catch (e) { return { unreadable: `지표 파일이 깨짐: ${f} — ${e.message}` }; }
    const v = m.values || {};
    const miss = [Q.primary, Q.secondary, 'ticks'].filter(n => !Number.isFinite(v[n]));
    if (miss.length) return { unreadable: `지표를 못 읽음 — ${miss.map(n => `${n}(${(m.why || {})[n] || '값 없음'})`).join(' · ')}` };
    const lim = config().mmoZone;
    const ticks = v.ticks, minTicks = Math.floor(m.window_sec * 1000 / lim.tickMs * lim.minTickRatio);
    const over40 = Number.isFinite(v.upTo40) ? ticks - v.upTo40 : null, over200 = Number.isFinite(v.upTo200) ? ticks - v.upTo200 : null;
    const lossVals = [...Q.loss, 'dropped'].map(n => [n, v[n]]);
    const lat = Object.fromEntries(Q.latency.map(n => [n, v[n]]));
    const latLimits = lim.latencyMaxMs || {};
    const latOver = Q.latency.filter(n => Number.isFinite(latLimits[n]) && !(Number.isFinite(v[n]) && v[n] <= latLimits[n]));
    const phases = Q.phases.filter(n => Number.isFinite(v[n])).map(n => ({ name: n.replace(/_ms_per_tick$/, ''), ms: v[n] }));
    return {
      primary: v[Q.primary],
      secondary: v[Q.secondary],
      control: Object.fromEntries(Q.control.map(n => [n, v[n]])),
      required: {
        throughput: { value: v[Q.throughput], limit: '> 0', ok: Number.isFinite(v[Q.throughput]) && v[Q.throughput] > 0, metric: Q.throughput },
        ticks: { value: ticks, limit: minTicks, ok: ticks >= minTicks, unit: '창 안 틱 수', why_limit: `${m.window_sec}초 ÷ ${lim.tickMs}ms × ${lim.minTickRatio}` },
        loss: { value: lossVals.reduce((a, [, x]) => a + (Number.isFinite(x) ? x : 0), 0), limit: 0, ok: lossVals.every(([, x]) => x === 0), parts: Object.fromEntries(lossVals) },
        latency: {
          value: { over40, over200, ...lat }, limit: { over40: Math.floor(ticks * lim.over40ShareMax), over200: 0, ...latLimits },
          ok: over40 !== null && over200 !== null && over40 <= ticks * lim.over40ShareMax && over200 <= 0 && latOver.length === 0,
          note: Object.keys(latLimits).length ? null : '꼬리 지연 셋은 기록만 — 한계는 흔들림 표본의 최댓값으로 정한다(가정 · mmoZone.latencyMaxMs)',
        },
      },
      passed: { ticks, server_recv_packets: v.recv },
      applied: Object.assign({ scene: (m.requested || {}).scene }, m.applied),
      phases,
      raw: f,
    };
  }

  // 결과 같음(invariants — 플랜 5절 표: 녹음이 없는 대상 = 이번 MMO_Zone) — 기능 시험(봇 테스트 주요 · run-bot-tests.js --only critical)의 통과를 불변 조건으로 낸다
  //   기능 시험은 넘긴 묶음이 아니라 Run/bin 의 실행 파일로 돈다(Sandbox.h:130-138) — 그래서 Run/bin 의 서버 실행 파일이 그 묶음의 것과 같을 때만 돌리고,
  //   아니면 「못 뜸」(무엇을 시험했는지가 섞인다 — 플랜 5절 끝). --no-build 로 부른다(다시 지으면 같은 소스라도 실행 파일 지문이 바뀐다 — run-bot-tests.js:21-22)
  //   잠금 — 공정이 쥐고 있으면 넘기고(lib/lock.js handOver — 봇 테스트가 스스로 잡는다) 끝나면 다시 잡는다
  async function capture(bundle, scene, dir) {
    const out = dir || path.join(runRoot, 'captures', `${scene.name || scene}-${Date.now()}`);
    fs.mkdirSync(out, { recursive: true });
    const exe = path.join(bin, EXE);
    const sha = fs.existsSync(exe) ? fileSha(exe) : null;
    const base = { exe_sha256: sha, file: path.join(out, 'bots.txt'), not_seen: ['패킷 내용 · 순서 · 수(녹음 장치가 없음)', '봇 테스트 주요 묶음이 안 보는 모든 것'] };
    if (!sha || sha !== bundle.files[EXE]) return Object.assign(base, { ok: false, why: `Run/bin 의 ${EXE} 가 넘긴 묶음의 것이 아님 — 기능 시험이 다른 실행 파일로 돈다` });
    const args = [path.join(root, 'Tests', 'BotTest', 'run-bot-tests.js'), '--only', 'critical', '--no-build'];
    const runChild = () => new Promise(res => {
      const c = spawnRole('bots', process.execPath, args, { cwd: root }, [path.join(out, 'bots.txt'), path.join(out, 'bots-err.txt')]);
      c.on('exit', code => res(code === null ? -1 : code));
      c.on('error', () => res(-1));
    });
    const r = lock.holds() ? await lock.handOver(runChild, { what: 'perf capture' }) : { ok: true, code: await runChild() };
    if (!r.ok) return Object.assign(base, { ok: false, exit: r.code, why: r.why });
    if (r.code === 6) return Object.assign(base, { ok: false, exit: 6, why: '판을 못 얻음 — 다른 봇 테스트가 도는 중' });
    return Object.assign(base, { ok: true, exit: r.code, checks: { bot_critical: r.code === 0 } });
  }

  return {
    name: 'mmo-zone',
    workDir,
    allow: ['MMOServer/'],
    deny: ['ServerCore/', 'LockFree/', 'Tests/', 'Run/', 'Tools/', 'CMakeLists.txt'],   // ServerCore · LockFree = 서브모듈(코어 저장소 일) · Tests = 봇 시험 · Run = 런타임 설정
    build,
    scenes: SCENES,
    run,
    stop,
    report,
    metrics: {
      primary: { name: Q.primary, better: 'lower' },
      secondary: { name: Q.secondary, better: 'lower' },
      control: Q.control,
      pick: () => Q.primary,
    },
    capture,
    sameMode: 'invariants',
    minKinds: null,
    invariants: [{ name: 'bot_critical' }],
    // 표본 — 존 서버의 게임 스레드. 스레드 이름이 없어(SetThreadDescription 을 안 부름) 스택에 그 함수가 든 스레드로 고른다
    sampleTarget: h => ({ pid: h.pid, thread: { func: 'CGameServer::GameLoopThread' }, module: 'MMOServer' }),
    selfClock: rep => {
      if (!rep || !Array.isArray(rep.phases) || !rep.phases.length) return null;
      const total = rep.phases.reduce((a, p) => a + p.ms, 0);
      return { unit: 'ms/틱', shares: Object.fromEntries(rep.phases.map(p => [p.name, total > 0 ? +(p.ms / total).toFixed(4) : 0])), functions: null };
    },
    gateProfile: { mode: 'enforce', cooldown: true },   // 실서버 — 유휴 CPU · 가동 시간 · 잔열을 지킨다(플랜 4.1)
    threadedPaths: ['MMOServer/'],
    tsan: null,   // 서버 전체 TSAN 판은 아직 없다 — 동시성 관문은 「미검증」
    // 장시간 판 — 메모리 표본을 내는 길이 아직 없다(서버 지표에 프로세스 메모리가 없음 — 미결). 빈 표본이면 장시간 판 판정이 「못 읽음」으로 멈춘다
    longrun: { scene: 'town', length: LONG_MIN, memory: () => [] },
    restore: () => {
      const killed = stop();
      const now = fs.existsSync(bin) ? iniSha0() : {};
      const changed = Object.keys(repoIni0).filter(n => now[n] !== repoIni0[n]).map(n => path.join(bin, n));
      return { ok: changed.length === 0, killed, changed };
    },
    fixRules: [
      'MMOServer/ 아래 파일만 고친다 — ServerCore/ · LockFree/ 는 서브모듈(코어 저장소 일)이라 금지',
      '패킷 내용 · 순서 · 게임 규칙을 바꾸지 않는다 — 결과가 달라지면 봇 시험이 깨진다',
      '후보 하나만 고치고 구조를 키우지 않는다',
      '한글 주석이 든 .cpp/.h 는 UTF-8 BOM 을 지킨다(MSVC)',
    ],
    ready: bundle => {
      if (!bundle) {
        const miss = READY.ready(root, { build: false });
        if (!fs.existsSync(prom)) miss.push(`${PROM_REL} 없음 — mmo-zone-ready.js --fill`);
        if (!fs.existsSync(path.join(root, 'Monitoring', 'queries.json'))) miss.push('Monitoring/queries.json 없음');
        return miss;
      }
      const miss = [];
      for (const f of [EXE, 'MMOServer.pdb', DUMMY, SERVER_INI, STRESS_INI, 'DbPassword.local.ini']) if (!fs.existsSync(path.join(bundle.dir, f))) miss.push(`실행 묶음에 ${f} 없음`);
      if (!FAKE && !fs.existsSync(prom)) miss.push(`${PROM_REL} 없음`);
      return miss;
    },
    // 시험 · 명령만 찍어 보기 — 몸통은 안 부른다
    _internal: { writeCopies, commands, pickPorts, setIni, getIni, iniPlan, dbOfPid, listenerPid, collect, repoIni0 },
    // 한계 찾기(lib/limit.js)가 보는 것 — 판 인자 load 를 무엇으로 읽나 · 지금 리포 값
    load: { unit: '더미 수(MMOStressConfig.ini ClientCount)', current: () => Number(getIni(readLatin1(path.join(bin, STRESS_INI)), 'Connection', 'ClientCount')),
      // 한계가 묶인 장면 조건(lib/loadref.js) — dir = 그 판이 쓸 묶음(표 · 설정 사본), 없으면 지금 Run/bin
      basis: (scene, dir = bin) => sceneBasis(dir, scene) },
  };
}

// ── 명령줄 — 몸통 없이 연결부만 본다
//   --print          명령만 찍어 보기: Run/bin 을 묶음 사본으로 뜨고(빌드 안 함) 설정 사본에 판 값을 넣어 명령줄 셋 · 사본 값을 찍는다. 아무것도 안 띄운다
//   --launch-check   설정 사본으로 존 서버 하나만 띄워 적용 확인 셋(사본 다시 읽기 · 포트의 pid · MySQL 접속의 DB)을 보고 끈다(더미 · Prometheus 없음)
//   둘 다 리포 Run/bin/*.ini 의 sha256 을 앞뒤로 찍어 같은지 본다. 끝 코드 0 = 다 참 · 2 = 하나라도 거짓
//   [--scene <장면>] = 그 장면의 더미 설정까지 사본에 넣어 본다(안 주면 첫 장면)
async function cli(argv) {
  const root = repoRoot();
  const a = create({ root, runRoot: path.join(runsDir(root), 'adapter-check-mmo') });
  const bin = path.join(root, 'Run', 'bin');
  const before = a._internal.repoIni0;
  const dir = path.join(runsDir(root), 'adapter-check-mmo', argv.includes('--print') ? 'print' : 'launch-check');
  fs.mkdirSync(dir, { recursive: true });
  // 사본 — 찍어 보기는 아무것도 안 띄우므로 암호 파일을 안 옮긴다(띄우기 확인만 서버가 읽을 사본을 둔다)
  const secret = READY.SECRET.split('/').pop();
  for (const n of fs.readdirSync(bin).filter(n => fs.statSync(path.join(bin, n)).isFile() && COPY_PICK(n) && (argv.includes('--launch-check') || n !== secret))) fs.copyFileSync(path.join(bin, n), path.join(dir, n));
  const bundle = { dir, files: {}, hash: 'print' };
  const ports = await a._internal.pickPorts();
  const si = argv.indexOf('--scene');
  const scene = si >= 0 ? SCENES.find(s => s.name === argv[si + 1]) : SCENES[0];
  if (!scene) { console.log(`모르는 장면 — ${argv[si + 1]} · 장면: ${SCENES.map(s => s.name).join(', ')}`); return 2; }
  console.log(`장면 ${scene.name}`);
  const cfgs = a._internal.writeCopies(dir, ports, null, scene);
  const cmds = a._internal.commands(bundle, path.join(dir, 'run'), ports);
  const lines = [];
  let ok = true;
  console.log(`포트 — 존 ${ports.zone} · 존 감시 ${ports.zoneMon} · 더미 감시 ${ports.dummyMon} · Prometheus ${ports.prom}`);
  for (const [role, c] of Object.entries(cmds)) console.log(`명령 ${role}: ${c.map(x => (/\s/.test(x) ? `"${x}"` : x)).join(' ')}`);
  for (const k of Object.keys(cfgs.requested)) { const same = cfgs.requested[k] === cfgs.applied[k]; ok = ok && same; console.log(`  사본 ${k} = ${cfgs.applied[k]}${same ? '' : `  ← 넣은 값 ${cfgs.requested[k]} 과 다름`}`); }
  if (argv.includes('--launch-check')) {
    const held = lock.hold('perf mmo-zone launch-check');
    if (held) { fs.rmSync(path.join(dir, secret), { force: true }); console.log(`봇 실행 잠금을 남이 쥠 — pid ${held.pid} · ${held.what}`); return 2; }
    try {
      fs.mkdirSync(path.join(dir, 'run', 'out', 'logs'), { recursive: true });
      const fresh = freshDb(root);
      console.log(`공정 전용 DB ${fresh.db} 를 새로 만듦 — 캐릭터 ${fresh.characters}줄 · ${fresh.ms}ms`);
      const sv = cp.spawn(cmds.server[0], cmds.server.slice(1), { cwd: path.join(dir, 'run', 'out'), stdio: 'ignore', windowsHide: true });
      const pidOk = await until(() => (listenerPid(ports.zone) === sv.pid ? true : null), 30000);
      console.log(`확인 ② 포트 ${ports.zone} 을 띄운 pid ${sv.pid} 가 들음 — ${pidOk ? '참' : `거짓(듣는 pid ${listenerPid(ports.zone)})`}`);
      const db = pidOk ? (await until(() => { const d = a._internal.dbOfPid(sv.pid); return d.ok || d.matched ? d : null; }, 15000) || a._internal.dbOfPid(sv.pid)) : { ok: false, why: '포트 확인 실패로 안 봄' };
      console.log(`확인 ③ MySQL 접속 목록 — pid ${sv.pid} 의 접속 ${db.conns || 0}개 · 목록에서 찾은 ${db.matched || 0}개 · DB ${(db.dbs || []).join(' · ') || '없음'} — ${db.ok ? '참' : `거짓(${db.why})`}`);
      try { sv.kill(); } catch { /* 끝남 */ }
      await until(() => (sv.exitCode !== null || sv.signalCode !== null ? true : null), 10000, 200);
      ok = ok && !!pidOk && db.ok;
    } finally { lock.release(); fs.rmSync(path.join(dir, secret), { force: true }); }   // 서버가 읽을 사본 암호 파일은 확인 뒤 바로 지운다
  }
  console.log(`확인 ① 사본을 다시 읽은 값이 넣은 값 — ${Object.keys(cfgs.requested).every(k => cfgs.requested[k] === cfgs.applied[k]) ? '참' : '거짓'}`);
  const after = Object.fromEntries(Object.keys(before).map(n => [n, fileSha(path.join(bin, n))]));
  const same = Object.keys(before).length > 0 && Object.keys(before).every(n => before[n] === after[n]);
  for (const n of Object.keys(before)) console.log(`  리포 Run/bin/${n} sha256 앞 ${before[n].slice(0, 16)} · 뒤 ${after[n].slice(0, 16)}`);
  console.log(`== mmo_zone_${argv.includes('--launch-check') ? 'launch_check' : 'print'} ${ok && same ? '참' : '거짓'} · 리포 ini ${Object.keys(before).length}개 sha256 앞뒤 ${same ? '같음' : '다름'}`);
  return ok && same ? 0 : 2;
}

if (require.main === module) cli(process.argv.slice(2)).then(c => { process.exitCode = c; }, e => { console.error(e); process.exitCode = 2; });
module.exports = { create, SCENES, setIni, getIni, iniPlan, loadOf, freshDbSql, PERF_DB };
