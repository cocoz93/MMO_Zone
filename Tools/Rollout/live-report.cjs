'use strict';
// node Tools/Rollout/live-report.cjs <독립 시험 폴더> <검사 로그 폴더> <새 출력 폴더>
const fs=require('node:fs'),path=require('node:path'),assert=require('node:assert/strict');
const {execFileSync}=require('node:child_process');
const {html}=require('./live.cjs');
const [root,logs,out,...flags]=process.argv.slice(2);
assert(root && logs && out && flags.every(f=>['--hardening','--preview'].includes(f)));
const full=!flags.includes('--preview'),hardened=flags.includes('--hardening');
const text=f=>fs.readFileSync(f,'utf8');
const read=f=>JSON.parse(text(f));
const ids={},combat=[],volume=[];
let hashes;
function proof(name,folder=root,log=text(path.join(folder,name+'.log'))){
    const id=log.match(/^run (\d+)\s*$/m)?.[1],pair=log.match(/^hash ([a-f0-9]{64} [a-f0-9]{64})\s*$/m)?.[1];
    assert(id && pair && log.match(/^PASS (\d+)\s*$/m)?.[1]===id && !/^FAILED/m.test(log),name);
    hashes??=pair;
    assert.equal(pair,hashes,name);
    ids[name]=id;
    const file=f=>path.join(root,'run-'+id,f);
    return {file,id,log,record:f=>read(file(f+'.json'))};
}
function percentile(data){
    assert(data.length && data.every(v=>Number.isFinite(v)&&v>=0));
    return Math.ceil([...data].sort((a,b)=>a-b)[Math.ceil(data.length*.99)-1]);
}
for(const mode of ['load','adaptive']){
    const p=proof(mode),raw=p.record('raw');
    for(const dest of ['z2','z1']){
        const moves=raw.filter(x=>x.mode==='move '+dest);
        const rows=p.record('receipts-'+dest),who=new Set(moves.map(x=>String(x.id)));
        assert(who.size>1 && moves.length===who.size && rows.length===who.size &&
            new Set(rows.map(x=>x.char_id)).size===who.size && rows.every(x=>x.stage===3 && who.has(String(x.char_id))));
        const elapsed=Number(p.log.match(new RegExp('wave duration ms '+dest+' (\\d+)'))?.[1]);
        assert(elapsed>0 && p.log.includes('verified releases '+dest+' '+rows.length));
        volume.push({mode,dest,n:rows.length,elapsed,freeze:percentile(moves.map(x=>x.ms)),
            save:percentile(rows.map(x=>Number(x.reserve_to_receipt_ms)))});
    }
}
assert(volume.every(x=>x.n===volume[0].n));
for(const n of [32,128])for(const mode of ['control','fixed','paced','pressure']){
    const p=proof('combat'+n+'-'+mode,logs);
    const x=p.record('combat'),s=x.summary;
    assert(s.run===+p.id && s.mode===mode && s.n===n && s.attacking===n && s.hits>=n && s.ticks>0);
    if(mode!=='control'){
        assert(x.latencies.length===n && s.freezeP99===percentile(x.latencies));
        assert(x.saves.length===n && s.handoffP99===percentile(x.saves));
    }
    if(mode==='pressure')assert(x.trace.some(v=>['save','pending'].includes(v.reason)) && x.trace.some(v=>v.reason==='arrival'));
    combat.push(s);
}
const first=proof('fleet'),expansion=proof('expand'),room=proof('webnext'),loops=proof('repeat');
assert(room.log.includes('verified webnext party arrival then a single request'));
const repeat=loops.record('repeat');
assert(repeat.length>=6 && repeat.every((v,i)=>v.round===i+1 && v.saved===v.owners*v.round &&
    v.processes.length===5 && v.sessions.every(s=>s.slice(2).every(x=>x===0))));
assert(loops.log.includes('verified missing measurements and recovery'));
const states={'첫 묶음 완료':first.record('canary'),'장애 격리':first.record('isolated'),
    '전체 긴급점검':first.record('halted'),'별도 시험 · 두 묶음 완료':expansion.record('expanded')};
assert(states['장애 격리'].groups[0].row.phase===6 && states['전체 긴급점검'].halted &&
    states['별도 시험 · 두 묶음 완료'].groups.every(g=>g.row.phase===5&&!g.audit.problems.length));
let hardening=null,drill;
if(hardened){
    const raw=text(path.join(logs,'rehearsal.log'));
    const folder=raw.match(/^restore .*[\\/](restore-\d+)\s*$/m)?.[1];
    const parts=raw.split(/(?=^run \d+\s*$)/m);
    assert(folder && parts.length===4 && !/^FAILED/m.test(raw),'복원 시험 세 단계 필요');
    const from=proof('frozen',logs,parts[1]),to=proof('reopened',logs,parts[2]);
    drill=proof('live-outage',logs,parts[3]);
    const record=name=>read(path.join(root,folder,name+'.json'));
    const restored=record('restore');
    assert(from.log.includes('verified 5 persistent holds') && to.log.includes('verified reentry') &&
        drill.log.includes('7 holds') && drill.log.includes('command refused'));
    assert(restored.run===+from.id && restored.restoredAs===+to.id && restored.entered===4 &&
        restored.receipts===4 && restored.oldPhase===4 && restored.blocked.length===8 && new Set(restored.blocked).size===8);
    assert.equal(require('./reconcile.cjs').compare(record('before'),record('restored')).status,'review');
    const forward=proof('forward'),party=proof('partycap');
    assert(forward.log.includes('verified remaining V1 lock blocks V3') &&
        forward.log.includes('6 receipts and same lobby processes') && forward.log.includes('verified live potion 1200 1425 1'));
    assert(party.log.includes('both expired tickets, blocked outsiders and 4/4 seats'));
    const blocked=['money','stock','reward'];
    for(const k of blocked)assert(proof(k).log.includes('verified mismatch '+k+' no destination save or admission'));
    const retry=read(path.join(logs,'retry.json'));
    assert(retry.clients===1024 && retry.bins.length===10 && retry.bins.reduce((a,b)=>a+b,0)===retry.clients &&
        retry.bins.every(n=>n>0 && n<205) && retry.deadline===180000);
    const burst=proof('burst'),batch=burst.record('burst');
    assert(batch.run===+burst.id && batch.count===batch.results.length && batch.saves===batch.count &&
        batch.count>=2 && batch.results.every(v=>Number.isInteger(v.attempts) && v.attempts>0 && v.elapsed>=v.first && v.first>=195));
    assert(burst.log.includes('verified relay restart and concurrent recovery '+batch.count+' '));
    if(batch.paused)assert(burst.log.includes('verified explicit resume after burst'));
    const reconnect={count:batch.count,paused:!!batch.paused,p99:percentile(batch.results.map(v=>v.elapsed)),
        last:Math.max(...batch.results.map(v=>v.elapsed)),retry:batch.results.filter(v=>v.attempts>1).length};
    hardening={restored,retry,blocked,reconnect,forward:forward.record('forward'),party:party.record('partycap')};
    assert(hardening.forward.groups.every(g=>g.row.phase===5 && g.row.target_build===3 && !g.audit.problems.length));
    const a=hardening.party.groups[0],dst=a.nodes.find(n=>n.node===2);
    assert(a.counts.arrived===2 && dst.capacity===4 && dst.sessions===4 && a.blockers.includes('도착지 정원 부족'));
}
if(drill || fs.existsSync(path.join(logs,'live-outage.log'))){
    const test=drill||proof('live-outage',logs),after=test.record('after'),held=test.record('held');
    assert(test.log.includes('verified both groups emergency') && test.log.includes('no auto-transfer'));
    assert(test.record('compare').status==='blocked' && after.fleet===+test.id && held.fleet===+test.id);
    assert(after.groups.length===2 && after.groups.every(g=>g.offline && g.audit.problems.length && !g.moves.length));
    assert(held.halted && held.groups.every(g=>g.row.phase===4));
    assert(held.history.some(x=>x.action==='switch' && x.outcome==='denied'));
    states['공용 DB 복구 직후']=after;
    states['복구 후 점검 유지']=held;
}
const checks=['enter_gate','channel','world_party','character_unit','account_unit','server_common','server_link'].map(k=>{
    const m=text(path.join(logs,'live-'+k+'_test.log')).match(/== \w+ (\d+)\/(\d+)/);
    assert(m && +m[1]>0 && m[1]===m[2]);return +m[1];
});
assert(text(path.join(logs,'live-bots.log')).includes('100% tests passed, 0 tests failed out of 12'));
const duration=full?proof('duration').record('duration'):null;
assert.equal(new Set(Object.values(ids)).size,Object.keys(ids).length);
if(hardening){
    states['3버전 교체 완료']=hardening.forward;
    states['파티 이전 · 정원 도달']=hardening.party;
    delete hardening.forward;
    delete hardening.party;
}
const payload={hashes,ids,combat,volume,repeat,checks,hardening,duration:duration&&duration.completed-duration.deadline};
fs.mkdirSync(out);
execFileSync(process.execPath,[path.join(__dirname,'report.cjs'),root,path.join(out,'base'),'--fixed',...(full?['--duration']:[])],{windowsHide:true});
const count=Number(text(path.join(out,'base','index.html')).match(/시나리오 통과<b>(\d+) \/ /)?.[1]);
assert(count>0);
for(const name of ['offer.png','new-instance.png'])fs.copyFileSync(room.file(name),path.join(out,name));
fs.writeFileSync(path.join(out,'fleet.html'),html(states));
fs.writeFileSync(path.join(out,'measurements.json'),JSON.stringify(payload,null,2));
fs.writeFileSync(path.join(out,'index.html'),text(path.join(__dirname,'live-report.html'))
    .replace('__RESULTS__',()=>JSON.stringify({...payload,count}).replaceAll('<','\\u003c')));
console.log('verified',count,'cases',ids);
