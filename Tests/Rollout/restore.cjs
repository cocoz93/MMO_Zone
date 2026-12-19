'use strict';
const fs=require('node:fs'),path=require('node:path');
const assert=require('node:assert/strict');
const {lab}=require('./lab.cjs');
const {trade}=require('./trade.cjs');
const {notice}=require('./moves.cjs');
const {until,lobby,enter,P}=require('./client.cjs');
const {capture,snapshot,compare}=require('../../Tools/Rollout/reconcile.cjs');
const dir=path.resolve(process.env.ROLL_RESTORE_DIR);
assert.equal(path.dirname(dir),path.resolve(process.env.ROLL_TEST_DIR));
assert(/^restore-\d+$/.test(path.basename(dir)));
const file=name=>path.join(dir,name+'.json');
const read=name=>JSON.parse(fs.readFileSync(file(name),'utf8'));
const write=(name,obj)=>fs.writeFileSync(file(name),JSON.stringify(obj,null,2),{flag:'wx'});
async function seed(t){
    const {arrived}=await trade(t);
    await until(async()=>!(await t.ops.snapshot()).blockers.length,'settled');
    await t.command('emergency','emergency');
    await Promise.all(arrived.map(g=>notice(g,6)));
    const roles=['account','character','world','z1','z2'];
    const held=key=>fs.existsSync(path.join(t.dir,key,'maintenance-'+t.run+'.hold'));
    await until(()=>roles.every(held),'persistent maintenance');
    const before=await capture(t.sql,[t.run]);
    assert.deepEqual(before.issues,[]);
    assert.equal(before.books.zone_lease.count,4);
    assert.equal(before.books.zone_transfer.count,4);
    assert.equal(before.rows[0].phase,4);
    write('before',before);
    write('state',{run:t.run,users:arrived.map(g=>({id:String(g.id),user:g.user}))});
    if(t.old.exitCode===null)t.old.kill();
    await until(()=>t.old.exitCode!==null || t.old.signalCode,'source exit');
    const restart=t.launch('z1','MMO',1);
    await until(()=>restart.exitCode!==null,'blocked restart');
    assert.notEqual(restart.exitCode,0);
    assert(roles.every(held));
    console.log('verified 5 persistent holds, restart refused, 4 frozen owners');
}
if(process.argv[2]==='seed')lab(seed,{drill:true}).catch(e=>{console.error(e.stack);process.exitCode=1;});

async function verify(){
    const before=read('before'),{run,users}=read('state');
    assert.equal(users.length,4);
    const ids=users.map(g=>g.id);
    const port=Number(process.env.MYSQL_TCP_PORT);
    assert(port>1024 && port!==3306);
    const db=await require('mysql2/promise').createConnection({
        host:'127.0.0.1',port,user:'root',password:process.env.MYSQL_PWD,database:'gamedb_test'
    });
    const sql=async(q,a)=>(await db.query(q,a))[0];
    const blocked=[];
    try{
        const [info]=await sql('SELECT @@datadir d,@@port p,@@pid_file pid');
        assert.equal(info.p,port);
        assert.equal(path.resolve(info.d).toLowerCase(),path.join(dir,'data').toLowerCase());
        assert.equal(path.resolve(info.pid).toLowerCase(),path.join(dir,'pid').toLowerCase());
        const restored=await capture(sql,[run]);
        write('restored',restored);
        assert.deepEqual(compare(before,restored),{status:'review',characters:Object.keys(before.characters).length,reasons:[]});
        for(const [key,q,params] of [
            ['money','UPDATE characters SET money=money+1 WHERE character_id=?',[ids[0]]],
            ['bag','UPDATE inventory SET count=count+1 WHERE slot=100 AND character_id=?',[ids[0]]],
            ['warehouse','DELETE FROM inventory WHERE slot=500 AND character_id=?',[ids[0]]],
            ['quest','UPDATE character_quest SET progress1=progress1+1 WHERE character_id=? AND quest_id=1',[ids[0]]],
            ['reward','UPDATE characters SET room_lockouts=0x01020304 WHERE character_id=?',[ids[0]]],
            ['receipt','DELETE FROM zone_release WHERE deployment=? AND char_id=? AND wave<>0',[run,ids[0]]],
            ['owner','UPDATE zone_lease SET owner_seq=owner_seq+1 WHERE deployment=? AND char_id=?',[run,ids[0]]],
            ['pending','UPDATE zone_transfer SET stage=2 WHERE deployment=? AND char_id=?',[run,ids[0]]]
        ]){
            await sql('START TRANSACTION');
            try{
                assert.equal((await sql(q,params)).affectedRows,1);
                const result=compare(before,await snapshot(sql,[run]));
                assert.equal(result.status,'blocked',key);
                blocked.push(key);
            }finally{await sql('ROLLBACK');}
        }
        // 이 새로 복원한 시험 사본에서만 수동 정산 과정을 재현한다. 구 배포의 점검 표시를 해제하지 않는다.
        await sql('START TRANSACTION');
        const [r]=await sql('SELECT phase FROM zone_rollout WHERE id=? FOR UPDATE',[run]);
        assert.equal(r.phase,4);
        for(const key of [-3,-2,-1,1,2]){
            const [lock]=await sql('SELECT IS_USED_LOCK(?) used',['zone.'+run+'.'+key]);
            assert.equal(lock.used,null);
        }
        const owners=await sql('SELECT * FROM zone_lease WHERE deployment=? FOR UPDATE',[run]);
        assert.equal(owners.length,4);
        assert.deepEqual(owners.map(o=>String(o.char_id)).sort(),ids.slice().sort());
        assert.deepEqual(await snapshot(sql,[run]),before);
        write('held',owners);
        for(const o of owners){
            const changed=await sql('DELETE FROM zone_lease WHERE deployment=? AND char_id=? AND node=? AND boot=? AND owner_seq=?',
                [run,o.char_id,o.node,o.boot,o.owner_seq]);
            assert.equal(changed.affectedRows,1);
        }
        await sql('COMMIT');
        console.log('verified restored journals and blocked',blocked.join(','));
    }finally{await db.end();}
    await lab(async t=>{
        for(const [i,{user,id}] of users.entries()){
            const login=await lobby(t.urls,user);
            assert.equal(String(login.id),id);
            const g=await enter(await login.select(),t.urls.z1);
            t.users.push(g);
            const [row]=await t.sql('SELECT money,owner_zone FROM characters WHERE character_id=?',[id]);
            assert.equal(row.money,[520,130,88,88][i]);
            assert.equal(row.owner_zone,1);
            if(i<2){
                const q=await g.take(P.MSG.S2C_QUEST_STATE);
                assert.equal(q.questId,1);assert.equal(q.progress[0],4);
                const bag=await g.take(P.MSG.S2C_INVENTORY);
                assert(bag.entries.some(e=>e.slot===100 && e.itemId===1 && e.count===[4,10][i]));
                const [store]=await t.sql('SELECT item_id,count FROM inventory WHERE character_id=? AND slot=500',[id]);
                assert.deepEqual(store,{item_id:3,count:9});
            }
        }
        for(const g of t.users)g.close();
        await until(async()=>!(await t.sql('SELECT char_id FROM zone_lease WHERE deployment=?',[t.run])).length,'signed out');
        assert.equal((await t.sql('SELECT phase FROM zone_rollout WHERE id=?',[run]))[0].phase,4);
        const [receipts]=await t.sql('SELECT COUNT(*) n FROM zone_release WHERE deployment=? AND wave<>0',[run]);
        assert.equal(receipts.n,4);
        const final=await t.sql('SELECT CAST(character_id AS CHAR) id,money FROM characters WHERE character_id IN (?)',[ids]);
        assert.deepEqual(ids.map(id=>final.find(r=>r.id===id).money),[520,130,88,88]);
        write('restore',{run,restoredAs:t.run,blocked,entered:users.length,receipts:receipts.n,oldPhase:4});
        console.log('verified reentry, trade balances, inventory, storage, quest and logout');
    },{drill:true,restore:true});
}
if(process.argv[2]==='verify')verify().catch(e=>{console.error(e.stack);process.exitCode=1;});
