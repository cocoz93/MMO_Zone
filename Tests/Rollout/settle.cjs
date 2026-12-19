'use strict';
const assert=require('node:assert/strict');
const path=require('node:path');
const fs=require('node:fs');
const {until,lobby,enter,socket,P,delay}=require('./client.cjs');
const {notice,transfer}=require('./moves.cjs');
const {operator,capture}=require('./approval.cjs');
const {cli}=require('./operator.cjs');
const {ledger}=require('../../Tools/Rollout/operations.cjs');

async function settlement(t,{a,make,join,synced,cmd,one}){
    const {sql,run,urls}=t;
    const add=async money=>{
        const x=await make(0);
        await sql('UPDATE characters SET map_id=0,x=42,y=42,money=? WHERE character_id=?',[money,x.id]);
        await sql('INSERT INTO inventory(character_id,slot,item_id,count) VALUES (?,100,1,6)',[x.id]);
        await sql('INSERT INTO inventory(character_id,slot,item_id,count,enhance) VALUES (?,0,4,1,2)',[x.id]);
        return join(x,'z1');
    };
    const source=await add(3501),target=await add(3503);
    await cmd(a,'switch');await cmd(a,'start');
    await Promise.all([one,source,target].map(g=>notice(g,1)));
    const arrived=transfer(t,one,'z2');
    await notice(source,2);await source.take(1096);source.close();
    await notice(target,2);
    const grant=await target.take(1096);target.close();
    const dst=await enter({...grant,zoneWs:grant.wsAddr,id:target.id},urls.z2);
    t.users.push(dst);
    await until(()=>dst.messages.some(m=>m.type===P.MSG.S2C_UPDATE && m.kind===3),'target waiting for reply');
    await arrived;
    const row=async g=>(await sql('SELECT char_id AS `character`,wave,stage,owner_seq ownerSeq FROM zone_transfer WHERE deployment=? AND char_id=?',[run,g.id]))[0];
    const s=await row(source),d=await row(target);
    assert.deepEqual([s.stage,d.stage],[1,2]);
    const view=await a.snapshot();
    for(const e of [s,d])assert.equal(view.moves.find(m=>m.char_id===e.character).ownerSeq,e.ownerSeq);
    const issue=async evidence=>a.command('settle',(await a.read()).revision,operator('이탈자 개별 정산',evidence));
    await assert.rejects(issue(s),/일시정지/);
    await cmd(a,'pause');
    await assert.rejects(issue(s),/유예/);
    await assert.rejects(issue({...s,ownerSeq:s.ownerSeq+1}),/순번/);
    const age=async g=>sql('UPDATE zone_transfer SET updated=NOW(3)-INTERVAL 181 SECOND WHERE deployment=? AND char_id=?',[run,g.id]);
    await age(target);
    await until(async()=> (await t.members()).every(m=>m.node!==1 || !(m.sessions||m.tickets||m.work||m.transfers)) &&
        (await t.members()).some(m=>m.node===2&&!m.tickets),'source released and tickets expired',65000);
    await assert.rejects(issue(d),/인수 중/);
    dst.close();
    await until(async()=>!(await sql('SELECT 1 FROM zone_lease WHERE char_id=?',[target.id])).length,'target logout');
    await age(source);await age(target);
    await sql('UPDATE inventory SET count=5 WHERE character_id=? AND slot=100',[source.id]);
    await assert.rejects(issue(s),/재화 불일치/);
    await sql('UPDATE inventory SET count=6 WHERE character_id=? AND slot=100',[source.id]);
    const setEnhance=async n=>assert.equal((await sql('UPDATE inventory SET enhance=? WHERE character_id=? AND slot=0',[n,source.id])).affectedRows,1);
    await setEnhance(3);
    await assert.rejects(issue(s),/재화 불일치/);
    await setEnhance(2);
    const change=async (before,after)=>assert.equal((await sql('UPDATE zone_release SET wave=? WHERE deployment=? AND char_id=? AND wave=?',
        [after,run,target.id,before])).affectedRows,1);
    await change(0,-1);await assert.rejects(issue(d),/도착지 퇴장 기록/);await change(-1,0);
    assert.deepEqual([await row(source),await row(target)],[s,d]);
    console.log('verified no settlement while active, young, stale, mismatched or missing receipt');
    const request={action:'settle',deployment:run,revision:(await a.read()).revision,...operator('출발지 저장 후 이탈',s)};
    const file=path.join(t.dir,'settle.json');
    fs.writeFileSync(file,JSON.stringify(request));
    assert.equal(JSON.parse(await cli(t,'issue',file)).result,'settled');
    await synced(a);
    await assert.rejects(issue(s),/순번/);
    await assert.rejects(a.command('settle',(await a.read()).revision,{...request,evidence:d}),{code:'ER_DUP_ENTRY'});
    assert.deepEqual(await row(target),d);
    assert.equal((await issue(d)).result,'settled');await synced(a);
    assert.deepEqual([(await row(source)).stage,(await row(target)).stage],[5,6]);
    await change(0,-1);
    assert((await ledger(sql,run)).problems.some(x=>x.id===d.character && x.why.includes('퇴장 기록')));
    await change(-1,0);
    await cmd(a,'resume');
    await until(async()=>!(await a.snapshot()).blockers.length,'world offline after settlement');
    await cmd(a,'finish');await until(()=>t.old.exitCode===0,'retired',18000);
    for(const [g,money] of [[source,3501],[target,3503]]){
        const restored=await join(await lobby(urls,g.user),'z2');
        assert.equal(restored.id,g.id);
        const {entries}=await restored.take(1030);
        assert(entries.some(x=>x.slot===100 && x.itemId===1 && x.count===6));
        assert(entries.some(x=>x.slot===0 && x.itemId===4 && x.count===1 && x.enhance===2));
        const [saved]=await sql('SELECT money,owner_zone FROM characters WHERE character_id=?',[g.id]);
        assert.deepEqual(saved,{money,owner_zone:2});
    }
    const report=await capture(t,'settled');
    const first=report.groups[0];
    assert.deepEqual(first.audit.problems,[]);
    assert.deepEqual([first.counts.total,first.counts.arrived,first.counts.logout],[3,1,2]);
    assert.equal(report.history.filter(h=>h.action==='settle' && h.outcome==='settled' && h.actor && h.reason).length,2);
    console.log('verified 2 audited offline settlements, 1 normal arrival, retained inventory and money on reentry');
}
// 인수는 확정됐지만 맵에 들어오기 전에 연결이 끊겼다. 당사자 복귀 없이 종료할 수 있어야 한다.
async function beforeSpawn(t,{a,join,synced,cmd,one,ttl}){
    const {sql,run,urls}=t;
    const id=Number(one.id);
    const pending=async()=>{
        const page=await (await fetch('http://127.0.0.1:'+t.monitors.z2+'/metrics')).text();
        const metric=page.match(/^mmo_enter_pending (\d+)/m);
        assert(metric);return +metric[1];
    };
    await cmd(a,'switch');await cmd(a,'start');await notice(one,1);await notice(one,2);
    const grant=await one.take(1096);one.close();
    // 전용 DB의 시각을 앞당겨도 캐릭터 서버가 들고 있는 입장권은 실제 시간으로 만료된다.
    const ticketExpires=performance.now()+ttl*1000;
    const stalled=await socket(urls.z2,P);t.users.push(stalled);
    await sql('START TRANSACTION');
    try{
        await sql('SELECT owner_seq FROM characters WHERE character_id=? FOR UPDATE',[id]);
        stalled.send(P.enc.enterGame(0,grant.enterCode));
        await until(async()=>await pending()===1,'target pending');
        stalled.close();
        await until(async()=>await pending()===0,'disconnect during load');
    }finally{await sql('ROLLBACK');}
    const row=async()=> (await sql('SELECT stage,wave,owner_seq ownerSeq,dst_boot boot FROM zone_transfer WHERE deployment=? AND char_id=?',[run,id]))[0];
    const lease=()=>sql('SELECT 1 FROM zone_lease WHERE char_id=?',[id]);
    await until(async()=> (await row()).stage===2 && !(await lease()).length,'pre-spawn release');
    const d=await row(),seq=d.ownerSeq+1;
    const key=[run,d.wave,id,d.boot];
    const cancel=async()=> (await sql('SELECT owner_seq seq,TIMESTAMPDIFF(SECOND,cancelled_at,NOW(3)) age FROM zone_entry_cancel WHERE deployment=? AND wave=? AND char_id=? AND boot=?',key))[0];
    assert.equal((await cancel())?.seq,seq,'missing pre-spawn cancellation receipt');
    assert.deepEqual(await sql('SELECT 1 FROM zone_release WHERE deployment=? AND char_id=? AND wave=0',[run,id]),[]);
    const issue=async()=>a.command('settle',(await a.read()).revision,operator('스폰 전 취소',{character:id,wave:d.wave,stage:2,ownerSeq:d.ownerSeq}));
    await cmd(a,'pause');await assert.rejects(issue(),/유예/);
    if(process.env.ROLL_REAL_GRACE==='1'){
        const start=performance.now();
        while((await cancel()).age<181){
            assert(performance.now()-start<205000,'settlement timer stalled');
            await delay(1000);
        }
        console.log('actual wait seconds',(await cancel()).age);
    }else{
        await sql('UPDATE zone_transfer SET updated=NOW(3)-INTERVAL 181 SECOND WHERE deployment=? AND char_id=?',[run,id]);
        await until(async()=> (await t.members()).every(m=>m.node!==1 || !(m.sessions||m.tickets||m.work||m.transfers)) &&
            (await t.members()).some(m=>m.node===2&&!m.tickets),'drain',65000);
        await assert.rejects(issue(),/유예/);
        await delay(Math.max(0,Math.ceil(ticketExpires-performance.now())));
        await sql('UPDATE zone_entry_cancel SET cancelled_at=NOW(3)-INTERVAL 181 SECOND WHERE deployment=? AND char_id=?',[run,id]);
    }
    const change=async n=>assert.equal((await sql('UPDATE zone_entry_cancel SET owner_seq=? WHERE deployment=? AND wave=? AND char_id=? AND boot=?',[n,...key])).affectedRows,1);
    await change(seq+1);await assert.rejects(issue(),/기록 누락/);await change(seq);
    assert.equal((await row()).stage,2);
    assert.equal((await issue()).result,'settled');await synced(a);
    assert.equal((await row()).stage,7);
    await assert.rejects(issue(),/순번/);
    const reconcile=require('../../Tools/Rollout/reconcile.cjs');
    await change(seq+1);
    assert((await ledger(sql,run)).problems.some(x=>x.id===id && x.why.includes('입장 취소')));
    assert((await reconcile.capture(sql,[run])).issues.some(x=>x.includes('최종 저장 미대조')));
    await change(seq);
    assert.deepEqual((await reconcile.capture(sql,[run])).issues,[]);
    await cmd(a,'resume');
    await until(async()=>!(await a.snapshot()).blockers.length,'no pending after cancellation');
    await cmd(a,'finish');await until(()=>t.old.exitCode===0,'retired',18000);
    const view=await a.snapshot();
    assert.deepEqual([view.counts.total,view.counts.arrived,view.counts.logout],[1,0,1]);
    const back=await join(await lobby(urls,one.user),'z2');
    assert.equal(Number(back.id),id);
    assert.deepEqual((await ledger(sql,run)).problems,[]);
    console.log('verified pre-spawn cancellation, stale proof rejection, finish before reentry and normal login');
}
module.exports={settlement,beforeSpawn};
