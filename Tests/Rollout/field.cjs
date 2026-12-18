'use strict';
const assert=require('node:assert/strict');
const {lab}=require('./lab.cjs');
const {ready}=require('./switch.cjs');
const {prepared,notice,transfer}=require('./moves.cjs');
const {until,delay,P}=require('./client.cjs');
async function field(t){
    const {sql,run,command,synced}=t;
    const seed='map_id=4,x=60,y=109,job=2,level=60,hp=6000,mp=300,money=127';
    const a=await prepared(t,'z1',seed);
    const boss=await until(()=>a.messages.flatMap(p=>p.type===1005?[p]:p.type===1020?p.entries:[]).find(p=>p.displayChar===1 && p.defId===119),'boss');
    console.log('boss',boss.playerId,boss.x,boss.y,'player',a.me.x,a.me.y);
    await delay(500);
    a.send(P.enc.attack(boss.playerId));
    const damage=await until(()=>a.messages.find(p=>p.type===1024 && p.targetId===boss.playerId && p.attackerId===a.me.playerId),'boss hit');
    assert(damage.damage>0 && damage.remainHp>0);
    console.log('hit',damage.damage,damage.remainHp);
    const b=await prepared(t,'z1','map_id=1,x=60,y=61,level=50,hp=6000,money=128');
    await ready(t);
    await command('switch'); await synced(); await command('start');
    const [n]=await Promise.all([notice(a,1),notice(b,1)]);
    const ordinary=await transfer(t,b,'z2',false);
    assert.equal((await ordinary.take(1010)).mapId,1);
    assert(Date.now()<n.deadline && !a.messages.some(p=>p.type===1096));
    // 이전 중인 한 건이 끝나고 다음 보호 인원 집계가 공개될 때까지 기다린다.
    const blocked=await until(async()=> (await t.members()).find(m=>m.node===1 && m.blocked===1),'boss protected',2000);
    console.log('protected',blocked.blocked,'remaining',n.deadline-Date.now());
    assert(Date.now()<n.deadline && !a.messages.some(p=>p.type===P.MSG.S2C_UPDATE && p.kind===2));
    const after=await transfer(t,a,'z2',false);
    assert(Date.now()>=n.deadline);
    assert.equal((await after.take(1010)).mapId,4);
    const [r]=await sql('SELECT money,exp,map_id,owner_zone FROM characters WHERE character_id=?',[a.id]);
    assert(r.money===127 && r.exp===0 && r.owner_zone===2);
    console.log('field first, protected until deadline',r);
}
lab(field).catch(e=>{console.error(e.stack);process.exitCode=1;});
