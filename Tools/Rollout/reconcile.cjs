'use strict';
const assert=require('node:assert/strict');
const {digest}=require('./compat.cjs');

// 결과에는 이용자의 이름, 우편 내용, 접속 정보가 없다. 금액·순번은 JS 정수로 변환하지 않는다.
const projections={
    roster:['character_roster','CAST(account_id AS CHAR) acct,slot,deleted_at IS NOT NULL deleted',''],
    player:['characters','CAST(money AS CHAR) money,CAST(exp AS CHAR) xp,level,job,map_id,x,y,hp,mp,HEX(room_lockouts) rooms,HEX(skill_cooldowns) skills,HEX(buffs) buffs,owner_zone,CAST(owner_seq AS CHAR) seq',''],
    bag:['inventory','slot,item_id,count,enhance','slot'],
    friends:['character_friend','CAST(friend_id AS CHAR) friend,active','friend_id'],
    quest:['character_quest','quest_id,state,progress1,progress2,progress3,done_count','quest_id'],
    mail:['character_mail','CAST(mail_id AS CHAR) id,CAST(money AS CHAR) money,HEX(attach) items,CAST(from_character_id AS CHAR) sender,CAST(from_account_mail_id AS CHAR) origin,HEX(send_key) sent,UNIX_TIMESTAMP(expires_at) expiry,taken_at IS NOT NULL taken,deleted_at IS NOT NULL deleted','mail_id']
};
const journals={
    zone_entry_cancel:['wave,char_id,boot,owner_seq','wave,char_id,boot,owner_seq'],
    zone_release:['boot,char_id,owner_seq,wave','boot,char_id,owner_seq'],
    zone_cargo:['wave,char_id,src_boot,owner_seq,HEX(digest) seal,verified','wave,char_id'],
    zone_cohort:['node,char_id,logged_out','node,char_id'],
    zone_lease:['char_id,account_id,node,boot,owner_seq','char_id'],
    zone_transfer:['wave,char_id,account_id,src,dst,src_boot,dst_boot,owner_seq,stage','wave,char_id'],
    zone_boss_respawn:['zone_id,region_id,monster_id,due_ms','zone_id,region_id,monster_id']
};
const hash=rows=>digest(JSON.stringify(rows));
async function snapshot(sql,deployments){
    const ids=[...new Set(deployments)].sort((a,b)=>a-b);
    assert(ids.length && ids.every(i=>Number.isSafeInteger(i)&&i>0),'배포 번호 필요');
    const rows=await sql('SELECT id,revision,source_boot,target_boot,announced,phase FROM zone_rollout WHERE id IN (?) ORDER BY id',[ids]);
    assert.deepEqual(rows.map(r=>r.id),ids,'배포 누락');
    const people=new Set(),books={},issues=[];
    for(const [name,[fields,order]] of Object.entries(journals)){
        const values=await sql('SELECT deployment,'+fields+' FROM '+name+' WHERE deployment IN (?) ORDER BY deployment,'+order,[ids]);
        books[name]={count:values.length,digest:hash(values)};
        for(const row of values){
            if(row.char_id!=null){
                assert(Number.isSafeInteger(row.char_id) && row.char_id>0,'캐릭터 번호 범위 초과');
                people.add(String(row.char_id));
            }
            if(name==='zone_transfer' && row.stage<3)issues.push('미확정 이전 '+row.char_id);
            if(name==='zone_cargo' && row.verified!==1)issues.push('인수 미확정 '+row.char_id);
        }
    }
    assert(people.size,'대조할 캐릭터가 없습니다.');
    const missing=await sql('SELECT t.char_id FROM zone_transfer t LEFT JOIN zone_cargo k ON k.deployment=t.deployment '+
        'AND k.char_id=t.char_id AND k.wave=t.wave AND k.src_boot=t.src_boot LEFT JOIN zone_release x '+
        'ON x.deployment=t.deployment AND x.wave=t.wave AND x.char_id=t.char_id AND x.boot=t.src_boot AND x.owner_seq=k.owner_seq '+
        'LEFT JOIN zone_release y ON y.deployment=t.deployment AND y.char_id=t.char_id AND y.boot=t.dst_boot '+
        'AND y.wave=0 AND y.owner_seq=t.owner_seq+1 LEFT JOIN zone_entry_cancel z ON z.deployment=t.deployment '+
        'AND z.wave=t.wave AND z.char_id=t.char_id AND z.boot=t.dst_boot AND z.owner_seq=t.owner_seq+1 '+
        'WHERE t.deployment IN (?) AND t.stage IN(3,5,6,7) AND (x.char_id IS NULL OR k.verified<>1 OR k.owner_seq>t.owner_seq '+
        'OR (t.stage=5 AND k.owner_seq<>t.owner_seq) OR (t.stage=6 AND (y.char_id IS NULL OR z.char_id IS NOT NULL)) '+
        'OR (t.stage=7 AND (z.char_id IS NULL OR y.char_id IS NOT NULL)))',[ids]);
    for(const row of missing)issues.push('최종 저장 미대조 '+row.char_id);
    const unknown=await sql('SELECT l.char_id FROM zone_lease l LEFT JOIN characters c ON l.char_id=c.character_id '+
        'LEFT JOIN character_roster p ON l.char_id=p.character_id JOIN zone_rollout r ON r.id=l.deployment '+
        'WHERE l.deployment IN (?) AND (c.character_id IS NULL OR l.owner_seq<>c.owner_seq OR c.owner_zone<>l.node '+
        'OR p.account_id IS NULL OR l.account_id<>p.account_id OR p.deleted_at IS NOT NULL OR NOT '+
        '((l.node=r.source_id AND l.boot=r.source_boot) OR (l.node=r.target_id AND l.boot=r.target_boot)))',[ids]);
    for(const row of unknown)issues.push('저장자 불일치 '+row.char_id);
    const ordered=[...people].sort(),characters={};
    for(const id of ordered)characters[id]={};
    for(let i=0;i<ordered.length;i+=256){
        const chunk=ordered.slice(i,i+256);
        for(const [key,[table,fields,order]] of Object.entries(projections)){
            const values=await sql('SELECT CAST(character_id AS CHAR) cid,'+fields+' FROM '+table+
                ' WHERE character_id IN (?) ORDER BY character_id'+(order?','+order:''),[chunk]);
            const byId=new Map(chunk.map(id=>[id,[]]));
            for(const row of values)byId.get(row.cid).push(row);
            for(const [id,list] of byId){
                if((key==='player'||key==='roster') && list.length!==1)issues.push(key+' 행 누락 '+id);
                if(key==='roster' && list[0]?.deleted)issues.push('삭제 캐릭터 확인 필요 '+id);
                characters[id][key]=hash(list);
            }
        }
    }
    return {version:1,rows,books,characters,issues};
}

function compare(a,b){
    assert(a?.version===1 && b?.version===1 && a.rows.length && b.rows.length,'대조 기록 없음');
    const failed=new Set([...a.issues,...b.issues]);
    if(hash(a.rows)!==hash(b.rows))failed.add('배포 단계·기동 번호 변경');
    for(const name of Object.keys(journals)){
        if(!a.books[name]?.digest || !b.books[name]?.digest || hash(a.books[name])!==hash(b.books[name]))
            failed.add(name+' 장부 불일치');
    }
    const ids=new Set([...Object.keys(a.characters),...Object.keys(b.characters)]);
    if(!ids.size)failed.add('빈 명단');
    for(const id of ids)for(const key of Object.keys(projections)){
        const x=a.characters[id]?.[key],y=b.characters[id]?.[key];
        if(!x || x!==y)failed.add(id+' '+key+' 불일치');
    }
    return {status:failed.size?'blocked':'review',characters:ids.size,reasons:[...failed]};
}
async function capture(sql,ids){
    await sql('SET TRANSACTION ISOLATION LEVEL REPEATABLE READ');
    await sql('START TRANSACTION WITH CONSISTENT SNAPSHOT, READ ONLY');
    try{const proof=await snapshot(sql,ids);await sql('COMMIT');return proof;}
    catch(e){await sql('ROLLBACK');throw e;}
}
module.exports={snapshot,capture,compare};
