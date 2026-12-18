'use strict';
const assert=require('node:assert/strict');
const fs=require('node:fs'),path=require('node:path');
const {lab}=require('./lab.cjs');
const {ready}=require('./switch.cjs');
const {lobby,enter,until,P}=require('./client.cjs');
const {notice,transfer}=require('./moves.cjs');
async function balance(t){
    const {sql,run,command,synced,urls}=t;
    const evidence=[];
    async function join(zone){
        const login=await lobby(urls);
        await sql('UPDATE characters SET map_id=0,x=42,y=40,level=50,job=2,hp=800 WHERE character_id=?',[login.id]);
        await sql('INSERT INTO inventory(character_id,slot,item_id,count) VALUES (?,100,1,4)',[login.id]);
        const g=await enter(await login.select(),urls[zone]);
        t.users.push(g);assert.equal(g.me.hp,800);
        return g;
    }
    async function use(g,zone,before,amount,left){
        assert.equal(g.me.hp,before);
        const bag=await g.take(1030);
        assert(bag.entries.some(e=>e.slot===100 && e.itemId===1 && e.count===left+1));
        g.send(P.enc.useItem(100,1));
        const hp=await until(()=>g.messages.find(p=>p.type===1027 && p.actorId===g.me.playerId && p.hp!==before),'healed');
        assert.equal(hp.hp,before+amount);
        const slot=await g.take(1031);
        assert(slot.slot===100 && slot.itemId===1 && slot.count===left);
        evidence.push({id:g.id,zone,before,after:hp.hp,amount:hp.hp-before,left});
        console.log('healed',zone,g.id,before,hp.hp,left);
    }
    async function saved(id,hp,count,zone,seq){
        const rows=await sql('SELECT hp,owner_zone,owner_seq,i.count FROM characters c JOIN inventory i USING(character_id) WHERE c.character_id=? AND i.slot=100 AND i.item_id=1',[id]);
        assert.deepEqual(rows,[{hp,owner_zone:zone,owner_seq:seq,count}]);
    }
    async function drained(){
        return until(async()=>{const s=await t.ops.snapshot();return !s.blockers.length && s;},'drain');
    }
    const original=await join('z1');
    const target=await ready(t);await command('switch');await synced();
    const newcomer=await join('z2');
    await use(original,1,800,200,3);
    await use(newcomer,2,800,350,3);
    newcomer.close();
    await until(async()=>!(await sql('SELECT 1 FROM zone_lease WHERE char_id=?',[newcomer.id])).length,'saved');
    await saved(newcomer.id,1150,3,2,1);
    await command('start');await notice(original,1);
    const next=await transfer(t,original,'z2',false);
    await saved(original.id,1000,3,2,2);
    await use(next,2,1000,350,2);
    await drained();
    await command('reverse');await synced();await ready(t,'z1');
    await command('switch');await synced();await command('start');await notice(next,1);
    const back=await transfer(t,next,'z1',false);
    await saved(original.id,1350,2,1,3);
    await use(back,1,1350,200,1);
    back.close();
    await until(async()=>!(await sql('SELECT 1 FROM zone_lease WHERE deployment=?',[run])).length,'saved');
    await saved(original.id,1550,1,1,3);
    const done=await drained();
    assert.equal(done.counts.total,1);assert.equal(done.counts.arrived,1);
    assert.equal(done.moves.length,2);
    await command('finish');await until(()=>target.exitCode===0,'source stop',20000);
    fs.writeFileSync(path.join(t.dir,'balance.json'),JSON.stringify({run,evidence},null,2));
}
lab(balance,{balance:true}).catch(e=>{console.error(e.stack);process.exitCode=1;});
