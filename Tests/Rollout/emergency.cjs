'use strict';
const assert=require('node:assert/strict');
const {lab}=require('./lab.cjs');
const {ready}=require('./switch.cjs');
const {prepared,notice}=require('./moves.cjs');
const {until,socket,delay,P,L}=require('./client.cjs');

async function emergency(t){
    const {command,synced,sql,run,urls}=t;
    const seed='x=40,y=40,map_id=0,level=5,hp=800,money=4321';
    const a=await prepared(t,'z1',seed);
    const fault=await prepared(t,'z1',seed);
    await ready(t);
    await command('switch');await synced();
    const b=await prepared(t,'z2',seed);
    const all=[a,b];
    await command('start');
    await notice(a,1);
    // 전용 시험 DB에서 한 캐릭터의 소유권 불일치를 주입한다.
    const diff=await sql('UPDATE zone_lease SET owner_seq=owner_seq+10 WHERE deployment=? AND char_id=?',[run,fault.id]);
    assert.equal(diff.affectedRows,1);
    fault.close();
    await Promise.all(all.map(g=>notice(g,6)));
    assert.equal((await t.row()).phase,4);
    const rows=()=>sql('SELECT character_id,x,y,exp,hp,money,owner_zone,owner_seq FROM characters WHERE character_id IN (?,?) ORDER BY character_id',[a.id,b.id]);
    const before=await rows();assert.equal(before.length,2);
    for(const g of all)g.send(P.enc.moveStart(2,g.me.x,g.me.y));
    await delay(550);
    for(const g of all)g.close();
    const fresh=await socket(urls.account,L);
    fresh.send(L.enc.accountLogin('crisis'+run.toString().slice(-9)));
    await delay(2300);
    assert(!fresh.messages.some(p=>p.result==='OK'));
    fresh.close();
    assert.equal((await t.row()).phase,4);
    assert.equal((await sql('SELECT * FROM zone_lease WHERE deployment=?',[run])).length,3);
    assert.equal((await sql('SELECT * FROM zone_transfer WHERE deployment=?',[run])).length,0);
    assert.deepEqual(await rows(),before);
    console.log('frozen both builds, no login, logout write or move');
}
lab(emergency).catch(e=>{console.error(e.stack);process.exitCode=1;});
