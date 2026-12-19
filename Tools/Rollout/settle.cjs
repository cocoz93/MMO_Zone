'use strict';
const assert=require('node:assert/strict');

// issue의 같은 거래 안에서만 호출한다. 배포 행과 캐릭터 행을 모두 확보할 수 없으면
// 인수·퇴장 중일 수 있으므로 기다리거나 자동 재발행하지 않는다.
async function settle(sql,r,e){
    const {character:id,wave,stage,ownerSeq:seq}=e;
    assert(r.phase===3 && r.active_id===r.target_id && r.announced===wave,'현재 공지의 일시정지 상태 필요');
    assert([id,wave,seq].every(x=>Number.isSafeInteger(x)&&x>0) && [1,2].includes(stage),'캐릭터·공지·단계·소유 순번 필요');
    const [p]=await sql('SELECT owner_seq,owner_zone FROM characters WHERE character_id=? FOR UPDATE NOWAIT',[id]);
    const [t]=await sql(`SELECT t.*,t.updated<=NOW(3)-INTERVAL 180 SECOND expired
        FROM zone_transfer t JOIN zone_cohort c ON c.deployment=t.deployment AND c.node=t.src
            AND c.char_id=t.char_id AND c.logged_out=0
        JOIN character_roster a ON a.character_id=t.char_id AND a.account_id=t.account_id AND a.deleted_at IS NULL
        WHERE t.deployment=? AND t.wave=? AND t.char_id=? FOR UPDATE NOWAIT`,[r.id,wave,id]);
    assert(p && t && t.src===r.source_id && t.dst===r.target_id && t.src_boot===r.source_boot &&
        t.dst_boot===r.target_boot && t.stage===stage && t.owner_seq===seq,'이전 단계 또는 소유 순번 변경');
    assert(t.expired,'재접속 유예 중');
    const nodes=await sql(`SELECT *,heartbeat>NOW(3)-INTERVAL 3 SECOND fresh,
        IS_USED_LOCK(CONCAT('zone.',deployment,'.',node)) IS NOT NULL running FROM zone_member WHERE deployment=?`,[r.id]);
    const src=nodes.find(n=>n.node===t.src),dst=nodes.find(n=>n.node===t.dst);
    assert(nodes.length===5 && nodes.every(n=>n.fresh && n.running && !n.slow && n.revision===r.revision &&
        (![-1,-2].includes(n.node)||n.synced===3)) && src?.boot===t.src_boot && dst?.boot===t.dst_boot,'서버 상태 확인 필요');
    assert(!src.sessions && !src.tickets && !src.work && !src.transfers && !dst.tickets,'접속·입장·저장 대기 중');
    const leases=await sql('SELECT * FROM zone_lease WHERE account_id=? OR char_id=? FOR UPDATE NOWAIT',[t.account_id,id]);
    const from=stage===1;
    let terminal=from?5:6;
    if(from){
        const l=leases[0];
        assert(leases.length===1 && l.deployment===r.id && l.char_id===id && l.account_id===t.account_id &&
            l.boot===t.src_boot && l.node===t.src && l.owner_seq===seq && p.owner_zone===t.src && p.owner_seq===seq,
            '출발지 소유권 불일치');
    }else{
        assert(!leases.length && p.owner_zone===t.dst && p.owner_seq===seq+1,'인수 중 또는 도착지 소유권 불일치');
        const receipt=await sql(`SELECT 1 FROM zone_release WHERE deployment=? AND char_id=? AND boot=?
            AND wave=0 AND owner_seq=? FOR SHARE NOWAIT`,[r.id,id,t.dst_boot,p.owner_seq]);
        const cancelled=await sql(`SELECT cancelled_at<=NOW(3)-INTERVAL 180 SECOND expired
            FROM zone_entry_cancel WHERE deployment=? AND wave=? AND char_id=? AND boot=?
            AND owner_seq=? FOR SHARE NOWAIT`,[r.id,wave,id,t.dst_boot,p.owner_seq]);
        // 일반 퇴장 기록을 추정하지 않는다. 스폰 전 취소는 별도의 증명이 있어야 한다.
        assert.equal(receipt.length+cancelled.length,1,'도착지 퇴장 기록 누락 또는 취소 기록 충돌');
        if(cancelled.length){
            assert(cancelled[0].expired,'재접속 유예 중');
            terminal=7;
        }
    }
    // Rollout.cpp의 Cargo와 같은 DB 표현으로 비교한다. 다른 소유자가 값을 바꿀 수 없도록
    // 인수·저장과 동일하게 characters 행을 먼저 잠근다.
    const receipts=await sql(`SELECT k.owner_seq,k.verified,k.digest=UNHEX(SHA2(CAST(JSON_ARRAY(
        c.money,c.exp,c.level,c.job,HEX(c.room_lockouts),
        (SELECT JSON_OBJECTAGG(i.slot,JSON_ARRAY(i.item_id,i.count,i.enhance)) FROM inventory i
            WHERE i.character_id=c.character_id AND i.count>0),
        (SELECT JSON_OBJECTAGG(q.quest_id,JSON_ARRAY(q.state,q.progress1,q.progress2,q.progress3,q.done_count))
            FROM character_quest q WHERE q.character_id=c.character_id)) AS CHAR),256)) matches_seal
        FROM zone_cargo k JOIN characters c ON c.character_id=k.char_id
        JOIN zone_release x ON x.deployment=k.deployment AND x.char_id=k.char_id AND x.wave=k.wave
            AND x.boot=k.src_boot AND x.owner_seq=k.owner_seq
        WHERE k.deployment=? AND k.wave=? AND k.char_id=? AND k.src_boot=? FOR UPDATE NOWAIT`,[r.id,wave,id,t.src_boot]);
    const k=receipts[0];
    assert(receipts.length===1 && k.matches_seal && (from ? !k.verified && k.owner_seq===seq :
        k.verified===1 && k.owner_seq<=seq),'출발지 저장 또는 재화 불일치');
    const one=async (statement,params)=>assert.equal((await sql(statement,params)).affectedRows,1,'정산 중 상태 변경');
    if(from){
        await one('UPDATE zone_cargo SET verified=1 WHERE deployment=? AND wave=? AND char_id=? AND verified=0',[r.id,wave,id]);
        await one('DELETE FROM zone_lease WHERE deployment=? AND char_id=? AND node=? AND boot=? AND owner_seq=?',
            [r.id,id,t.src,t.src_boot,seq]);
    }
    // 5는 출발지 저장 후 종료, 6은 인수 후 퇴장, 7은 스폰 전 입장 취소다. 모두 퇴장으로 집계한다.
    await one('UPDATE zone_transfer SET stage=? WHERE deployment=? AND wave=? AND char_id=? AND stage=?',
        [terminal,r.id,wave,id,stage]);
    await one('UPDATE zone_cohort SET logged_out=1 WHERE deployment=? AND node=? AND char_id=? AND logged_out=0',
        [r.id,t.src,id]);
    await one("UPDATE zone_rollout SET revision=revision+1,result='settled' WHERE id=? AND revision=? AND phase=3",
        [r.id,r.revision]);
}
module.exports={settle};
