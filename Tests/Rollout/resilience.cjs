'use strict';
const assert=require('node:assert/strict');
const mysql=require('mysql2/promise');
const {lab}=require('./lab.cjs');
const {ready}=require('./switch.cjs');
const {prepared,notice}=require('./moves.cjs');
const {until,delay,P,L,socket,lobby,enter}=require('./client.cjs');
const mode=process.argv[2];

async function hold(t,table,key,id,exercise){
    // 잠금과 운영 명령을 다른 연결로 보낸다. 같은 연결에 대기 확인을 보내면 시험기가 스스로 막힌다.
    const db=await mysql.createConnection({host:'127.0.0.1',port:Number(process.env.MYSQL_TCP_PORT),
        password:process.env.MYSQL_PWD,user:'root',database:table==='accounts'?'accountdb_test':'gamedb_test'});
    try{
        await db.beginTransaction();
        const ids=Array.isArray(id)?id:[id];
        const [locked]=await db.query('SELECT ?? FROM ?? WHERE ?? IN (?) FOR UPDATE',[key,table,key,ids]);
        assert.equal(locked.length,ids.length);
        const blocked=async()=> (await db.query(
            'SELECT DISTINCT w.requesting_thread_id FROM performance_schema.data_lock_waits w '+
            'JOIN performance_schema.data_locks b ON b.engine_lock_id=w.blocking_engine_lock_id '+
            'JOIN performance_schema.threads p ON p.thread_id=b.thread_id '+
            "WHERE p.processlist_id=CONNECTION_ID() AND b.object_schema=DATABASE() AND b.object_name=?",[table]))[0].length>=ids.length;
        await exercise(()=>until(blocked,'waiting for '+table,5000));
    }finally{
        await db.rollback();
        await db.end();
    }
}

async function resilience(t){
    const {run,command,sql,urls,synced,users,row,ops}=t;
    const leases=()=>sql('SELECT node,char_id,owner_seq FROM zone_lease WHERE deployment=? ORDER BY char_id',[run]);
    const moves=()=>sql('SELECT char_id,stage FROM zone_transfer WHERE deployment=? ORDER BY char_id',[run]);
    const start=async()=>{
        const target=await ready(t);
        await command('switch');await synced();await command('start');await synced();
        return target;
    };
    const finish=async()=>{
        await until(async()=>!(await ops.snapshot()).blockers.length,'drain',15000);
        await command('finish');await until(()=>t.old.exitCode===0,'source stop',20000);
    };
    if(mode==='crashstage'||mode==='crashdone'){
        const staged=mode==='crashstage';
        const processToStop=staged?t.old:await start();
        const g=await prepared(t,staged?'z1':'z2');
        if(staged)await ready(t);else await finish();
        await until(async()=> (await leases()).length===1,'only active character');
        const before=await leases();
        assert.equal(String(before[0].char_id),String(g.id));
        assert.equal((await row()).phase,staged?0:5);
        assert(processToStop.kill());
        await until(()=>processToStop.exitCode!==null || !!processToStop.signalCode,'stopped');
        await until(async()=> (await row()).phase===4,'lost active zone',5200);
        const next=t.launch(staged?'z1':'z2','MMO',staged?1:2);
        await until(()=>next.exitCode!==null,'restart refused',15000);
        assert.notEqual(next.exitCode,0);
        assert.equal((await row()).phase,4);
        await assert.rejects(ops.command('resume',(await row()).revision));
        assert.deepEqual(await leases(),before);
        console.log('verified',mode,'emergency and restart refused');return;
    }
    if(mode==='parallelclaim'){
        await ready(t);
        const a=await (await lobby(urls)).select();
        await command('switch');await synced();
        const b=await (await lobby(urls)).select();
        assert.deepEqual([a.zoneWs,b.zoneWs],[urls.z1,urls.z2]);
        const games=await Promise.all([a,b].map(ticket=>socket(ticket.zoneWs,P)));
        users.push(...games);
        // 두 존 모두 빈 소유권 행을 조회한 뒤 INSERT의 명부 읽기에서 대기시킨다.
        await hold(t,'character_roster','character_id',[a.id,b.id],async waiting=>{
            games[0].send(P.enc.enterGame(0,a.enterCode));
            games[1].send(P.enc.enterGame(0,b.enterCode));
            await waiting();
        });
        await Promise.all(games.map(g=>g.take(1004)));
        assert.deepEqual((await leases()).map(x=>[String(x.char_id),x.node]),[[String(a.id),1],[String(b.id),2]]);
        console.log('verified',mode,'simultaneous first entry on both zones');return;
    }
    if(mode==='admit'){
        await start();
        await until(async()=>!(await ops.snapshot()).blockers.length,'empty');
        const l=await lobby(urls),ticket=await l.select();
        assert.equal(ticket.zoneWs,urls.z2);
        await until(async()=> (await t.members()).some(n=>n.node===2 && n.tickets>0),'new ticket on target');
        await delay(550);
        const snap=await ops.snapshot();
        assert.equal(snap.nodes.find(n=>n.node===-1).work,0);
        assert.deepEqual(snap.blockers,[]);
        await finish();
        const g=await enter(ticket,urls.z2);users.push(g);
        assert.equal((await leases()).filter(l=>l.node===2).length,1);
        console.log('verified',mode,'target ticket works after finish');return;
    }
    if(mode==='reauth'){
        const pair=[await prepared(t),await prepared(t)];
        await start();
        await Promise.all(pair.map(async(g,i)=>{
            await notice(g,1);await notice(g,2);
            const q=await g.take(1096);g.close();
            if(i===1){
                const d=await enter({...q,id:g.id,zoneWs:q.wsAddr},urls.z2);users.push(d);
                assert.equal((await d.take(P.MSG.S2C_UPDATE)).kind,3);d.close();
            }
        }));
        await until(async()=> (await moves()).some(x=>x.stage===2) && !(await leases()).some(x=>x.node===2),'interrupted arrival');
        assert.deepEqual((await moves()).map(x=>x.stage),[1,2]);
        await command('finish','refused');await synced();
        const other=await lobby(urls);other.c.send(L.enc.charSelect(pair[0].id));
        assert.equal((await other.c.take(2110)).result,'NOT_MINE');other.c.close();
        await delay(2300);
        for(const g of pair){
            const p=await lobby(urls,g.user);
            assert.equal(p.id,g.id);
            const grant=await p.select();
            const newKey=await p.c.take(2112);assert.equal(newKey.id,g.id);
            const b=await enter(grant,urls.z2);users.push(b);
            const first=await b.take(P.MSG.S2C_UPDATE);assert.equal(first.kind,3);
            // 실제로 인수한 착지 세션이 있을 때는 같은 계정도 두 번째 입장권을 받지 못한다.
            await (await lobby(urls,g.user)).select('BUSY');
            b.send(P.enc.updateReply(3,first.wave));await notice(b,4);
        }
        assert.deepEqual((await leases()).map(x=>[x.node,x.owner_seq]),[[2,2],[2,3]]);
        assert.deepEqual((await moves()).map(x=>x.stage),[3,3]);
        await finish();
        console.log('verified',mode,'both stages, rejected wrong account and duplicate');return;
    }
    if(mode==='lockpause'||mode==='lockauto'){
        await start();
        const l=await lobby(urls),ticket=await l.select();
        const g=await socket(urls.z2,P);users.push(g);
        await hold(t,'characters','character_id',l.id,async waiting=>{
            g.send(P.enc.enterGame(0,ticket.enterCode));
            await waiting();
            if(mode==='lockpause')await command('pause');
            else{
                // 느린 출발지 지표를 넣되 작업자가 실제로 배포 행을 잠그는 경로는 그대로 둔다.
                await until(async()=>{
                    await sql('UPDATE zone_member SET slow=1 WHERE deployment=? AND node=1',[run]);
                    return (await row()).phase!==2;
                },'auto pause',5000);
            }
            assert.equal((await row()).phase,3);
            await delay(8000);
            assert.equal((await row()).phase,3);
        });
        await g.take(1004);await synced();
        await command('resume');await synced();await finish();
        console.log('verified',mode,'pause while load blocked, resume and finish');return;
    }
    if(mode==='holdfriend'){
        const g=await prepared(t),peer=await prepared(t);
        await ready(t);
        const [who]=await sql('SELECT name FROM character_roster WHERE character_id=?',[peer.id]);
        assert.deepEqual((await g.take(P.MSG.S2C_FRIEND_LIST)).rows,[]);
        g.send(P.enc.friendAdd(who.name));
        assert.equal((await g.take(P.MSG.S2C_FRIEND_UPDATE)).changeName,'ADDED');
        const active=async()=> (await sql('SELECT active FROM character_friend WHERE character_id=? AND friend_id=?',[g.id,peer.id]))[0].active;
        assert.equal(await active(),1);
        await hold(t,'character_friend','character_id',g.id,async waiting=>{
            g.send(P.enc.friendRemove(who.name));
            await waiting();
            await command('emergency','emergency');await notice(g,6);
            assert.equal((await row()).phase,4);
        });
        await delay(1200);
        assert.equal(await active(),1);
        console.log('verified friend packets and no pending removal after emergency');
        return;
    }
    assert(['holdread','holderase','holdroster','holdaccount'].includes(mode));
    const g=await prepared(t);await ready(t);
    const roster=mode==='holdroster',account=mode==='holdaccount';
    const l=roster||account?await lobby(urls):null;
    if(l)users.push(l.c);
    const key=roster?l.id:account?(await sql('SELECT account_id FROM character_roster WHERE character_id=?',[l.id]))[0].account_id:
        (await sql("INSERT INTO character_mail(character_id,title,body,expires_at) VALUES(?,'test','test',NOW()+INTERVAL 2 DAY)",[g.id])).insertId;
    if(!l){g.send(P.enc.mailList(0));assert.equal(+(await g.take(1089)).lines[0].mailId,key);}
    const flags=async()=> (await sql(roster?'SELECT deleted_at IS NOT NULL erased FROM character_roster WHERE character_id=?':
        account?'SELECT last_login_at stamp FROM accountdb_test.accounts WHERE account_id=?':
        'SELECT read_at IS NOT NULL marked,deleted_at IS NOT NULL erased FROM character_mail WHERE mail_id=?',[key]))[0];
    const before=await flags();assert(before);
    const send=account?await socket(urls.account,L):null;
    if(send)users.push(send);
    await hold(t,roster?'character_roster':account?'accounts':'character_mail',roster?'character_id':account?'account_id':'mail_id',key,async waiting=>{
        if(roster)l.c.send(L.enc.charDelete(key));
        else if(account)send.send(L.enc.accountLogin(l.user));
        else g.send(mode==='holdread'?P.enc.mailRead(0,key):P.enc.mailDelete(0,key));
        await waiting();
        await command('emergency','emergency');await notice(g,6);
        assert.equal((await row()).phase,4);
        assert.deepEqual(await flags(),before);
    });
    await delay(1200);
    assert.equal((await row()).phase,4);
    assert.deepEqual(await flags(),before);
    console.log('verified',mode,'no write after emergency');
}
lab(resilience,mode==='reauth'?{ttl:2}:{}).catch(e=>{console.error(e.stack);process.exitCode=1;});
