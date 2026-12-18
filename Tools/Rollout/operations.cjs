'use strict';
const assert=require('node:assert/strict');
const {setTimeout:delay}=require('node:timers/promises');
const {schema}=require('./compat.cjs');
const {controller}=require('./control.cjs');

const actions=['switch','undo','start','pause','resume','finish','reverse','emergency','approve','next','settle'];
const limits=['samples','observeMs','maxAgeMs','loginFailureRate','resumeFailureRate','inputP99','saveP99','longTickRate','maxRatio'];
function judge(reference,candidate,policy,now=Date.now()){
    const reasons=[];
    if(!policy || limits.some(k=>!Number.isFinite(policy[k])||policy[k]<0) ||
        !Number.isInteger(policy.samples)||policy.samples<1||policy.observeMs<=0||policy.maxAgeMs<=0||policy.maxRatio<1||
        policy.loginFailureRate>1||policy.resumeFailureRate>1||policy.longTickRate>1)
        return ['배포 기준 미설정'];
    for(const [title,m] of [['대조군',reference],['시험군',candidate]]){
        if(!m || ![m.start,m.end,m.logins,m.resumes,m.ticks,m.loginFailures,m.resumeFailures,m.longTicks,
            m.inputP99,m.saveP99,m.unknown,m.duplicate,m.lost,m.rewardErrors].every(v=>Number.isFinite(v)&&v>=0)){
            reasons.push(title+' 지표 누락');continue;
        }
        if(![m.start,m.end,m.logins,m.resumes,m.ticks,m.loginFailures,m.resumeFailures,m.longTicks,
            m.unknown,m.duplicate,m.lost,m.rewardErrors].every(Number.isSafeInteger) ||
            m.loginFailures>m.logins || m.resumeFailures>m.resumes || m.longTicks>m.ticks ||
            typeof m.scenario!=='string'|| !m.scenario.trim())reasons.push(title+' 지표 오류');
        if(now-m.end>policy.maxAgeMs)reasons.push(title+' 관찰 기간 만료');
        if(m.end>now || m.start<=0 || m.end-m.start<policy.observeMs ||
           Math.min(m.logins,m.resumes,m.ticks)<policy.samples || !m.inputP99 || !m.saveP99)
            reasons.push(title+' 표본 부족');
        if(m.unknown||m.duplicate||m.lost||m.rewardErrors)reasons.push(title+' 데이터 대조 실패');
        if(m.loginFailures/m.logins>policy.loginFailureRate || m.resumeFailures/m.resumes>policy.resumeFailureRate ||
            m.longTicks/m.ticks>policy.longTickRate || m.inputP99>policy.inputP99 || m.saveP99>policy.saveP99)
            reasons.push(title+' 품질 한도 초과');
    }
    if(!reasons.length){
        if(candidate.inputP99>reference.inputP99*policy.maxRatio || candidate.saveP99>reference.saveP99*policy.maxRatio)
            reasons.push('대조군 대비 지연 증가');
        if(candidate.scenario!==reference.scenario || !reference.scenario)reasons.push('비교 대상 불일치');
    }
    return reasons;
}

async function ledger(sql,id){
    // 한 조회 안에서 대상, 출발지 최종 저장, 소유권, 현재 진행 단계를 대조한다.
    // 배정 취소 뒤의 준비 단계에는 직전 명단이 남는다. 현재 소유자는 inspect에서 따로 확인한다.
    const rows=await sql(`SELECT c.char_id,c.logged_out,t.stage,t.owner_seq AS departed,k.verified AS cargo,HEX(k.digest) AS seal,
        (SELECT COUNT(*) FROM zone_release x WHERE x.deployment=r.id AND x.char_id=c.char_id
            AND x.boot=r.source_boot AND x.wave=t.wave AND x.owner_seq=k.owner_seq AND k.owner_seq<=t.owner_seq) AS receipt,
        EXISTS(SELECT 1 FROM zone_release x WHERE x.deployment=r.id AND x.char_id=c.char_id
            AND x.boot=r.source_boot AND x.wave=0) AS logout_receipt,
        EXISTS(SELECT 1 FROM zone_release x WHERE x.deployment=r.id AND x.char_id=c.char_id
            AND x.boot=t.dst_boot AND x.wave=0 AND x.owner_seq=t.owner_seq+1) AS target_logout,
        EXISTS(SELECT 1 FROM zone_entry_cancel y WHERE y.deployment=r.id AND y.char_id=c.char_id
            AND y.wave=t.wave AND y.boot=t.dst_boot AND y.owner_seq=t.owner_seq+1) AS cancelled,
        l.node,l.boot,l.owner_seq AS held,p.owner_seq AS saved,
        p.owner_zone AS saved_zone,r.source_id,r.target_id,r.source_boot,r.target_boot
        FROM zone_rollout r JOIN zone_cohort c ON c.deployment=r.id AND c.node=r.source_id
        LEFT JOIN zone_transfer t ON t.deployment=r.id AND t.char_id=c.char_id AND t.wave=r.announced AND t.src=c.node
        LEFT JOIN zone_cargo k ON k.deployment=t.deployment AND k.char_id=t.char_id AND k.wave=t.wave AND k.src_boot=t.src_boot
        LEFT JOIN zone_lease l ON l.char_id=c.char_id
        LEFT JOIN characters p ON p.character_id=c.char_id WHERE r.id=? AND r.phase<>0 ORDER BY c.char_id`,[id]);
    const problems=[];
    for(const row of rows){
        const fail=why=>problems.push({id:row.char_id,why});
        if(row.saved==null)fail('캐릭터 저장 누락');
        if(row.held!=null && (row.held!==row.saved||row.node!==row.saved_zone||
           !(row.node===row.source_id&&row.boot===row.source_boot||row.node===row.target_id&&row.boot===row.target_boot)))
            fail('저장 권한 불일치');
        const settled=row.stage===5 || row.stage===6 || row.stage===7;
        if((settled || row.stage>=1 && row.stage<=3) && row.receipt!==1)fail(row.receipt?'출발지 중복 저장':'출발지 저장 누락');
        if((settled || row.stage===3) && (row.cargo!==1 || !row.seal))fail('인계 재화 확인 누락');
        if(row.logged_out && !settled && !row.logout_receipt)fail('퇴장 저장 누락');
        if(row.stage===6 && (!row.target_logout || row.cancelled))fail('도착지 퇴장 기록 누락 또는 취소 기록 충돌');
        if(row.stage===7 && (!row.cancelled || row.target_logout))fail('입장 취소 기록 누락 또는 퇴장 기록 충돌');
        if(settled && (row.saved<row.departed || row.saved===row.departed && (row.stage!==5 || row.saved_zone!==row.source_id)
            || row.saved>row.departed && row.saved_zone!==row.target_id))fail('정산 후 저장 권한 불일치');
        if(row.stage===3 && (row.saved_zone!==row.target_id || +row.saved<=+row.departed))fail('도착 후 저장 확인 필요');
        if(row.stage!==3 && !row.logged_out)fail(row.stage==null?'미출발':'이전 미확정');
    }
    return {rows,problems};
}
async function inspect(sql,fleet){
    const groups=await sql(`SELECT g.*,f.halted,f.group_count,c.binary_pair,c.storage_contract,c.checked,c.source_boot tested_from,c.target_boot tested_to
        FROM zone_fleet f JOIN zone_fleet_group g ON g.fleet=f.id LEFT JOIN zone_compat c
        ON c.deployment=g.deployment WHERE f.id=? ORDER BY g.slot`,[fleet]);
    assert(groups.length && groups.length===groups[0].group_count,'배포 명단 누락');
    const report={fleet,at:Date.now(),halted:!!groups[0].halted,groups:[]};
    for(const group of groups){
        const id=group.deployment,view=await controller(sql,id).snapshot(),audit=await ledger(sql,id);
        const pressure=await sql('SELECT *,observed>NOW(3)-INTERVAL 2 SECOND fresh FROM zone_pressure WHERE deployment=?',[id]);
        const orphan=await sql(`SELECT l.char_id,l.node,l.boot,l.owner_seq,p.owner_zone,p.owner_seq saved
            FROM zone_lease l LEFT JOIN characters p ON p.character_id=l.char_id WHERE l.deployment=? AND
            (p.character_id IS NULL OR p.owner_seq<>l.owner_seq OR p.owner_zone<>l.node OR NOT EXISTS
            (SELECT 1 FROM zone_member n WHERE n.deployment=l.deployment AND n.node=l.node AND n.boot=l.boot
            AND IS_USED_LOCK(CONCAT('zone.',n.deployment,'.',n.node)) IS NOT NULL))`,[id]);
        for(const row of orphan)audit.problems.push({id:row.char_id,why:'소유자 소실 또는 불일치'});
        if(view.counts.unknown)audit.problems.push({id:0,why:'명단 대조 필요'});
        if(view.moves.some(m=>m.stage<3))audit.problems.push({id:0,why:'진행 중인 이전 있음'});
        if(view.row.phase===5 && audit.rows.length!==view.counts.total)audit.problems.push({id:0,why:'대상 수 불일치'});
        if((await controller(sql,id).read()).revision!==view.row.revision)throw Error('단계 변경 중, 다시 조회하세요.');
        const offline=group.halted || ![-3,-2,-1,view.row.active_id].every(id=>view.nodes.some(n=>n.node===id&&n.live));
        report.groups.push({group,...view,pressure,audit,offline});
    }
    report.history=await sql('SELECT request_id,deployment,revision,actor,action,reason,outcome,issued FROM zone_operation WHERE fleet=? ORDER BY issued DESC LIMIT 80',[fleet]);
    return report;
}

async function approve(sql,fleet,id,row,sample){
    assert.equal(row.phase,0,'준비 중에만 승인 가능');
    const data=await inspect(sql,fleet);
    const next=data.groups.find(g=>g.row.id===id);
    assert(next && next.nodes.length===5 && next.nodes.every(n=>n.live && !n.slow && n.revision===row.revision &&
        (![-1,-2].includes(n.node)||n.synced===3)),'서버 상태 확인 필요');
    assert.equal(next.group.compatible_boot,row.target_boot,'호환성 미확인');
    assert(next.group.tested_from===row.source_boot && next.group.tested_to===row.target_boot,'기동 이력 불일치');
    assert.equal(next.group.storage_contract,await schema(sql),'승인 전 DB 계약 변경');
    assert([0,row.target_boot].includes(next.group.approved_boot),'승인한 기동 번호 불일치');
    assert.equal(sample.signature,next.group.binary_pair,'검사한 실행본 불일치');
    assert.equal(sample.deployment,id,'배포 대상 불일치');
    assert.equal(sample.boot,row.target_boot,'기동 번호 불일치');
    assert(data.groups.every(g=>![4,6].includes(g.row.phase)&&!g.audit.problems.length),'다른 묶음 대조 필요');
    for(const earlier of data.groups.filter(g=>g.group.slot<next.group.slot)){
        assert(earlier.row.phase===5 && !earlier.counts.unknown && earlier.counts.total===
            earlier.counts.logout+earlier.counts.arrived,'선행 묶음 미완료');
        assert.equal(earlier.group.binary_pair,next.group.binary_pair,'다른 선적용 버전');
    }
    assert(sample.reference?.deployment!==sample.candidate?.deployment &&
        data.groups.some(g=>g.row.id===sample.reference?.deployment),'별도 대조군 필요');
    if(!next.group.slot)assert.equal(sample.candidate?.deployment,id,'첫 묶음 관찰 필요');
    if(next.group.slot){
        const previous=data.groups[next.group.slot-1].row;
        assert.equal(sample.candidate?.deployment,previous.id,'직전 묶음 관찰 필요');
        assert(sample.candidate.start>=previous.announced && sample.candidate.end>=previous.announced,'이전 관찰값 재사용');
    }
    const reasons=judge(sample.reference,sample.candidate,sample.policy);
    assert(!reasons.length,reasons.join(', '));
    if(next.group.approved_boot===row.target_boot)return; // 새 관찰값으로 재승인한 이력도 남긴다.
    const changed=await sql('UPDATE zone_fleet_group SET approved_boot=? WHERE deployment=? AND compatible_boot=? AND approved_boot=0',
        [row.target_boot,id,row.target_boot]);
    assert.equal(changed.affectedRows,1,'다른 승인과 경합');
}

// 명령마다 전용 연결로 호출한다. 발행 기록과 명령은 같이 확정한다. 응답이 없으면 재발행하지 않는다.
async function issue(sql,fleet,id,action,revision,op){
    assert(op?.role==='operator' && actions.includes(action),'운영자 권한과 명령을 확인하세요.');
    assert(typeof op.actor==='string' && op.actor.trim() && op.actor.length<=80 && typeof op.reason==='string' &&
        op.reason.trim() && op.reason.length<=240 && typeof op.request==='string' && /^[a-zA-Z0-9_-]{8,64}$/.test(op.request),'실행자·사유·명령 번호 필요');
    const evidence=op.evidence||{};
    const log=outcome=>sql('INSERT INTO zone_operation(request_id,fleet,deployment,revision,actor,action,reason,outcome,evidence) VALUES (?,?,?,?,?,?,?,?,?)',
        [op.request,fleet,id,revision,op.actor,action,op.reason,outcome,JSON.stringify(evidence)]);
    const urgent=action==='emergency';
    const target=controller(sql,id);
    let result,committing=false;
    await sql('START TRANSACTION');
    try{
        const [f]=await sql('SELECT halted FROM zone_fleet WHERE id=? FOR UPDATE',[fleet]);
        assert(f && !f.halted,'긴급점검 상태');
        const [r]=await sql('SELECT r.* FROM zone_rollout r JOIN zone_fleet_group g ON r.id=g.deployment WHERE g.fleet=? AND r.id=? FOR UPDATE',[fleet,id]);
        assert(r && (urgent||r.revision===revision && !r.command_name && ![4,6].includes(r.phase)), '오래된 명령 또는 격리');
        if(urgent){
            await sql('UPDATE zone_fleet SET halted=1 WHERE id=?',[fleet]);
            await sql("UPDATE zone_rollout r JOIN zone_fleet_group g ON g.deployment=r.id SET r.command_name='',r.phase=4,r.revision=r.revision+1,r.result='emergency' WHERE g.fleet=? AND r.phase<>4",[fleet]);
            result='emergency';
        }else if(action==='settle'){
            await require('./settle.cjs').settle(sql,r,evidence);
            result='settled';
        }else if(action==='next'){
            await require('./cycle.cjs').prepareNext(sql,fleet,r,evidence,inspect);
            result='prepared';
        }else if(action==='approve'){
            await approve(sql,fleet,id,r,evidence);
            result='approved';
        }else{
            if(['switch','start','resume','reverse'].includes(action)){
                const stopped=await sql(`SELECT r.id FROM zone_rollout r JOIN zone_fleet_group g ON g.deployment=r.id
                    WHERE g.fleet=? AND r.phase IN(4,6) FOR SHARE`,[fleet]);
                assert(!stopped.length,'다른 묶음 대조 필요');
                // DB가 먼저 중단되면 점검 표시 자체가 기록되지 않을 수 있다.
                const missing=await sql(`SELECT r.id FROM zone_fleet_group g JOIN zone_rollout r ON r.id=g.deployment
                    WHERE g.fleet=? AND (IS_USED_LOCK(CONCAT('zone.',r.id,'.',r.active_id)) IS NULL OR
                    IS_USED_LOCK(CONCAT('zone.',r.id,'.-3')) IS NULL OR IS_USED_LOCK(CONCAT('zone.',r.id,'.-2')) IS NULL OR
                    IS_USED_LOCK(CONCAT('zone.',r.id,'.-1')) IS NULL OR EXISTS(
                        SELECT 1 FROM zone_lease l LEFT JOIN characters c ON c.character_id=l.char_id
                        WHERE l.deployment=r.id AND (c.character_id IS NULL OR l.owner_seq<>c.owner_seq OR l.node<>c.owner_zone
                            OR IS_USED_LOCK(CONCAT('zone.',l.deployment,'.',l.node)) IS NULL OR NOT
                            ((l.node=r.source_id AND l.boot=r.source_boot) OR (l.node=r.target_id AND l.boot=r.target_boot)))))
                    LIMIT 1`,[fleet]);
                assert(!missing.length,'가동 서버와 저장 권한 대조 필요');
            }
            if(action==='switch'||action==='start'){
                const [proof]=await sql(`SELECT g.approved_boot,c.source_boot,c.target_boot,c.binary_pair,c.storage_contract,
                    (SELECT JSON_OBJECT('rev',o.revision,'data',o.evidence) FROM zone_operation o
                     WHERE o.deployment=g.deployment AND o.action='approve' AND o.outcome='approved'
                     ORDER BY o.issued DESC,o.request_id DESC LIMIT 1) evidence
                    FROM zone_fleet_group g LEFT JOIN zone_compat c ON c.deployment=g.deployment WHERE g.deployment=?`,[id]);
                // 승인 전의 명령은 서버의 기동 번호 검사에서도 거절된다.
                if(proof.approved_boot){
                    const saved=typeof proof.evidence==='string'?JSON.parse(proof.evidence):proof.evidence;
                    const e=saved?.data;
                    assert(e && saved.rev===(action==='start'?revision-1:revision) && e.deployment===id &&
                        e.signature===proof.binary_pair && e.boot===r.target_boot && proof.approved_boot===r.target_boot &&
                        proof.source_boot===r.source_boot && proof.target_boot===r.target_boot,'새 승인 필요');
                    assert.equal(proof.storage_contract,await schema(sql),'승인 후 DB 계약 변경');
                    const reasons=judge(e.reference,e.candidate,e.policy);
                    assert(!reasons.length,reasons.join(', '));
                }
            }
            if(action==='finish'){
                const status=await target.snapshot(),review=await ledger(sql,id);
                assert(!status.blockers.length && !review.problems.length,'미확정 결과 또는 잔여 작업');
            }
            const x=await sql("UPDATE zone_rollout SET command_name=? WHERE id=? AND revision=? AND command_name='' AND phase NOT IN(4,6)",[action,id,revision]);
            assert.equal(x.affectedRows,1,'전환 중');
        }
        await log(result||'pending');
        committing=true;
        await sql('COMMIT');
    }catch(err){
        if(!committing){
            await sql('ROLLBACK');
            if(err.code!=='ER_DUP_ENTRY')await log('denied').catch(()=>{});
        }
        throw err;
    }
    if(result)return {...await target.read(),result};
    for(let i=0;i<60;i++){
        const r=await target.read();
        if(r.revision>revision && !r.command_name){
            const outcome=r.revision===revision+1?r.result:'review';
            await sql('UPDATE zone_operation SET outcome=? WHERE request_id=? AND outcome=\'pending\'',[outcome,op.request]);
            return {...r,result:outcome};
        }
        await delay(100);
    }
    throw Error('응답 미확정. 명령 이력과 DB를 대조하세요.');
}
module.exports={inspect,ledger,judge,issue};
