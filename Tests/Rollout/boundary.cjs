'use strict';
const assert=require('node:assert/strict');
const {lab}=require('./lab.cjs');
const {ready}=require('./switch.cjs');
const {prepared,notice}=require('./moves.cjs');
const {until,lobby,enter,P,delay}=require('./client.cjs');

async function boundary(t){
    const {sql,run,ops,urls,synced,users,command}=t;
    const a=await prepared(t,'z1','map_id=0,x=39,y=39,hp=800,money=521');
    const target=await ready(t);
    await sql('UPDATE zone_rollout SET headroom=200 WHERE id=?',[run]);
    await command('switch','refused');await synced();
    await sql('UPDATE zone_rollout SET headroom=1 WHERE id=?',[run]);
    await command('switch');await synced();
    const wrong=await lobby(urls,a.user);
    wrong.c.send(require('./client.cjs').L.enc.charDelete(a.id));
    assert.equal((await wrong.c.take(2106)).result,'IN_GAME');
    wrong.c.close();
    a.send(P.enc.moveStart(2,39,39));
    await delay(200);
    const reenter=await lobby(urls,a.user);
    await sql('START TRANSACTION');
    let done=false,selection;
    try{
        const before=await sql('SELECT owner_zone FROM characters WHERE character_id=? FOR UPDATE',[a.id]);
        assert.equal(before[0].owner_zone,1);
        a.close();
        selection=reenter.select().then(ticket=>{done=true;return ticket;});
        await delay(600);
        assert.equal(done,false,'must wait for logout save');
    }finally{await sql('COMMIT');}
    const next=await enter(await selection,urls.z2);
    users.push(next);
    const [data]=await sql('SELECT money,y,owner_zone FROM characters WHERE character_id=?',[a.id]);
    assert(data.money===521 && data.owner_zone===2 && data.y>39 && Math.abs(next.me.y-data.y)<.01);
    console.log('delayed logout respected',data);
    const victim=await prepared(t,'z2');
    assert((await ops.snapshot()).people.length>=2);
    target.kill();
    await until(async()=> (await ops.read()).phase===4,'unclassified failure');
    await assert.rejects(ops.command('resume',(await ops.read()).revision));
    await delay(500);
    assert.equal((await ops.read()).phase,4);
    assert.equal(victim.ws.readyState,3);
    console.log('failed destination latched maintenance');
}
lab(boundary).catch(e=>{console.error(e.stack);process.exitCode=1;});
