'use strict';
const assert=require('node:assert/strict');
const {lab}=require('./lab.cjs');
const {lobby,enter,delay,P,until,socket}=require('./client.cjs');

async function ready(t,dest='z2',direction=2){
    const {users,urls,probe,sql,run,command,synced}=t;
    const z=dest==='z2'?t.target():null;
    await synced();
    await command('switch','refused');
    await synced();
    const ticket=await (await lobby(urls,probe)).select();
    const first=await enter(ticket,urls[dest]);
    const x=first.me.x,y=first.me.y;
    first.send(P.enc.moveStart(direction,x,y));
    await delay(280);
    first.close();
    const saved=await until(async()=>{
        let [r]=await sql('SELECT x,y FROM characters WHERE character_id=? AND owner_zone=? AND map_id>=0',[ticket.id,Number(dest[1])]);
        return r && Math.hypot(r.x-x,r.y-y)>0.1 && r;
    },'probe movement');
    const again=await enter(await (await lobby(urls,probe)).select(),urls[dest]);
    console.log({x,y,saved,after:[again.me.x,again.me.y]});
    assert(Math.abs(again.me.x-saved.x)<0.01 && Math.abs(again.me.y-saved.y)<0.01);
    again.close();
    console.log('probe saved and reentered',saved.x,saved.y);
    await sql('UPDATE zone_rollout SET verified=target_boot WHERE id=?',[run]);
    await synced();
    return z;
}
async function check(t){
    const {urls,users,command,synced,launch}=t;
    const old=await enter(await (await lobby(urls)).select(),urls.z1);
    users.push(old);
    for(const [key,id,copy] of [['wrong',2,1],['duplicate',1,1]]){
        const wrong=launch(key,'MMO',id,copy);
        await until(()=>wrong.exitCode!==null,key,30000);
        console.log(key,'rejected',wrong.exitCode);
        assert.equal(old.ws.readyState,1);
    }
    await ready(t);
    const late=await (await lobby(urls)).select();
    assert.equal(late.zoneWs,urls.z1);
    await command('switch');
    await synced();
    users.push(await enter(late,urls.z1));
    const replay=await socket(urls.z1,P);
    replay.send(P.enc.enterGame(0,late.enterCode));
    await until(()=>replay.ws.readyState>1,'ticket reuse');
    assert(!replay.messages.find(p=>p.type===1004));
    const current=await enter(await (await lobby(urls)).select(),urls.z2);
    users.push(current);
    old.send(P.enc.channelListReq(0));
    const list=await old.take(1094);
    console.log('channels',list.channels);
    assert(list.channels.length && list.channels.every(item=>item.visibleNo>=101));
    await command('undo');
    await synced();
    users.push(await enter(await (await lobby(urls)).select(),urls.z1));
    for(const g of users)assert.equal(g.ws.readyState,1);
    console.log('connected through switch and undo',users.length);
}
if(require.main===module)lab(check).catch(e=>{console.error(e.stack);process.exitCode=1;});
module.exports={ready};
