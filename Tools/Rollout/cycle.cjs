'use strict';
const assert=require('node:assert/strict');

// issue가 전체 배포 행과 대상 행을 먼저 잠근다. 정상 종료한 존의 자리만 교체한다.
async function prepareNext(sql,fleet,r,e,inspect){
    assert(r.phase===5 && r.active_id===r.target_id,'이전 배포 미완료');
    const {build,boot}=e;
    assert(Number.isSafeInteger(build) && build>0 && build<=0xffffffff && build!==r.target_build &&
        Number.isSafeInteger(boot) && boot>0 && boot!==r.source_boot && boot!==r.target_boot,'새 빌드와 기동 번호 필요');
    const view=await inspect(sql,fleet);
    const current=view.groups.find(g=>g.row.id===r.id);
    assert(current && !view.halted && view.groups.every(g=>!g.offline && ![4,6].includes(g.row.phase) &&
        !g.audit.problems.length),'다른 묶음 대조 필요');
    // 다른 묶음이 V1에 남은 채 V3를 시작하지 않는다. 같은 다음 버전으로만 확대한다.
    assert(view.groups.every(g=>g.row.phase===5 && g.row.target_build===r.target_build ||
        (g.row.phase===0 || g.row.phase===5) && g.row.source_build===r.target_build && g.row.target_build===build),
        '모든 묶음의 선행 배포 완료 필요');
    // 완료 기록과 구버전의 실제 종료 사이에는 간격이 있다. 전체 묶음에서 확인한다.
    const stale=await sql("SELECT z.id FROM zone_fleet_group g JOIN zone_rollout z ON z.id=g.deployment "+
        "WHERE g.fleet=? AND (IS_USED_LOCK(CONCAT('zone.',z.id,'.',z.active_id)) IS NULL OR "+
        "(z.phase=5 AND IS_USED_LOCK(CONCAT('zone.',z.id,'.',z.source_id)) IS NOT NULL))",[fleet]);
    assert(!stale.length,'모든 묶음의 구버전 종료 대기');
    const retired=current.nodes.find(n=>n.node===r.source_id);
    assert(retired && !retired.sessions && !retired.tickets && !retired.work && !retired.transfers,'출발지 잔류');
    const live=current.nodes.filter(n=>n.node!==r.source_id);
    assert(live.length===4 && live.every(n=>n.live && n.revision===r.revision && !n.slow) &&
        current.counts.total===current.counts.arrived+current.counts.logout,'종료 전파 대기');
    const [state]=await sql("SELECT IS_USED_LOCK(CONCAT('zone.',id,'.',source_id)) AS retiring,"+
        "IS_USED_LOCK(CONCAT('zone.',id,'.',active_id)) AS serving,"+
        "EXISTS(SELECT 1 FROM zone_lease l WHERE l.deployment=r.id AND (l.node<>r.active_id OR l.boot<>r.target_boot)) AS lost,"+
        "EXISTS(SELECT 1 FROM zone_runtime v WHERE v.deployment=r.id AND v.boot=?) AS reused "+
        "FROM zone_rollout r WHERE r.id=?",[boot,r.id]);
    assert(state && state.retiring==null && state.serving && !state.lost && !state.reused,'기동 번호 재사용 또는 존 종료 대기');
    const rev=r.revision+1;
    await sql('INSERT INTO zone_cycle(deployment,revision,source_boot,active_boot,next_boot,next_build,announced,targets) VALUES(?,?,?,?,?,?,?,?)',
        [r.id,rev,r.source_boot,r.target_boot,boot,build,r.announced,current.counts.total]);
    const update=await sql("UPDATE zone_rollout SET revision=?,source_id=?,target_id=?,source_build=?,target_build=?,"+
        "source_boot=?,target_boot=?,verified=0,phase=0,announced=0,deadline=0,remaining=0,result='prepared' "+
        "WHERE id=? AND revision=? AND phase=5 AND command_name='' AND active_id=?",
        [rev,r.target_id,r.source_id,r.target_build,build,r.target_boot,boot,r.id,r.revision,r.active_id]);
    assert.equal(update.affectedRows,1);
    await sql('UPDATE zone_fleet_group SET compatible_boot=0,approved_boot=0 WHERE deployment=?',[r.id]);
    await sql('DELETE FROM zone_compat WHERE deployment=?',[r.id]);
    await sql('DELETE FROM zone_member WHERE deployment=? AND node=? AND boot=?',[r.id,r.source_id,r.source_boot]);
    await sql('DELETE FROM zone_pressure WHERE deployment=? AND node=?',[r.id,r.source_id]);
}
module.exports={prepareNext};
