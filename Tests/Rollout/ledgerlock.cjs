'use strict';
const assert=require('node:assert/strict');
const mysql=require('mysql2/promise');
const {lab}=require('./lab.cjs');
const {ready}=require('./switch.cjs');
const {prepared,notice,transfer}=require('./moves.cjs');
const {until,delay,name,lobby,enter,P,L,socket}=require('./client.cjs');
const mode=process.argv[2];
async function lock(t,table,action){
    const db=await mysql.createConnection({host:'127.0.0.1',port:Number(process.env.MYSQL_TCP_PORT),
        password:process.env.MYSQL_PWD,user:'root',database:'gamedb_test'});
    try{
        await db.beginTransaction();
        const [rows]=await db.query('SELECT id FROM ?? WHERE id=? FOR UPDATE',[table,t.run]);
        assert.equal(rows.length,1);
        const start=performance.now();
        const waits=async()=> (await db.query(
            'SELECT DISTINCT p.processlist_info stmt FROM performance_schema.data_lock_waits w '+
            'JOIN performance_schema.data_locks b ON b.engine_lock_id=w.blocking_engine_lock_id '+
            'JOIN performance_schema.threads p ON p.thread_id=w.requesting_thread_id '+
            'JOIN performance_schema.threads s ON s.thread_id=b.thread_id '+
            'WHERE s.processlist_id=CONNECTION_ID() AND b.object_schema=DATABASE() AND b.object_name=?',[table]))[0];
        await action(waits);
        console.log('held',table,Math.round(performance.now()-start));
    }finally{await db.rollback();await db.end();}
}
async function reservation(t){
    const a=await prepared(t,'z1','map_id=0,x=41,y=42,money=825');
    await ready(t);
    await t.command('switch');await t.synced();await t.command('start');
    await notice(a,1);
    await lock(t,'zone_rollout',async waits=>{
        await until(async()=> (await waits()).some(x=>x.stmt?.includes('INSERT INTO zone_transfer')),'reservation blocked',7000);
        console.log('observed waiting INSERT INTO zone_transfer');
        if(mode==='reservestall'){
            await until(async()=> (await t.members()).some(m=>m.node===1&&m.slow),'sustained contention signalled',14000);
            // 일시정지 명령도 같은 행을 갱신한다. 잠금을 푼 후에야 확정할 수 있다.
            await delay(750);
        }else await delay(2500);
    });
    await delay(850);
    console.log('phase after release',(await t.row()).phase);
    if(mode==='reservestall'){
        await until(async()=> (await t.row()).phase===3,'sustained contention paused');
        console.log('verified sustained contention paused');
        await until(async()=> (await t.members()).every(m=>!m.slow),'lock cleared');
        await t.synced();await t.command('resume');await t.synced();
    }
    assert.equal((await t.row()).phase,2,'temporary ledger lock should not trigger emergency');
    // 최종 쓰기 확인과 겹친 저장은 RetrySec(60초)에 다시 처리된다.
    t.moveTimeout=85000;
    await transfer(t,a,'z2');
    const [r]=await t.sql('SELECT stage,c.money FROM zone_transfer t JOIN characters c ON c.character_id=t.char_id WHERE t.deployment=?',[t.run]);
    assert.deepEqual(r,{stage:3,money:825});
    await until(async()=>!(await t.ops.snapshot()).blockers.length,'ready');
    await t.command('finish');
    console.log('verified temporary reservation lock');
}
async function globalWrite(t){
    t.launch('z3','MMO',3,1);t.target();t.launch('z4','MMO',4,2);
    await t.synced();
    await until(async()=> (await t.sql('SELECT COUNT(*) n FROM zone_member WHERE deployment=? AND (node NOT IN(-1,-2) OR synced=3)',[t.other]))[0].n===5,'B online');
    const old=await lobby(t.urls,t.routed[0]);
    await t.sql('UPDATE characters SET map_id=0,x=42,y=40,level=50,job=2,hp=800,money=332 WHERE character_id=?',[old.id]);
    await t.sql('INSERT INTO inventory(character_id,slot,item_id,count) VALUES (?,100,1,6)',[old.id]);
    const g=await enter(await old.select(),t.urls.z1);
    t.users.push(g);await g.take(1030);
    const client=await socket(t.urls.account,L);
    t.users.push(client);
    await lock(t,'zone_fleet',async ()=>{
        client.send(L.enc.accountLogin(name()));
        g.send(P.enc.useItem(100,1));
        const changed=await g.take(1031);assert.equal(changed.count,5);
        g.close();
        assert.equal((await client.take(2001,4000)).result,'DB_FAIL');
        await delay(20000);
        assert.equal((await t.sql('SELECT count FROM inventory WHERE character_id=? AND slot=100',[g.id]))[0].count,6);
        assert.equal((await t.sql('SELECT node FROM zone_lease WHERE char_id=?',[g.id]))[0].node,1);
        console.log('verified blocked login and no unguarded commit');
    });
    await delay(1600);
    const status=await t.sql('SELECT halted FROM zone_fleet WHERE id=?',[t.run]);
    const phases=await t.sql('SELECT phase FROM zone_rollout WHERE id IN (?,?)',[t.run,t.other]);
    console.log('fleet status',status,phases);
    assert.deepEqual(status,[{halted:0}]);
    assert(phases.length===2 && phases.every(p=>p.phase===0));
    await until(async()=>!(await t.sql('SELECT 1 FROM zone_lease WHERE char_id=?',[g.id])).length,'saved after contention',80000);
    const [bag]=await t.sql('SELECT count FROM inventory WHERE character_id=? AND slot=100',[g.id]);
    assert.equal(bag.count,5);
    const again=await enter(await (await lobby(t.urls,old.user)).select(),t.urls.z1);
    t.users.push(again);
    assert((await again.take(1030)).entries.some(e=>e.slot===100 && e.count===5));
    console.log('verified fleet wait, save and login');
}
const fleet=mode==='fleetlock';
lab(fleet?globalWrite:reservation,{fleet,route:fleet,drill:!fleet}).catch(e=>{console.error(e.stack);process.exitCode=1;});
