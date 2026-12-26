'use strict';
// 시험 전용 — 연결부 mmo-zone 의 가짜 프로세스(PERF_MMO_FAKE=<이 파일>). 역할마다 하는 일:
//   server  --port P --mon M   P 를 TCP 로 듣고(연결부가 「띄운 pid 로 열렸나」를 netstat 으로 봄) 죽일 때까지 산다. --die-after S(또는 환경 변수 MMO_FAKE_DIE_AFTER)면 S 초 뒤 끝 코드 3
//   dummy   죽일 때까지 산다
//   prom    --web.listen-address=127.0.0.1:Q 로 Prometheus 질의 API(/api/v1/query)를 흉내 — 식 글자로 값을 고른다(MMO_FAKE_VALUES 로 덮어쓰기)
//   bots    끝 코드 MMO_FAKE_BOTS(기본 0)로 바로 끝남
const net = require('net');
const http = require('http');
const [role, ...args] = process.argv.slice(2);
const arg = n => { const i = args.indexOf(n); return i >= 0 ? args[i + 1] : null; };
const keep = () => setInterval(() => {}, 1 << 30);

// 식 → 값. 먼저 맞는 줄이 이긴다(구체적인 것부터)
const BASE = [
  ['thread="gameloop"', 0.42], ['sum(avg_over_time(mmo_thread_cpu_ratio{job="mmo_server"}[', 2.1],
  ['mmo_session_count', 5599], ['mmo_dummy_send_packets_total', 21000], ['mmo_send_packets_total', 480000],
  ['mmo_send_queue_overflow_total', 0], ['mmo_dummy_recv_buffer_overflow_total', 0], ['mmo_dummy_disconnect_from_server_total', 0],
  ['mmo_tick_duration_seconds_bucket{job="mmo_server",le="0.04"}', 7296], ['mmo_tick_duration_seconds_bucket{job="mmo_server",le="0.2"}', 7300],
  ['increase(mmo_tick_duration_seconds_count', 7300], ['mmo_packet_errors_total', 0], ['mmo_recv_packets_total', 6300000],
  ['histogram_quantile(0.99, sum by (le) (rate(mmo_tick_duration', 38.5], ['histogram_quantile(0.99, sum by (le) (rate(mmo_handle', 1.2],
  ['histogram_quantile(0.99, sum by (le) (rate(mmo_dummy_rtt', 9.0],
  ['phase="network_dispatch"', 3.1], ['phase="game_logic"', 9.4], ['phase="broadcast_sync"', 14.2],
];
function valueOf(q) {
  const over = process.env.MMO_FAKE_VALUES ? JSON.parse(process.env.MMO_FAKE_VALUES) : {};
  for (const [k, v] of Object.entries(over)) if (q.includes(k)) return v;
  for (const [k, v] of BASE) if (q.includes(k)) return v;
  return null;
}

if (role === 'server') {
  const s = net.createServer(c => c.destroy());
  s.listen({ port: Number(arg('--port')), host: '0.0.0.0', exclusive: true });
  const dieAfter = arg('--die-after') || process.env.MMO_FAKE_DIE_AFTER;
  if (dieAfter) setTimeout(() => process.exit(3), Number(dieAfter) * 1000);
  keep();
} else if (role === 'dummy') {
  keep();
} else if (role === 'prom') {
  const a = (args.find(x => x.startsWith('--web.listen-address=')) || '').split('=')[1] || '';
  const port = Number(a.split(':').pop());
  http.createServer((req, res) => {
    const u = new URL(req.url, 'http://x');
    const q = u.searchParams.get('query') || '';
    const v = valueOf(q);
    const body = v === null ? { status: 'success', data: { resultType: 'vector', result: [] } }
      : { status: 'success', data: { resultType: 'vector', result: [{ metric: {}, value: [Number(u.searchParams.get('time')), String(v)] }] } };
    res.setHeader('content-type', 'application/json');
    res.end(JSON.stringify(body));
  }).listen(port, '127.0.0.1');
  keep();
} else if (role === 'bots') {
  process.exit(Number(process.env.MMO_FAKE_BOTS || 0));
} else {
  console.error(`모르는 역할: ${role}`);
  process.exit(2);
}
