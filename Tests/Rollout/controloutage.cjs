'use strict';
const assert=require('node:assert/strict');
const fs=require('node:fs'),path=require('node:path');
const {lab}=require('./lab.cjs');
const {ready}=require('./switch.cjs');
const {prepared,notice}=require('./moves.cjs');
const {until,delay}=require('./client.cjs');

const fleet=process.argv[2]==='fleetoutage';
async function controlOutage(t){
    const {run,other,sql}=t;
    const ids=fleet?[run,other]:[run];
    const roles=['account','character','world','z1','z2'];
    const players=[];
    if(fleet){
        roles.push('z3','z4');
        t.launch('z3','MMO',3,1);
        t.target();
        t.launch('z4','MMO',4,2);
        await until(async()=> (await sql('SELECT COUNT(*) n FROM zone_member WHERE deployment=? AND (node NOT IN(-1,-2) OR synced=3)',[other]))[0].n===5,'second group');
    }else{
        players.push(await prepared(t,'z1'));
        await ready(t);
        await t.command('switch');await t.synced();
        players.push(await prepared(t,'z2'));
        await t.command('start');
        await notice(players[0],1);
    }
    await t.synced();
    const read=()=>sql('SELECT id,phase,revision,target_boot FROM zone_rollout WHERE id IN (?) ORDER BY id',[ids]);
    const owners=()=>sql('SELECT char_id,node,owner_seq FROM zone_lease WHERE deployment IN (?) ORDER BY char_id',[ids]);
    const before=await read(),leases=await owners();
    assert.equal(before.length,ids.length);
    assert.equal(leases.length,players.length);
    assert.equal(before[0].phase,fleet?0:2);

    // 전용 시험 DB의 이번 배포에만 3초 소켓 제한을 넘는 지연을 준다.
    assert(ids.every(Number.isSafeInteger));
    const trigger='delay_member_'+run;
    await sql('CREATE TRIGGER '+trigger+' BEFORE INSERT ON zone_member FOR EACH ROW BEGIN '+
        'IF NEW.deployment IN ('+ids.join(',')+') THEN DO SLEEP(4); END IF; END');
    try{
        await until(async()=> (await sql("SELECT COUNT(*) n FROM zone_member m JOIN information_schema.processlist p "+
            "ON p.ID=IS_USED_LOCK(CONCAT('zone.',m.deployment,'.',m.node)) "+
            "WHERE m.deployment IN (?) AND p.STATE='User sleep'",[ids]))[0].n===5*ids.length,'all control writes delayed',2500);
        // 같은 번호로 다음 기동본이 들어오면 이전 연결의 점검 요청을 거부해야 한다.
        if(!fleet)await sql('UPDATE zone_rollout SET target_boot=target_boot+1 WHERE id=?',[run]);
        await Promise.all(players.map(p=>notice(p,6)));
        await until(()=>roles.every(k=>fs.existsSync(path.join(t.dir,k,'maintenance-'+run+'.hold'))),'local holds');
    }finally{
        await sql('DROP TRIGGER '+trigger);
    }
    const logs=role=>fs.readFileSync(path.join(t.dir,role+'.log'),'utf8');
    if(!fleet){
        await until(()=>roles.every(k=>logs(k).includes('reason=deployment_mismatch')),'refused stale boot');
        assert.deepEqual(await read(),[{...before[0],target_boot:before[0].target_boot+1}],'changed boot was overwritten');
        await sql('UPDATE zone_rollout SET target_boot=? WHERE id=?',[before[0].target_boot,run]);
    }
    await until(async()=> (await read()).every(r=>r.phase===4),'emergency persisted after DB recovery',10000);
    if(fleet)assert.equal((await sql('SELECT halted FROM zone_fleet WHERE id=?',[run]))[0].halted,1);
    // 모든 서버가 기록을 확인해야 한다. 한 서버만 성공해도 DB 행은 이미 점검 상태다.
    await until(()=>roles.every(role=>{
        const owned=role.startsWith('z')?[Number(role[1])<=2?run:other]:ids;
        const text=logs(role);
        return owned.every(id=>text.includes('emergency confirmed deployment='+id+' '));
    }),'all workers confirmed');
    for(const p of players)p.close();
    await delay(800);
    assert.deepEqual(await read(),before.map(r=>({...r,phase:4,revision:r.revision+1})));
    assert.deepEqual(await owners(),leases);
    assert.equal((await sql('SELECT COUNT(*) n FROM zone_transfer WHERE deployment IN (?)',[ids]))[0].n,0);
    console.log('verified control timeout, persistent hold and one emergency transition per group',ids.length);
}
lab(controlOutage,{fleet,drill:true}).catch(e=>{console.error(e.stack);process.exitCode=1;});
