'use strict';
// 일반 빌드와 장애 주입용 빌드를 구분한다. 유예 실측은 실행본이 다르면 별도로 표시한다.
const fs=require('node:fs'),path=require('node:path'),assert=require('node:assert/strict');
const [base,output,...flags]=process.argv.slice(2);
const fixed=flags.includes('--fixed'),audit=fixed||flags.includes('--audit'),extended=audit||flags.includes('--extended'),timed=flags.includes('--duration');
const before=flags.find(x=>x.startsWith('--before='))?.slice('--before='.length);
assert(!before || (fixed && path.extname(before).toLowerCase()==='.png' && fs.statSync(before).isFile()),'수정 전 화면 파일을 확인하세요.');
assert(flags.every(x=>['--extended','--duration','--audit','--fixed'].includes(x) || (before && x==='--before='+before)),'지원하지 않는 옵션');
if(!base || !output) throw Error('node Tools/Rollout/report.cjs <시험 폴더> <새 결과 폴더>');
const cases={
    switch:'신규 배정 전환·복귀와 입장권 재사용 차단',
    web:'웹 자동 재접속과 실제 이동 저장',
    relay:'도착지 중계기 중단 후 자동 재접속',
    emergency:'저장 권한 불일치로 양쪽 긴급점검',
    boundary:'퇴장 저장 지연과 목적지 중단',
    field:'일반 필드 이전과 보스 참여자 보호',
    room:'파티 던전 시한 종료와 재입장 제한 미적용',
    clear:'클리어 보상과 재입장 제한 유지',
    respawn:'필드 보상 수령과 다음 출현 시각 유지',
    trade:'거래 양쪽 정산·미확정 취소와 저장값 대조',
    load:'접속 중 양방향 이전과 출발지 정상 종료'
};
const faultCases={
    commitlogout:'퇴장 저장 확정 후 응답 유실',
    commitmove:'이전 저장 확정 후 응답 유실',
    savedelay:'이전 저장에 900ms 지연 추가',
    savelost:'이전 저장 연결 유실',
    saveerror:'이전 저장 오류'
};
if(audit){
    Object.assign(cases,{
        earlyinput:'도착 확인 전 게임 입력 차단과 확인 후 소비·저장',
        lostenter:'출발지 입장 중 연결 단절과 입장권 만료',
        losttarget:'목적지 인수 중 연결 단절과 재인수',
        noack:'최초 공지와 재전송에 모두 무응답인 경우',
        webfreeze:'입력 정지 안내 유실 후 웹 자동 복구',
        webquit:'공지 후 직접 캐릭터 선택으로 나가기'
    });
    Object.assign(faultCases,{
        dropfailed:'연결이 끊기고 이전 저장이 실패한 뒤 재시도',
        dropcommit:'연결과 커밋 응답 동시 유실 후 중복 저장 방지',
        emergencysave:'저장 지연 중 긴급점검의 추가 쓰기 차단'
    });
}
if(extended)Object.assign(cases,{
    balance:'금창약 회복량을 바꾼 신버전과 구버전의 왕복',
    durationcheck:'10초 전 알림과 자동 이전 단축 시험',
    webroom:'웹 던전 입장 취소 후 수락과 파티 동반 이전',
    pausedroom:'최초 마감을 넘겨 일시정지한 후 유예 재개',
    lastclear:'마감 직전 처치의 보상과 재입장 제한',
    latehit:'마감 뒤 공격의 처치와 보상 차단',
    mailbox:'16쌍의 창고 입출고와 우편 중복 수령 차단',
    beforeclaim:'인수 직전 목적지 종료 시 전체 점검 유지',
    afterclaim:'인수 직후 목적지 종료 시 전체 점검 유지',
    expired:'만료 입장권 거절과 재발급 경합',
    retryarrival:'도착 응답 전 연결 단절과 재접속',
    lostnotice:'첫 공지 응답 누락 후 재전송',
    lostcomplete:'조작 재개 안내 유실 시 중복 접속 방지',
    webcomplete:'조작 재개 안내 유실 후 웹 자동 복구',
    ...faultCases
});
const fixes={
    holdread:'긴급점검 중 대기하던 편지 읽음 처리 차단',
    holderase:'긴급점검 중 대기하던 편지 삭제 차단',
    holdroster:'긴급점검 중 대기하던 캐릭터 삭제 차단',
    holdaccount:'긴급점검 중 대기하던 최근 로그인 시각 갱신 차단',
    crashstage:'교체 준비 중 가동 존 종료와 재기동 거절',
    crashdone:'교체 완료 후 가동 존 종료와 재기동 거절',
    reauth:'이전 중 재인증과 다른 계정·중복 접속 거절',
    webreload:'웹 새로고침 후 캐릭터 재선택과 도착 확인',
    admit:'신버전 입장권 발급 후 구버전 종료와 입장',
    lockpause:'입장 지연 중 수동 일시정지와 재개',
    lockauto:'입장 지연 중 자동 일시정지와 재개',
    parallelclaim:'서로 다른 캐릭터의 두 존 동시 입장'
};
if(fixed)Object.assign(cases,fixes);
const ids={};
let hashes,faultHash;
function result(name){
    const log=fs.readFileSync(path.join(base,name+'.log'),'utf8');
    const pass=log.match(/^PASS (\d+)\s*$/m), sha=log.match(/^hash ([a-f0-9]{64} [a-f0-9]{64})\s*$/m);
    const run=log.match(/^run (\d+)\s*$/m);
    assert(run && pass && run[1]===pass[1] && sha && !/^FAILED/m.test(log),name+' 시험 결과가 불완전합니다.');
    return {id:pass[1],hashes:sha[1],log};
}
for(const name in cases){
    const current=result(name);
    if(fixed && Object.hasOwn(fixes,name))
        assert(current.log.includes('verified '+name+' '),name+' 재현 기록 누락');
    hashes??=current.hashes;
    assert.equal(current.hashes,hashes,name+' 실행본 불일치');
    if(Object.hasOwn(faultCases,name)){
        const proof=current.log.match(/^fault source ([a-f0-9]{64}) /m);
        assert(proof && current.log.includes('verified '+name+' '),name+' 주입 기록 누락');
        faultHash??=proof[1];assert.equal(faultHash,proof[1]);
        assert(!hashes.includes(faultHash));
    }
    ids[name]=current.id;
}
assert.equal(new Set(Object.values(ids)).size,Object.keys(cases).length);
const file=(key,name)=>path.join(base,'run-'+ids[key],name);
const json=(name,key='load')=>JSON.parse(fs.readFileSync(file(key,name),'utf8'));
const raw=json('raw.json');
const totalCases=Object.keys(ids).length;
let durationHtml='';
if(timed){
    const proof=result('duration');
    ids.duration=proof.id;
    const d=json('duration.json','duration');
    assert.equal(d.run,Number(proof.id));
    assert.equal(d.deadline-d.started,1800000);
    assert(d.samples.length>=29 && d.samples.slice(1).every(x=>x.blocked===2 && x.at<d.deadline));
    assert(d.rows.length===2 && new Set(d.rows.map(r=>r.char_id)).size===2);
    assert(d.rows.every(r=>d.players.includes(String(r.char_id)) && r.stage===3 && +r.started>=d.deadline));
    assert(d.completed>=d.deadline && d.alerts.length===2);
    const reminders=[600000,300000,60000,10000];
    const alerts=d.alerts.map(a=>reminders.map(ms=>{
        const remaining=a.find(n=>Math.abs(ms-n)<2500);
        assert(Number.isFinite(remaining));
        return (remaining/1000).toFixed(2)+'초';
    }));
    durationHtml=`<article><h2>실제 30분 유예 · 2명 도착</h2>
    <p>${proof.hashes===hashes?'같은 실행본':'이전 실행본'}에서 확인한 별도 시험입니다. 전투 사망을 막기 위해 시험 캐릭터의 체력을 50만으로 높였습니다. 두 명 모두 마감 전까지 방에 남았고 마감 ${d.completed-d.deadline} ms 뒤 파티 이전을 확인했습니다. 미완료 보상과 재입장 제한은 생기지 않았습니다.</p>
    <div class="wrap"><table><thead><tr><th>알림 수신 시 남은 시간</th><th>10분 전</th><th>5분 전</th><th>1분 전</th><th>10초 전</th></tr></thead>${alerts.map((a,i)=>tr('파티원 '+(i+1),a)).join('')}</table></div>
    <details><summary>유예 시험 ${proof.id} · 실행본과 기록</summary><a href="duration.json">시간별 원자료</a><br><code>${proof.hashes.split(' ').join('<br>')}</code></details></article>`;
}
const latency=key=>{
    const t=json('input.json',key);
    assert(t.end>t.start);
    return Math.round(t.end-t.start);
};
const rows=mode=>raw.filter(x=>x.mode===mode);
function stats(values){
    const sorted=values.slice().sort((a,b)=>a-b);
    assert(sorted.length && sorted.every(n=>Number.isFinite(n)&&n>0));
    const pct=p=>Math.round(sorted[Math.ceil(p*sorted.length)-1]);
    return [sorted.length,pct(.5),pct(.95),pct(.99),pct(1)];
}
function tr(label,values){return '<tr><th>'+label+'</th>'+values.map(n=>'<td>'+n+'</td>').join('')+'</tr>';}
const n=rows('login').length;
const timing=[],ticks=[],saved=[];
timing.push(tr('평상시 신규 접속',stats(rows('login').map(x=>x.ms))));
const joins=raw.filter(x=>x.mode.startsWith('join '));
assert(joins.length>=12);
timing.push(tr('이전 중 신규 접속',stats(joins.map(x=>x.ms))));
for(const [key,dir] of [['z2','신버전'],['z1','구버전 복귀']]){
    const metrics=json('metrics-'+key+'.json');
    const moves=rows('move '+key);
    for(const mode of ['baseline','notice','move']){
        const samples=rows(mode+' '+key);
        assert.equal(samples.length,n);
        assert.equal(new Set(samples.map(x=>x.id)).size,n);
    }
    assert(rows('join '+key).length>=6);
    const done=metrics.done;
    assert.equal(done.row.id,Number(ids.load));
    assert(!done.blockers.length && metrics.end.mmo_db_save_lost_total===0);
    const arrived=done.moves.filter(m=>m.wave===done.row.announced && m.stage===3);
    assert.equal(arrived.length,n);
    assert(moves.length===n && new Set(moves.map(x=>x.id)).size===n);
    const expected=new Set(arrived.map(m=>String(m.char_id)));
    assert(expected.size===n && moves.every(x=>expected.has(String(x.id))));
    if(extended){
        const receipts=json('receipts-'+key+'.json');
        const unique=new Set(receipts.map(x=>String(x.char_id)));
        assert.equal(receipts.length,n);
        assert.equal(unique.size,n);
        assert(receipts.every(x=>expected.has(String(x.char_id)) && x.owner_seq>0 && x.stage===3));
        saved.push(tr(dir,[n,receipts.length,arrived.length,done.counts.waiting,done.counts.unknown]));
        assert.equal(done.counts.arrived,n);
        assert.equal(done.counts.unknown+done.counts.waiting+done.counts.moving+done.counts.logout,0);
    }
    timing.push(tr(dir+' 대기 중 목록 조회',stats(rows('baseline '+key).map(x=>x.ms))));
    timing.push(tr(dir+' 공지 후 목록 조회',stats(rows('notice '+key).map(x=>x.ms))));
    timing.push(tr(dir+' 이전',stats(moves.map(x=>x.ms))));
    timing.push(tr(dir+' 저장·입장권 수신',stats(moves.map(x=>x.handoff))));
    for(const [title,a,b] of [['대기 전','idle','t0'],['공지 후','t0','waiting'],['이전','waiting','end']]){
        const delta=name=>metrics[b][name]-metrics[a][name];
        const total=delta('mmo_tick_duration_seconds_count');
        const over=total-delta('mmo_tick_duration_seconds_bucket{le="0.04"}');
        assert(total>0 && over>=0 && over<=total);
        ticks.push(tr(dir+' · '+title,[total,over,(100*over/total).toFixed(2)+'%']));
    }
}
let extraHtml='';
if(extended){
    const near=result('lastclear').log.match(/boundary attack delta (-?\d+) observed (-?\d+) kill true/);
    const late=result('latehit').log.match(/boundary attack delta (-?\d+) observed (-?\d+) kill false/);
    assert(near && near[1]<0 && near[2]<0 && late && late[1]>0);
    const test=json('balance.json','balance');
    assert.equal(test.run,Number(ids.balance));
    const player=test.evidence.filter(r=>r.id===test.evidence[0].id);
    assert.deepEqual(player.map(r=>[r.zone,r.before,r.after,r.left]),[[1,800,1000,3],[2,1000,1350,2],[1,1350,1550,1]]);
    assert(test.evidence.some(r=>r.id!==player[0].id && r.zone===2 && r.after===1150));
    const dialog=json('dialog.json','webroom');
    assert(dialog.sent===1 && dialog.dialogs.length===2 && dialog.dialogs[0]===dialog.dialogs[1]);
    assert(dialog.rows.length===2 && dialog.rows.every(r=>r.money===2331 && !r.exp && r.owner_zone===2));
    const quote=dialog.dialogs[0].replaceAll('&','&amp;').replaceAll('<','&lt;');
    extraHtml=`<article><h2>이전 명단과 저장 기록 대조</h2>
    <div class="wrap"><table><thead><tr><th>방향</th><th>대상</th><th>최종 저장</th><th>도착</th><th>대기</th><th>미확인</th></tr></thead>${saved.join('')}</table></div>
    <p>캐릭터별 출발지의 최종 저장 기록과 도착 기록을 확인했습니다. 이전 전후의 소유 순번, 맵·좌표, 돈, 레벨·경험치, 체력·마력과 던전 제한도 비교했습니다.</p>
    <nav><a href="receipts-z2.json">신버전으로 갈 때</a><a href="receipts-z1.json">구버전으로 돌아올 때</a></nav></article>
    <article><h2>동일 캐릭터의 금창약 사용 결과</h2>
    <p>신버전 시험 서버의 아이템 표에서만 금창약 회복량을 200에서 350으로 변경했습니다. 같은 시점에 신버전에 새로 접속한 캐릭터도 350을 회복했습니다.</p>
    <div class="wrap"><table><thead><tr><th>시점</th><th>사용 전 체력</th><th>사용 후 체력</th><th>회복량</th><th>남은 금창약</th></tr></thead>
    ${player.map((r,i)=>tr(['구버전','신버전 이전 후','구버전 복귀 후'][i],[r.before,r.after,'+'+r.amount,r.left])).join('')}</table></div></article>
    <article><h2>공지 후 던전 입장</h2><p>“${quote}”</p>
    <section><figure><a href="entered-room.png"><img src="entered-room.png" alt="던전 입장"></a><figcaption>첫 요청은 취소하고 두 번째에 입장했습니다.</figcaption></figure>
    <figure><a href="left-room.png"><img src="left-room.png" alt="두 명의 파티 이전"></a><figcaption>두 명 모두 101번 채널의 던전 밖으로 이동했습니다.</figcaption></figure></section>
    <p>유예를 11.5초로 줄인 시험입니다. 입장 요청은 한 번만 전송됐고, 마감 시각은 유지됐습니다.</p></article>
    <article><h2>던전 마감 전후의 보상</h2>
    <p>시험용 보스의 체력을 1로 두고 공격했습니다. 마감 ${-near[2]} ms 전에 처치가 확인된 두 명은 보상과 재입장 제한을 유지했습니다. 마감 ${late[1]} ms 후 공격한 두 명에게는 둘 다 생기지 않았습니다. 시각은 시험 클라이언트에서 측정했습니다.</p></article>
    <article><h2>장애가 발생한 경우</h2><p>도착 후 마지막 조작 재개 안내를 끊은 웹은 ${latency('webcomplete')} ms 뒤 입력을 재개했습니다. 저장 오류와 확정 응답 유실은 출발지에 장애를 넣은 별도 실행본으로 확인했습니다.</p>
    <p>인수 전후에 목적지 프로세스를 종료한 두 시험은 양쪽 긴급점검 유지와 자동 재개 거절까지 확인했습니다. 미해결 건은 운영자 판단을 기다립니다.</p></article>`;
}
let fixedHtml='';
if(fixed){
    const images=[['reloaded','수정 후 · 같은 캐릭터로 101번 채널 입장 완료']];
    if(before)images.unshift(['before','수정 전 · 캐릭터 선택 후 입장 거절']);
    fixedHtml=`<article><h2>교차검증에서 확인한 다섯 가지 문제와 추가 접속 시험</h2>
    <div class="wrap"><table class="defects fixes"><thead><tr><th>시험 조건</th><th>수정 후 결과</th></tr></thead>
    ${[
        ['긴급점검 직전 쓰기 대기','점검이 시작된 후 잠금을 풀어도 편지 읽음·삭제, 캐릭터 삭제, 로그인 시각이 반영되지 않았습니다.'],
        ['가동 중인 존 강제 종료','교체 준비 중 구버전이나 교체 완료 후 신버전이 종료되면 전체 긴급점검으로 전환하고 재기동과 재개를 거절했습니다.'],
        ['이전 도중 복구 키 유실','인수 전후 모두 같은 계정으로 인증하고 캐릭터를 선택해 이전을 마쳤습니다. 다른 계정과 중복 입장은 거절했습니다.'],
        ['신버전 입장권이 남은 상태','구버전을 종료한 뒤에도 신버전 입장권이 유효했습니다.'],
        ['게임 입장이 지연되는 중 일시정지','수동·자동 일시정지 후 8초간 DB 잠금을 유지했습니다. 잠금을 풀고 재개해 교체를 마쳤습니다.'],
        ['추가 확인 · 두 존 동시 입장','두 캐릭터가 동시에 저장 권한을 등록하도록 한 뒤 각 존에서 입장 성공과 소유자 기록을 대조했습니다.']
    ].map(([x,y])=>tr(x,[y])).join('')}</table></div></article>
    <article><h2>이전 중 웹 새로고침</h2>
    <p>도착지로 가는 첫 연결을 보류한 상태에서 새로고침하고 캐릭터 선택 화면에서 다시 입장했습니다.</p>
    <section>${images.map(([k,v])=>'<figure><a href="'+k+'.png"><img src="'+k+'.png" alt="'+v+'"></a><figcaption>'+v+'</figcaption></figure>').join('')}</section></article>`;
}
let auditHtml='',memory;
if(audit){
    for(const name of ['earlyinput','noack','losttarget']){
        assert(result(name).log.includes('verified '+name+' single owner'),name+' 소유권 확인 기록 누락');
    }
    assert(result('lostenter').log.includes('unknown: 0') && result('lostenter').log.includes('finish refused'));
    const noack=result('noack').log.match(/silent client freeze after deadline (\d+)/);
    assert(noack && Number(noack[1])>=2000);
    assert(result('webfreeze').log.includes('dropped freeze before client'));
    assert(result('webquit').log.includes('finish ok') && !result('webquit').log.includes('web notice 3'));
    auditHtml=`<article><h2>자가검증에서 재현해 수정한 다섯 가지 문제</h2>
    <div class="wrap"><table class="defects"><thead><tr><th>재현 조건</th><th>수정 후 확인한 동작</th></tr></thead>
    ${[
        ['도착 확인 전 물약 사용','서버가 입력을 차단했습니다. 도착 후 사용한 한 개만 차감됐습니다.'],
        ['입장 중 연결 단절','출발지에서 배치하지 못한 캐릭터를 명단에서 제외했습니다. 목적지에서 끊기면 출발지 기록을 남기고 다시 인수합니다.'],
        ['이전 저장 오류와 접속 종료가 겹침','같은 이전 번호로 저장을 재시도했습니다. 커밋 응답까지 잃어도 기록은 하나였습니다.'],
        ['공지에 계속 무응답','마감 후 '+noack[1]+' ms에 입력 정지를 확인했습니다. 저장과 목적지 도착 확인은 정상 절차를 거쳤습니다.'],
        ['입력 정지 안내 전에 연결 단절','웹이 '+latency('webfreeze')+' ms 만에 조작을 재개했습니다. 직접 나간 경우에는 자동으로 연결하지 않았습니다.']
    ].map(([x,y])=>tr(x,[y])).join('')}</table></div><p>저장이 지연되는 동안 긴급점검을 걸었을 때는 이전과 추가 쓰기가 멈췄습니다.</p><a href="webfreeze.json">입력 정지 안내 유실 때의 웹 기록</a></article>`;
    if(fs.existsSync(file('load','memory.json'))){
        memory=json('memory.json');
        assert.equal(memory.run,Number(ids.load));
        const mib=n=>(n/1048576).toFixed(1);
        const rows=['z1','z2'].map((lane,i)=>{
            const group=memory.samples.filter(s=>s.lane===lane);
            assert(group.length>1 && group.every(s=>s.ms>=memory.run && s.private>0 && s.working>0 && s.peakWorking>=s.working));
            const during=group.filter(s=>s.phase==='start ok 4 2');
            const back=group.filter(s=>s.phase==='start ok 8 1');
            assert(during.length && back.length);
            return tr('존 '+(i+1),[mib(during[0].private),mib(back[0].private),mib(group.at(-1).private),
                mib(Math.max(...group.map(s=>s.private))),mib(Math.max(...group.map(s=>s.peakWorking)))]);
        });
        auditHtml+=`<details><summary>존 서버 프로세스 메모리</summary>
        <div class="wrap"><table><thead><tr><th>단위 MiB</th><th>이전 시작</th><th>복귀 시작</th><th>마지막</th><th>전용 메모리 최대</th><th>작업 집합 최대</th></tr></thead>${rows.join('')}</table></div>
        <p>두 존의 Windows 프로세스를 약 4초마다 측정했습니다. 앞 네 수치는 프로세스 전용 메모리 표본입니다. 두 번째 존이 시작된 뒤 양쪽 이전 구간을 포함합니다. 마지막 칸은 실제 메모리에 올라온 페이지의 누적 최대치입니다. 한 번의 왕복으로 장시간 누수 여부를 판정할 수 없습니다.</p>
        <a href="memory.json">메모리 표본</a></details>`;
    }
}
const date=new Date(Number(ids.load)+9*3600000).toISOString().slice(0,10).replaceAll('-','.');
const html=`<!doctype html><html lang="ko"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>존 업데이트 시험 결과</title>
<style>
*{box-sizing:border-box}body{margin:0;background:#f1f5f7;color:#153747;font:15px/1.62 "Malgun Gothic",sans-serif;word-break:keep-all}
main{max-width:1140px;margin:auto;padding:32px 20px}header,article,details{border:1px solid #d7e4eb;background:white;border-radius:16px;padding:22px 26px;margin-bottom:16px}
header{color:white;background:#103c4b}header small{color:#84e7c6;letter-spacing:.1em;font-weight:700}h1,h2,p{margin:0 0 10px}h1{font-size:29px}h2{font-size:19px}header p{color:#c1d7df}
.metrics{display:grid;grid-template-columns:repeat(auto-fit,minmax(190px,1fr));gap:16px;margin-top:18px}.metrics div{padding:12px 0 0;border-top:1px solid #42717b}.metrics b{display:block;font-size:24px;color:#86f1cc}
section{display:grid;grid-template-columns:1fr 1fr;gap:16px}figure{margin:0}img{display:block;width:100%;border-radius:9px}figcaption{margin:6px 0;color:#4d6570}
nav{display:flex;gap:8px;flex-wrap:wrap;margin:14px 0}a,button{color:#006d62;font:inherit}nav a,button{text-decoration:none;border:1px solid #c7dfdd;background:white;border-radius:8px;padding:7px 12px;cursor:pointer}button[aria-pressed=true],button:hover,nav a:hover{color:white;background:#006e65}
table{width:100%;border-collapse:collapse;font-variant-numeric:tabular-nums}th,td{padding:8px;text-align:right;border-bottom:1px solid #e2eaef}th:first-child{text-align:left}thead{background:#f0f6f7}td{color:#16665f}
.defects td{text-align:left;padding-left:16px}.defects th:first-child{width:30%}summary{cursor:pointer;font-weight:bold}details p,article p{color:#506875;margin-top:9px}code{overflow-wrap:anywhere}iframe{width:100%;height:880px;border:0;border-radius:12px}.wrap{overflow:auto} @media(max-width:700px){section{display:block}td,th{padding:4px;font-size:12px}main{padding:10px}header,article,details{padding:15px}}
</style><main>
<header><small>MMO_ZONE &nbsp; / &nbsp; ${date} &nbsp; / &nbsp; 로컬 격리 시험</small>
<h1>존 서버 업데이트 검증 결과</h1><p>Release 빌드 1에서 2로 이전한 뒤 1로 복귀했습니다. 부하 시험은 동일 소스와 게임 데이터를 사용합니다.</p>
<div class="metrics"><div>시나리오 통과<b>${totalCases} / ${totalCases}</b></div><div>왕복 이전 확인<b>${(n*2).toLocaleString('ko-KR')} / ${(n*2).toLocaleString('ko-KR')}건</b></div><div>이전 중 신규 접속<b>${joins.length}건 성공</b></div><div>웹 입력 중단 · 1회<b>${latency('web')} ms</b></div></div></header>
${fixedHtml}
<article><h2>게임에서 본 이전 전후</h2>
<section>${[['announce','이전 안내와 종료 시각'],['arrival','101번 채널 도착과 조작 재개']].map(([k,v])=>'<figure><a href="'+k+'.png"><img src="'+k+'.png" alt="'+v+'"></a><figcaption>'+v+'</figcaption></figure>').join('')}</section>
<p>이미지를 누르면 원본이 열립니다. 중계기를 일부러 중단한 별도 시험에서는 ${latency('relay')} ms 뒤 입력이 재개됐습니다. 두 시험 모두 도착 후 이동한 좌표가 저장됐습니다.</p></article>
${auditHtml}${durationHtml}${extraHtml}
<article><h2>운영 화면 기록</h2><nav>${[['progress-z2','이전 중'],['report-z2','신버전 도착'],['report-z1','구버전 복귀']].map(([k,v])=>'<button data-file="'+k+'">'+v+'</button>').join('')}<a id="expand" target="_blank">전체 화면 ↗</a></nav><iframe title="배포 장부"></iframe></article>
<article><h2>접속과 이전에 걸린 시간</h2><div class="wrap"><table><thead><tr><th>단위 ms</th><th>건수</th><th>중앙값</th><th>95%</th><th>99%</th><th>최대</th></tr></thead>${timing.join('')}</table></div>
<p>신규 접속은 시험 계정과 캐릭터 생성부터 게임 입장까지입니다. 두 구간 모두 시험용 좌표와 보유 금액을 설정했습니다. 평상시에는 여덟 명씩, 이전 중에는 한 명씩 요청했습니다. 봇 이전은 입력 차단 통지부터 도착 후 채널 목록 응답까지입니다. 저장·입장권 수신에는 DB 처리와 서버 간 통신이 포함됩니다. 운영 화면은 서버가 예약부터 도착 확인을 기록할 때까지의 시간입니다.</p></article>
<details><summary>출발지 서버의 40ms 초과 틱</summary><table><thead><tr><th>구간</th><th>전체</th><th>초과</th><th>비율</th></tr></thead>${ticks.join('')}</table>
<p>서버 누적 지표의 구간별 차이입니다. 초당 25틱 기준이며, 짧은 구간의 표본으로 실제 운영 상한을 정할 수 없습니다.</p></details>
<details><summary>시험별 실행 번호와 측정 원자료</summary><table>${Object.entries(cases).map(([k,v])=>tr(v,[ids[k],'통과'])).join('')}</table>
<nav><a href="raw.json">봇 기록</a><a href="metrics-z2.json">신버전 이전</a><a href="metrics-z1.json">구버전 복귀</a><a href="web.json">웹</a><a href="relay.json">중계기 단절</a>${extended?'<a href="balance.json">금창약 사용</a><a href="dialog.json">입장 안내</a><a href="webcomplete.json">마지막 안내 유실</a>':''}</nav>일반 출발지와 도착지<br><code>${hashes.split(' ').join('<br>')}</code>${faultHash?'<p>장애 주입 전용 출발지</p><code>'+faultHash+'</code>':''}</details>
<article><h2>검증 범위</h2><p>일반 필드와 미완료 던전의 마감 시험은 30분을 7.6초로 줄였습니다. 처치·재출현 시험은 전용 데이터 사본을 썼습니다. 부하 시험은 마을에 분산한 ${n}명을 순서대로 이동시켰습니다. 서버 로직·저장 형식이 바뀌는 패치, 대규모 전투 중 이전, 장애 후 수동 복구는 별도 검증이 필요합니다.</p></article></main>
<script>const buttons=document.querySelectorAll('button'); for(const b of buttons)b.onclick=()=>{for(const x of buttons)x.setAttribute('aria-pressed',String(x===b));document.querySelector('iframe').src=document.getElementById('expand').href=b.dataset.file+'.html'};buttons[1].click();</script></html>`;
fs.mkdirSync(output);
const copy=(kind,name,to=name)=>fs.copyFileSync(file(kind,name),path.join(output,to));
for(const f of ['progress-z2.html','report-z2.html','report-z1.html','metrics-z1.json','metrics-z2.json','raw.json'])copy('load',f);
for(const f of ['announce.png','arrival.png'])copy('web',f);
for(const key of ['web','relay'])copy(key,'input.json',key+'.json');
if(extended){
    for(const f of ['entered-room.png','left-room.png','dialog.json'])copy('webroom',f);
    copy('webcomplete','input.json','webcomplete.json');
    copy('balance','balance.json');
    for(const name of ['receipts-z2.json','receipts-z1.json'])copy('load',name);
}
if(fixed)copy('webreload','reloaded.png');
if(before)fs.copyFileSync(before,path.join(output,'before.png'));
if(audit)copy('webfreeze','input.json','webfreeze.json');
if(memory)copy('load','memory.json');
if(timed)copy('duration','duration.json');
fs.writeFileSync(path.join(output,'index.html'),html);
console.log(ids);
