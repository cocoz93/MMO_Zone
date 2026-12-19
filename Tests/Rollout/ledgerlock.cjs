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
    // 잠금으로 되돌린 저장은 일반 저장 재시도 주기보다 먼저 확정돼야 한다.
    t.moveTimeout=15000;
    await transfer(t,a,'z2');
    const [r]=await t.sql('SELECT stage,c.money FROM zone_transfer t JOIN characters c ON c.character_id=t.char_id WHERE t.deployment=?',[t.run]);
    assert.deepEqual(r,{stage:3,money:825});
    await until(async()=>!(await t.ops.snapshot()).blockers.length,'ready');
    await t.command('finish');
    console.log('verified temporary reservation lock');
}
async function metrics(t){
    const page=await (await fetch('http://127.0.0.1:'+t.monitors.z1+'/metrics')).text();
    const metric=k=>{
        const line=page.split('\n').find(x=>x.startsWith('mmo_db_'+k+'_total '));
        assert(line,k);return Number(line.split(' ')[1]);
    };
    return {retry:metric('save_retry'),failed:metric('failed'),reconnect:metric('save_retried')};
}
async function mailLock(t){
    const {sql,urls}=t;
    const sender=await lobby(urls,t.routed[0]),receiver=await lobby(urls,t.routed[1]);
    const [row]=await sql('SELECT name FROM character_roster WHERE character_id=?',[receiver.id]);
    receiver.c.close();
    await sql('UPDATE characters SET map_id=0,x=67,y=40,hp=-1,mp=-1,money=1000 WHERE character_id=?',[sender.id]);
    await sql('INSERT INTO inventory(character_id,slot,item_id,count) VALUES (?,100,1,6)',[sender.id]);
    const g=await enter(await sender.select(),urls.z1);
    t.users.push(g);await g.take(1030);
    const before=await metrics(t);
    const mail=()=>sql('SELECT money FROM character_mail WHERE character_id=?',[receiver.id]);
    await lock(t,'zone_rollout',async waits=>{
        g.send(P.enc.mailSend(row.name,'검증','잠금 중 발송',200,[{slot:100,count:1,itemId:1}]));
        const start=performance.now();
        while(performance.now()-start<6900){
            assert(!(await waits()).some(x=>x.stmt?.includes('zone_fleet_group')),'mail worker blocked on receiving group');
            await delay(100);
        }
        assert.deepEqual(await mail(),[]);
        const current=await metrics(t);
        assert(current.failed>before.failed && current.retry>before.retry,'no rolled back mail retries');
        assert.equal(current.reconnect,before.reconnect);
        assert(!g.messages.some(p=>p.type===1091 && p.actionName==='SEND'));
    });
    const released=performance.now();
    const reply=await g.take(1091,4000);
    assert.equal(reply.actionName,'SEND');assert.equal(reply.resultName,'OK');
    assert.deepEqual(await mail(),[{money:200}]);
    const [bag]=await sql('SELECT count FROM inventory WHERE character_id=? AND slot=100',[sender.id]);
    assert.equal(bag.count,5);
    const after=await metrics(t);
    assert.equal(after.reconnect,before.reconnect);
    assert.equal((await t.row()).phase,0);
    console.log('verified once-only mail, retries without DB reconnect',after,'after unlock ms',Math.round(performance.now()-released));
}
async function globalWrite(t){
    t.launch('z3','MMO',3,1);t.target();t.launch('z4','MMO',4,2);
    await t.synced();
    await until(async()=> (await t.sql('SELECT COUNT(*) n FROM zone_member WHERE deployment=? AND (node NOT IN(-1,-2) OR synced=3)',[t.other]))[0].n===5,'B online');
    if(mode==='maillock')return mailLock(t);
    const old=await lobby(t.urls,t.routed[0]);
    await t.sql('UPDATE characters SET map_id=0,x=42,y=40,level=50,job=2,hp=800,money=332 WHERE character_id=?',[old.id]);
    await t.sql('INSERT INTO inventory(character_id,slot,item_id,count) VALUES (?,100,1,6)',[old.id]);
    const g=await enter(await old.select(),t.urls.z1);
    t.users.push(g);await g.take(1030);
    const client=await socket(t.urls.account,L);
    t.users.push(client);
    const short=mode==='shortlock',before=await metrics(t);
    await lock(t,'zone_fleet',async ()=>{
        const start=performance.now();
        client.send(L.enc.accountLogin(name()));
        g.send(P.enc.useItem(100,1));
        const changed=await g.take(1031);assert.equal(changed.count,5);
        g.close();
        if(short)await delay(Math.max(0,165-(performance.now()-start)));
        else{
            assert.equal((await client.take(2001,4000)).result,'DB_FAIL');
            await delay(20000);
        }
        assert.equal((await t.sql('SELECT count FROM inventory WHERE character_id=? AND slot=100',[g.id]))[0].count,6);
        assert.equal((await t.sql('SELECT node FROM zone_lease WHERE char_id=?',[g.id]))[0].node,1);
        assert((await metrics(t)).failed>before.failed,'no write encountered the held row');
        console.log('verified no unguarded commit');
    });
    const unlocked=performance.now();
    if(short)assert.equal((await client.take(2001,4000)).result,'OK');
    const status=await t.sql('SELECT halted FROM zone_fleet WHERE id=?',[t.run]);
    const phases=await t.sql('SELECT phase FROM zone_rollout WHERE id IN (?,?)',[t.run,t.other]);
    console.log('fleet status',status,phases);
    assert.deepEqual(status,[{halted:0}]);
    assert(phases.length===2 && phases.every(p=>p.phase===0));
    await until(async()=>!(await t.sql('SELECT 1 FROM zone_lease WHERE char_id=?',[g.id])).length,'saved after contention',4000);
    console.log('logout saved after unlock ms',Math.round(performance.now()-unlocked));
    assert((await metrics(t)).retry>before.retry);
    const [bag]=await t.sql('SELECT count FROM inventory WHERE character_id=? AND slot=100',[g.id]);
    assert.equal(bag.count,5);
    const again=await enter(await (await lobby(t.urls,old.user)).select(),t.urls.z1);
    t.users.push(again);
    assert((await again.take(1030)).entries.some(e=>e.slot===100 && e.count===5));
    console.log('verified fleet wait, save and login');
}
const fleet=['fleetlock','shortlock','maillock'].includes(mode);
lab(fleet?globalWrite:reservation,{fleet,route:fleet,drill:!fleet}).catch(e=>{console.error(e.stack);process.exitCode=1;});
