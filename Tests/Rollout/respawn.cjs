'use strict';
const assert=require('node:assert/strict');
const {lab}=require('./lab.cjs');
const {ready}=require('./switch.cjs');
const {prepared,notice,transfer}=require('./moves.cjs');
const {until,delay,P}=require('./client.cjs');
function bossOf(g){
    return g.messages.flatMap(p=>p.type===1005?[p]:p.type===1020?p.entries:[]).find(p=>p.displayChar===1 && p.defId===119);
}
async function respawn(t){
    const {command,run,sql,synced}=t;
    const seed='map_id=4,x=60.5,y=108.5,job=2,level=60,hp=6000,mp=300,money=127';
    const a=await prepared(t,'z1',seed);
    const boss=await until(()=>bossOf(a),'source boss');
    await delay(450);
    a.send(P.enc.attack(boss.playerId));
    await until(()=>a.messages.find(p=>p.type===1025 && p.targetId===boss.playerId),'boss defeated');
    const due=await until(async()=> (await sql('SELECT due_ms FROM zone_boss_respawn WHERE deployment=? AND monster_id=119',[run]))[0]?.due_ms,'respawn ledger');
    await ready(t);
    await command('switch');await synced();
    const watcher=await prepared(t,'z2',seed);
    await command('start');await notice(a,1);
    await until(async()=> (await t.members()).some(m=>m.node===1 && m.blocked===1),'loot protection');
    const drops=a.messages.filter(p=>p.type===1034);
    assert(drops.some(p=>p.itemId===21) && drops.some(p=>p.itemId===7));
    for(const drop of drops){
        a.send(P.enc.pickup());
        const picked=await a.take(1035);
        assert.equal(picked.pickerId,a.me.playerId);
        await delay(180);
    }
    console.log('protected and collected drops',drops.map(p=>p.itemId));
    const moved=await transfer(t,a,'z2',false);
    const [row]=await sql('SELECT money FROM characters WHERE character_id=?',[a.id]);
    assert.equal(row.money,1127);
    const [trophy]=await sql('SELECT SUM(count) n FROM inventory WHERE character_id=? AND item_id=21',[a.id]);
    assert.equal(+trophy.n,1);
    await until(async()=>!(await t.ops.snapshot()).blockers.length,'all ready');
    await command('finish');
    await until(()=>t.old.exitCode===0,'source stopped',20000);
    assert(due-Date.now()>500,'fixture must leave a measurable cooldown');
    assert(!bossOf(watcher) && !bossOf(moved),'duplicate boss');
    const spawned=await until(()=>bossOf(watcher),'respawn on new zone',20000);
    const delta=Date.now()-due;
    assert(delta>=0 && delta<1500);
    console.log('boss appeared on new zone after due time, delta ms',delta);
    await delay(450);
    watcher.send(P.enc.attack(spawned.playerId));
    await until(()=>watcher.messages.some(p=>p.type===1025 && p.targetId===spawned.playerId),'new zone boss defeated');
    await until(async()=> (await sql('SELECT due_ms FROM zone_boss_respawn WHERE deployment=? AND monster_id=119',[run]))[0]?.due_ms>due,
        'new cooldown recorded after finish',4000);
    console.log('verified next cooldown on finished target');
}
lab(respawn).catch(e=>{console.error(e.stack);process.exitCode=1;});
