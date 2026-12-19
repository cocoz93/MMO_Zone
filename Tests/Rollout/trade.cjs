'use strict';
const assert=require('node:assert/strict');
const {lab}=require('./lab.cjs');
const {ready}=require('./switch.cjs');
const {notice,transfer,prepared}=require('./moves.cjs');
const {until,delay,P,lobby,enter}=require('./client.cjs');

async function trade(t){
    const {users,urls,sql,command,synced}=t;
    const expires=Date.now()+24000;
    function timer(id){
        const b=Buffer.alloc(12);
        b[0]=2;b[1]=1;b.writeUInt16LE(id,2);
        b.writeBigInt64LE(BigInt(expires),4);
        return b;
    }
    for(const money of [450,200]){
        const login=await lobby(urls);
        await sql('UPDATE characters SET map_id=0,x=42,y=40,level=50,hp=900,job=1,money=?,buffs=?,skill_cooldowns=? WHERE character_id=?',
            [money,timer(1),timer(3),login.id]);
        await sql('INSERT INTO inventory(character_id,slot,item_id,count) VALUES (?,500,3,9),(?,100,1,7)',[login.id,login.id]);
        await sql('INSERT INTO character_quest(character_id,quest_id,state,progress1) VALUES (?,1,1,4)',[login.id]);
        users.push(await enter(await login.select(),urls.z1));
    }
    const [a,b]=users, pair=[a,b];
    const check=async(g,count)=>{
        const q=await g.take(P.MSG.S2C_QUEST_STATE);
        assert(q.questId===1 && q.progress[0]===4 && q.state===1);
        const bag=await g.take(P.MSG.S2C_INVENTORY);
        assert(bag.entries.some(e=>e.slot===100 && e.itemId===1 && e.count===count));
        const effect=await g.take(P.MSG.S2C_ACTOR_BUFF);
        const skill=await g.take(P.MSG.S2C_SKILL_COOLDOWN_REMAIN);
        assert(effect.buffId===1 && skill.skillId===3 && effect.remainMs>0 && skill.remainMs>0);
        assert(Math.abs(effect.remainMs-skill.remainMs)<=80);
        return effect.remainMs;
    };
    const before=await Promise.all(pair.map(g=>check(g,7)));
    const extra='map_id=0,x=42,y=40,money=88';
    const c=await prepared(t,'z1',extra),d=await prepared(t,'z1',extra);
    await ready(t);
    await command('switch');await synced();
    a.send(P.enc.tradeRequest(b.me.playerId));
    b.send(P.enc.tradeAnswer((await b.take(1071)).requestId,true));
    await Promise.all(pair.map(g=>g.take(1073)));
    a.send(P.enc.tradeOffer(100,3,1));
    b.send(P.enc.tradeMoney(70));
    await until(()=>a.messages.find(p=>p.type===1073 && p.mine.items[0]?.count===3 && p.theirs.money===70),'trade agreed');
    c.send(P.enc.tradeRequest(d.me.playerId));
    d.send(P.enc.tradeAnswer((await d.take(1071)).requestId,true));
    await Promise.all([c,d].map(g=>g.take(1073)));
    c.send(P.enc.tradeMoney(42));c.send(P.enc.tradeCommit());
    await until(()=>d.messages.find(p=>p.type===1073 && p.theirs.closed && p.theirs.money===42),'one sided');
    await command('start');await Promise.all([a,b,c,d].map(g=>notice(g,1)));
    await delay(1100);
    for(const g of pair) assert(!g.messages.some(p=>p.type===P.MSG.S2C_UPDATE && p.kind===2));
    assert.equal((await sql('SELECT COUNT(*) n FROM zone_transfer WHERE deployment=?',[t.run]))[0].n,0);
    for(const g of pair)g.send(P.enc.tradeCommit());
    for(const g of pair)assert.equal((await g.take(1074)).reasonName,'DONE');
    for(const g of [c,d])assert.equal((await g.take(1074)).reasonName,'CANCELLED');
    const arrived=await Promise.all([a,b,c,d].map(g=>transfer(t,g,'z2',false)));
    const cancelled=await sql('SELECT money,owner_zone FROM characters WHERE character_id IN (?,?)',[c.id,d.id]);
    assert(cancelled.length===2 && cancelled.every(r=>r.money===88 && r.owner_zone===2));
    console.log('one-sided trade cancelled on both screens, 88 each');
    const after=await Promise.all(arrived.slice(0,2).map((g,i)=>check(g,[4,10][i])));
    for(let i=0;i<2;i++){
        assert(after[i]<before[i]-3000);
        const [r]=await sql('SELECT money,owner_zone,buffs,skill_cooldowns FROM characters WHERE character_id=?',[pair[i].id]);
        assert.equal(r.owner_zone,2);
        assert.equal(r.money,[520,130][i]);
        for(const timer of [r.buffs,r.skill_cooldowns]){
            const delta=Number(timer.readBigInt64LE(4))-expires;
            console.log('timer drift ms',delta);
            assert(Math.abs(delta)<500);
        }
        const rows=await sql('SELECT slot,item_id,count FROM inventory WHERE character_id=? AND count>0 ORDER BY slot',[pair[i].id]);
        assert.deepEqual(rows,[{slot:100,item_id:1,count:[4,10][i]},{slot:500,item_id:3,count:9}]);
    }
    console.log('trade 520 + 130, potion 4 + 10, storage 9 each, quest 4, buff and cooldown',before,after);
    return {pair,arrived};
}
module.exports={trade};
if(require.main===module)lab(trade).catch(e=>{console.error(e.stack);process.exitCode=1;});
