'use strict';
const assert=require('node:assert/strict');
const fs=require('node:fs'),path=require('node:path');
const {lab}=require('./lab.cjs');
const {ready}=require('./switch.cjs');
const {notice}=require('./moves.cjs');
const {until,delay,lobby,enter,socket,P,L}=require('./client.cjs');
const mode=process.argv[2];
const dropDuringSave=mode==='dropfailed'||mode==='dropcommit';
const fault={dropfailed:'error:1',dropcommit:'commitlost:1',emergencysave:'delay:900'}[mode];
async function review(t){
    const {sql,run,urls,command,synced,users}=t;
    const login=t.seeded||await lobby(urls);
    const id=login.id;
    await sql('UPDATE characters SET x=42,y=40,map_id=0,hp=700,level=50,job=2,money=1999 WHERE character_id=?',[id]);
    await sql('INSERT INTO inventory(character_id,slot,item_id,count) VALUES(?,100,1,3)',[id]);
    const ticket=await login.select(),secret=await login.c.take(2112);
    const moves=()=>sql('SELECT stage,owner_seq FROM zone_transfer WHERE deployment=? AND char_id=?',[run,id]);
    const lease=()=>sql('SELECT node,owner_seq FROM zone_lease WHERE deployment=? AND char_id=?',[run,id]);
    const saved=()=>sql('SELECT wave,owner_seq FROM zone_release WHERE deployment=? AND char_id=?',[run,id]);
    const player=async()=> (await sql('SELECT owner_seq,owner_zone,money,hp,x,y FROM characters WHERE character_id=?',[id]))[0];
    const pending=async(zone='z1')=>{
        const data=await (await fetch('http://127.0.0.1:'+t.monitors[zone]+'/metrics')).text();
        const found=data.match(/^mmo_enter_pending (\d+)/m);assert(found);return +found[1];
    };
    const finish=async()=>{
        // 캐릭터 서버가 늦은 입장권을 만료시키는 기본 120초까지 실제로 기다린다.
        await until(async()=>!(await t.ops.snapshot()).blockers.length,'drain',mode==='lostenter'?130000:10000);
        await command('finish');await until(()=>t.old.exitCode===0,'source stopped',20000);
    };
    const releaseLock=async action=>{
        await sql('START TRANSACTION');
        try{
            await sql('SELECT owner_seq FROM characters WHERE character_id=? FOR UPDATE',[id]);
            await action();
        }finally{await sql('ROLLBACK');}
    };
    if(mode==='lostenter'){
        await ready(t);await command('switch');await synced();await command('start');await synced();
        const g=await socket(urls.z1,P);users.push(g);
        await releaseLock(async()=>{
            g.send(P.enc.enterGame(0,ticket.enterCode));
            await until(async()=>await pending()===1,'load pending');
            g.close();await until(async()=>await pending()===0,'disconnect during load');
        });
        await until(async()=> (await player()).owner_seq===1 && !(await lease()).length,'orphan cleanup');
        await delay(500);
        const snap=await t.ops.snapshot();
        console.log('orphan',snap.counts,snap.blockers);
        assert.equal(snap.counts.unknown,0,'no stranded cohort after pre-spawn disconnect');
        assert.equal(snap.counts.total,0);
        assert.equal((await saved()).length,0);
        assert.equal((await player()).money,1999);
        await command('finish','refused');await synced();
        assert.equal((await moves()).length,0);
        await finish();return;
    }
    const g=await enter(ticket,urls.z1);users.push(g);
    await ready(t);await command('switch');await synced();
    const before=await player();
    if(dropDuringSave || mode==='emergencysave'){
        g.send(P.enc.moveStart(2,g.me.x,g.me.y));await delay(200);
    }
    const state=await command('start');
    if(mode==='noack'){
        const p=await g.take(P.MSG.S2C_UPDATE);
        assert.equal(p.kind,1);assert.equal(p.deadline,state.deadline);
        await delay(Math.max(0,p.deadline-Date.now()+400));
        assert(g.messages.some(m=>m.type===P.MSG.S2C_UPDATE && m.kind===1),'retry missing');
        assert.equal((await moves()).length,0,'moved before final notice retry');
        const frozen=await notice(g,2,4200);
        const elapsed=Date.now()-p.deadline;
        console.log('silent client freeze after deadline',elapsed);
        assert.equal(frozen.wave,p.wave);assert(elapsed>=2000);
    }else await notice(g,1);
    const log=()=>fs.readFileSync(path.join(t.dir,'z1.log'),'utf8');
    if(mode==='emergencysave'){
        await notice(g,2);
        await until(()=>log().includes('[fault] trigger delay'),'delay injection');
        await command('emergency','emergency');
        await notice(g,6);
        await delay(1400);
        assert.deepEqual(await player(),before);
        assert.equal((await saved()).length,0);
        assert.equal((await moves())[0].stage,0);
        await assert.rejects(t.ops.command('resume',(await t.row()).revision));
        console.log('verified',mode,'no write after emergency');
        return;
    }
    async function retryTicket(){
        const retry=await socket(urls.character,L);
        retry.send(L.enc.recover(id,secret.key,state.announced));
        const reply=await retry.take(2110);retry.close();
        assert.equal(reply.result,'OK');
        return reply;
    }
    let grant;
    if(dropDuringSave){
        await releaseLock(async()=>{
            await notice(g,2);g.close();
            await until(()=>g.ws.readyState>1,'disconnect');await delay(310);
        });
        const expected=mode==='dropfailed'?'error':'commitlost';
        await until(()=>log().includes('[fault] trigger '+expected),'save injection');
        await delay(2300);
        console.log('disconnect during failed save',await moves(),await lease(),await saved());
        assert.equal((await moves())[0].stage,1,'final save did not recover');
        grant=await retryTicket();
    }else{
        if(mode!=='noack')await notice(g,2);
        const next=await g.take(1096);
        grant={zoneWs:next.wsAddr,enterCode:next.enterCode};
        g.close();
    }
    if(mode==='losttarget'){
        const stalled=await socket(urls.z2,P);users.push(stalled);
        await releaseLock(async()=>{
            stalled.send(P.enc.enterGame(0,grant.enterCode));
            await until(async()=>await pending('z2')===1,'target pending');
            stalled.close();await until(async()=>await pending('z2')===0,'target disconnected');
        });
        await until(async()=> (await moves())[0]?.stage===2 && !(await lease()).length,'orphan target claim');
        await delay(450);
        const interim=await t.ops.snapshot();
        assert.equal(interim.counts.total,1);assert.equal(interim.counts.moving,1);
        await command('finish','refused');await synced();
        grant=await retryTicket();
    }
    const b=await enter({...grant,id},urls.z2);users.push(b);
    const first=await b.take(P.MSG.S2C_UPDATE);assert.equal(first.kind,3);
    if(mode==='earlyinput'){
        b.send(P.enc.useItem(100,1));
        await delay(450);
        assert.equal((await moves())[0].stage,2);
        console.log('before arrival confirmation',b.messages.filter(x=>x.type===1031));
        assert(!b.messages.some(x=>x.type===1031),'item consumed before arrival confirmed');
    }
    b.send(P.enc.updateReply(3,first.wave));
    await notice(b,4);
    assert.equal((await moves())[0].stage,3);
    assert.deepEqual(await lease(),[{node:2,owner_seq:before.owner_seq+(mode==='losttarget'?2:1)}]);
    if(mode==='earlyinput'){
        b.send(P.enc.useItem(100,1));
        assert.equal((await b.take(1031)).count,2);
        b.close();
        await until(async()=>!(await lease()).length,'logout');
        assert.equal((await player()).hp,900);
        assert.deepEqual(await sql('SELECT count FROM inventory WHERE character_id=? AND slot=100',[id]),[{count:2}]);
    }
    if(dropDuringSave){
        assert(b.me.y>before.y);
        assert.deepEqual(await saved(),[{wave:state.announced,owner_seq:before.owner_seq}]);
        assert.equal((await player()).money,1999);
    }
    await finish();
    console.log('verified',mode,'single owner');
}
lab(review,{fault}).catch(e=>{console.error(e.stack);process.exitCode=1;});
