'use strict';
// 패키지 루트에는 각 버전의 Shared/Protocol, WebClient, Run/bin, DB 스키마가 포함되어야 한다.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto');
const assert=require('node:assert/strict');
const digest=bytes=>crypto.createHash('sha256').update(bytes).digest('hex');
const requiredTables=['characters','inventory','character_roster','character_mail','character_quest','character_friend',
    'zone_rollout','zone_fleet','zone_fleet_group','zone_pressure','zone_flow','zone_transfer','zone_lease','zone_release','zone_entry_cancel',
    'zone_member','zone_cohort','zone_compat','zone_operation','zone_boss_respawn','zone_runtime','zone_cycle','zone_affinity','zone_cargo'];
async function schema(sql){
    const columns=await sql('SELECT table_name tbl,column_name col,column_type typ,is_nullable nullable,column_default def,extra flags '+
        'FROM information_schema.columns WHERE table_schema=DATABASE() ORDER BY table_name,ordinal_position');
    const indexes=await sql('SELECT table_name tbl,index_name idx,non_unique dup,column_name col,seq_in_index pos '+
        'FROM information_schema.statistics WHERE table_schema=DATABASE() ORDER BY table_name,index_name,seq_in_index');
    for(const tbl of requiredTables)assert(columns.some(c=>c.tbl===tbl),'필수 테이블 누락 '+tbl);
    assert(columns.some(c=>c.tbl==='inventory' && c.col==='enhance'),'inventory.enhance 누락');
    assert(indexes.some(x=>x.tbl==='zone_lease' && x.col==='account_id' && !x.dup &&
        indexes.filter(y=>y.tbl===x.tbl&&y.idx===x.idx).length===1),'계정 유일 제약 누락');
    return digest(JSON.stringify([columns,indexes]));
}
function manifest(root,bin=path.join(root,'Run','bin'),config='MMOServerConfig.ini'){
    assert(/^[a-zA-Z0-9_.-]+[.]ini$/.test(config),'설정 파일 이름 확인');
    const read=p=>fs.readFileSync(p,'utf8').replace(/^\uFEFF/,'').replaceAll('\r\n','\n');
    const files=names=>Object.fromEntries(names.sort().map(n=>[n,digest(read(path.join(root,n)))]));
    const packets=files(['Shared/Protocol/Protocol.h','Shared/Protocol/ServerLinkProtocol.h',
        'Shared/Protocol/CharacterProtocol.h','Shared/Protocol/UpdateWire.h','Shared/Protocol/AccountProtocol.h',
        'WebClient/proto.js','WebClient/proto-lobby.js']);
    const storage=files(['MMOServer/MMOServer/DB/schema.sql','AccountServer/DB/schema.sql']);
    const tables={},heal={};
    const list=fs.readdirSync(bin).filter(f=>f.endsWith('.csv')).sort();
    for(const key of ['ItemTable.csv','MapTable.csv','SkillTable.csv','QuestTable.csv','SpawnRegion.csv'])
        assert(list.includes(key),'게임 표 누락 '+key);
    for(const file of list){
        const lines=read(path.join(bin,file)).split('\n').filter(s=>s.trim()&&!s.startsWith('#'));
        assert(lines.length>1,'빈 표 '+file);
        if(file==='ItemTable.csv'){
            assert.equal(lines[0].split(',')[4],'healHp');
            for(let i=1;i<lines.length;i++){
                const row=lines[i].split(',');
                assert(/^\d+$/.test(row[0]) && !Object.hasOwn(heal,row[0]),'아이템 번호 오류');
                if(row[2]==='use' && /^[1-9]\d*$/.test(row[4])){
                    heal[row[0]]=Number(row[4]);row[4]='HP';lines[i]=row.join(',');
                }
            }
        }
        tables[file]=digest(lines.join('\n'));
    }
    const fileHash=name=>digest(fs.readFileSync(path.join(bin,name)));
    const bundle=names=>digest(names.sort().map(name=>name+'\n'+fileHash(name)+'\n').join(''));
    return {binary:fileHash('MMOServer.exe'),data:bundle(list),settings:bundle([config,'ServerLink.ini']),packets,storage,tables,heal};
}
function compare(old,next,allowedHeal={}){
    for(const key of ['packets','storage','tables']){
        assert(Object.keys(old[key]).length && Object.keys(next[key]).length,key+' empty');
        assert.deepEqual(next[key],old[key],key+' incompatible');
    }
    for(const k of Object.keys(allowedHeal)){
        assert(Object.hasOwn(old.heal,k) && Number.isSafeInteger(allowedHeal[k]) && allowedHeal[k]>0,'invalid potion');
    }
    assert.deepEqual(next.heal,{...old.heal,...allowedHeal},'item effect incompatible');
    for(const m of [old,next])assert(/^[a-f0-9]{64}$/.test(m.binary),'missing binary');
    assert.notEqual(next.binary,old.binary,'same binary');
    // 포트와 존 번호는 슬롯마다 다르다. 실제 설정은 각 기동과 대조하고 확대에는 공통 파일만 쓴다.
    const shared=({binary,data,packets,storage,tables,heal})=>({binary,data,packets,storage,tables,heal});
    return digest(JSON.stringify([shared(old),shared(next)]));
}
async function verify(sql,phase,old,next,expectedSchema,allowedHeal={}){
    assert.equal(phase.phase,0,'준비 단계에서만 검사합니다.');
    const probe=await sql(`SELECT x.char_id FROM zone_release x JOIN character_roster c ON c.character_id=x.char_id
        WHERE x.deployment=? AND c.account_id=? AND x.boot=? AND x.wave=0 AND c.deleted_at IS NULL
        GROUP BY x.char_id HAVING COUNT(DISTINCT x.owner_seq)>=2 LIMIT 1`,[phase.id,phase.probe_id,phase.target_boot]);
    assert(probe.length,'시험 계정 재입장 확인 필요');
    const signature=compare(old,next,allowedHeal);
    assert.equal(await schema(sql),expectedSchema,'DB 계약 불일치');
    const hosts=await sql('SELECT * FROM zone_runtime WHERE deployment=? AND boot IN (?,?)',
        [phase.id,phase.source_boot,phase.target_boot]);
    for(const [role,packageInfo] of [['source',old],['target',next]]){
        const active=hosts.find(h=>h.node===phase[role+'_id'] && h.boot===phase[role+'_boot'] &&
            h.build===phase[role+'_build']);
        assert(active && active.executable===packageInfo.binary && active.tables_digest===packageInfo.data &&
            active.settings===packageInfo.settings,'기동된 실행본·표·설정 불일치');
    }
    const result=await sql('UPDATE zone_fleet_group g JOIN zone_rollout r ON g.deployment=r.id '+
        'JOIN zone_fleet f ON g.fleet=f.id SET r.verified=r.target_boot,g.compatible_boot=r.target_boot,g.approved_boot=0 '+
        'WHERE r.id=? AND r.revision=? AND r.source_boot=? AND r.target_boot=? AND r.probe_id=? '+
        'AND r.phase=0 AND r.command_name=\'\' AND f.halted=0 AND g.approved_boot<>r.target_boot',
        [phase.id,phase.revision,phase.source_boot,phase.target_boot,phase.probe_id]);
    // 한 묶음의 준비 행과 승인 행을 함께 갱신한다. 재확인은 값이 같은 행을 제외할 수 있다.
    assert(result.affectedRows===1 || result.affectedRows===2,'오래된 호환 검사');
    await sql('REPLACE INTO zone_compat(deployment,source_boot,target_boot,binary_pair,storage_contract) VALUES (?,?,?,?,?)',
        [phase.id,phase.source_boot,phase.target_boot,signature,expectedSchema]);
    return {signature,schema:expectedSchema,source:old.binary,target:next.binary,boot:phase.target_boot};
}
module.exports={manifest,compare,schema,verify,digest};
