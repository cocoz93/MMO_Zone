'use strict';
const assert=require('node:assert/strict');
const {randomInt}=require('node:crypto');
const path=require('node:path');
const {operator,sample,capture}=require('./approval.cjs');
const {manifest,schema,verify}=require('../../Tools/Rollout/compat.cjs');
const {until,P}=require('./client.cjs');
const {notice,transfer}=require('./moves.cjs');

async function consume(g,amount,left){
    const bag=await g.take(1030);
    assert(bag.entries.some(e=>e.slot===100 && e.itemId===1 && e.count===left+1));
    g.send(P.enc.useItem(100,1));
    const hp=await until(()=>g.messages.find(p=>p.type===1027 && p.actorId===g.me.playerId && p.hp!==g.me.hp),'hp increase');
    const slot=await g.take(1031);
    assert.equal(hp.hp-g.me.hp,amount);
    assert.equal(slot.slot,100);
    assert.equal(slot.count,left);
    console.log('verified live potion',g.me.hp,hp.hp,left);
    g.me.hp=hp.hp; // 다음 이전 검사는 마지막으로 서버에서 받은 체력과 대조한다.
}

async function cycle(t,{a,b,arrived,pair,join,cmd,synced,approve}){
    const {sql,run,other}=t;
    const root=path.resolve(__dirname,'../..');
    const kit=name=>manifest(root,path.join(t.base,'hosts','fleet',name));
    const revision=await a.read();
    const begin=(ops,r,boot)=>ops.command('next',r.revision,operator('다음 버전 배포',{boot,build:3}));
    await assert.rejects(begin(a,revision,revision.source_boot),/기동 번호/);
    // 다른 묶음의 완료 기록만 남고 프로세스가 아직 종료하지 않은 순간을 재현한다.
    const retiring='zone.'+other+'.3';
    assert.equal((await sql('SELECT GET_LOCK(?,0) ok',[retiring]))[0].ok,1);
    try{
        await assert.rejects(begin(a,revision,randomInt(1,2**44)),/구버전 종료 대기/);
        assert.equal((await a.read()).revision,revision.revision);
    }finally{await sql('SELECT RELEASE_LOCK(?)',[retiring]);}
    console.log('verified remaining V1 lock blocks V3');
    const prepare=async(ops,probe,key,reference,refKey,refId,guests)=>{
        const r=await ops.read();
        const boot=randomInt(1,2**44);
        const old=kit('z'+r.target_id);
        await until(async()=>{
            const s=await ops.snapshot();
            return s.nodes.filter(n=>n.node!==r.source_id).every(n=>n.revision===r.revision && n.live);
        },'finish seen');
        const changed=await begin(ops,r,boot);
        assert.equal(changed.result,'prepared');
        assert.equal(changed.source_id,r.target_id);
        assert.equal(changed.active_id,r.target_id);
        assert.equal(changed.target_boot,boot);
        await assert.rejects(begin(ops,r,randomInt(1,2**44)),/오래된/);
        await until(async()=>{
            const s=await ops.snapshot();
            return s.nodes.length===4 && s.nodes.every(n=>n.live && n.revision===changed.revision);
        },'next staging');
        const target=t.replace(key,changed.target_id,boot);
        await synced(ops);
        assert.equal(target.exitCode,null);
        await cmd(ops,'switch','refused');
        const next=kit(key),live=await ops.read();
        const trial=await sample(t,join,probe,key,r.id);
        const ref=await sample(t,join,reference,refKey,refId);
        const db=await schema(sql);
        for(const field of ['binary','data','settings']){
            await assert.rejects(verify(sql,live,old,{...next,[field]:'f'.repeat(64)},db),/기동된/);
        }
        const evidence=await verify(sql,live,old,next,db);
        const candidate=r.id===run?trial:ref;
        await approve(ops,r.id===run?ref:trial,candidate,{signature:evidence.signature});
        await cmd(ops,'switch');await cmd(ops,'start');
        const nextGuests=await Promise.all(guests.map(async g=>{
            await notice(g,1);return transfer(t,g,key,false);
        }));
        await until(async()=>!(await ops.snapshot()).blockers.length,'V3 drain',15000);
        await cmd(ops,'finish');
        return nextGuests;
    };
    const [v3]=await prepare(a,t.probe,'z1',t.secondProbe,'z4',other,[arrived]);
    await until(()=>t.firstTarget.exitCode===0,'V2 stopped',20000);
    assert.equal(v3.me.hp,1200);
    await consume(v3,225,1);
    v3.close();
    await until(async()=>!(await sql('SELECT 1 FROM zone_lease WHERE char_id=?',[v3.id])).length,'V3 saved');
    const [saved]=await sql('SELECT c.hp,c.owner_seq,i.count FROM characters c JOIN inventory i USING(character_id) WHERE c.character_id=? AND slot=100',[v3.id]);
    assert.deepEqual(saved,{hp:1425,owner_seq:3,count:1});
    await prepare(b,t.secondProbe,'z3',t.probe,'z1',run,pair);
    const report=await capture(t,'forward');
    assert(report.groups.every(g=>g.row.phase===5 && g.row.target_build===3 && !g.audit.problems.length));
    assert(t.common.every(p=>p.exitCode===null && !p.signalCode));
    const rows=await sql('SELECT char_id,COUNT(*) n,SUM(verified) ok FROM zone_cargo WHERE deployment IN (?,?) GROUP BY char_id',[run,other]);
    assert(rows.length===3 && rows.every(x=>x.n===2 && +x.ok===2));
    console.log('verified V1 V2 V3, both groups, 6 receipts and same lobby processes');
}
module.exports={cycle,consume};
