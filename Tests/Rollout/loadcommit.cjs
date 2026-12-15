'use strict';
const assert=require('node:assert/strict');
const fs=require('node:fs'),path=require('node:path');
const {lab}=require('./lab.cjs');
const {socket,P,until,lobby,enter,delay}=require('./client.cjs');
const before=process.argv[2]==='loadrollback';
const {ready}=require('./switch.cjs');
const {notice,transfer}=require('./moves.cjs');

// 1번 존에서만 실패를 주입한다. 역방향 교체로 도착지의 인수 커밋도 검사한다.
async function arrival(t){
    const {id}=t.seeded;
    await ready(t);
    await t.command('switch');await t.synced();
    const g=await enter(await t.seeded.select(),t.urls.z2);
    t.users.push(g);
    await t.command('reverse');await t.synced();
    await ready(t,'z1');
    await t.command('switch');await t.synced();await t.command('start');
    await notice(g,1);
    const dst=await transfer(t,g,'z1');
    dst.send(P.enc.channelListReq(0));
    assert.equal((await dst.take(1094)).zoneServerId,1);
    const log=fs.readFileSync(path.join(t.dir,'z1.log'),'utf8');
    assert.equal(log.split('[fault] load commit reply lost').length,2);
    const rows=await t.sql('SELECT l.node,l.owner_seq,c.owner_seq saved,t.stage,k.verified '+
        'FROM zone_lease l JOIN characters c ON c.character_id=l.char_id JOIN zone_transfer t USING(deployment,char_id) '+
        'JOIN zone_cargo k ON k.deployment=l.deployment AND k.char_id=l.char_id AND k.wave=t.wave WHERE l.deployment=? AND l.char_id=?',[t.run,id]);
    assert.deepEqual(rows,[{node:1,owner_seq:2,saved:2,stage:3,verified:1}]);
    await until(async()=>!(await t.ops.snapshot()).blockers.length,'drained');
    await t.command('finish');
    console.log('verified loadarrival, single transfer and input after commit loss');
}
async function test(t){
    const {id,user}=t.seeded,sql=t.sql;
    const initial=await sql('SELECT owner_seq FROM characters WHERE character_id=?',[id]);
    const seq=initial[0].owner_seq+1;
    await sql('UPDATE characters SET map_id=0,x=41,y=40,money=852 WHERE character_id=?',[id]);
    const ticket=await t.seeded.select();
    const g=await socket(ticket.zoneWs,P);
    t.users.push(g);
    g.send(P.enc.enterGame(0,ticket.enterCode));
    await until(()=>g.ws.readyState>1 || g.messages.some(m=>m.type===1004),'entry decision',15000);
    const online=g.messages.some(m=>m.type===1004);
    const owners=()=>sql('SELECT node,owner_seq FROM zone_lease WHERE deployment=? AND char_id=?',[t.run,id]);
    const state=()=>sql('SELECT owner_zone,owner_seq,money FROM characters WHERE character_id=?',[id]);
    const log=fs.readFileSync(path.join(t.dir,'z1.log'),'utf8');
    assert.equal(log.split(before?'[fault] load lost before commit':'[fault] load commit reply lost').length,2,'load commit failure actually injected');
    console.log('load response lost',online,await state(),await owners());
    if(!online){
        await delay(2200);
        const reauth=await lobby(t.urls,user);
        await reauth.select('BUSY');
        console.log('reproduced rejected reentry and outstanding owner',await owners());
    }
    assert(online,'same request must finish after lost commit reply');
    assert.deepEqual(await owners(),[{node:1,owner_seq:seq}]);
    assert.deepEqual(await state(),[{owner_zone:1,owner_seq:seq,money:852}]);
    g.close();
    await until(async()=>!(await owners()).length,'released');
    const again=await enter(await (await lobby(t.urls,user)).select(),t.urls.z1);
    t.users.push(again);
    assert.deepEqual(await owners(),[{node:1,owner_seq:seq+1}]);
    const release=await sql('SELECT owner_seq,wave FROM zone_release WHERE deployment=? AND char_id=?',[t.run,id]);
    assert.deepEqual(release,[{owner_seq:seq,wave:0}]);
    console.log('verified loadcommit, single owner and reentry');
}
lab(process.argv[2]==='loadarrival'?arrival:test,{fault:before?'loadcommitlost:2':'loadcommitlost:1'}).catch(e=>{console.error(e.stack);process.exitCode=1;});
