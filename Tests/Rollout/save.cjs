'use strict';
const assert=require('node:assert/strict');
const fs=require('node:fs'),path=require('node:path');
const {lab}=require('./lab.cjs');
const {ready}=require('./switch.cjs');
const {notice,transfer}=require('./moves.cjs');
const {until,delay,P,lobby,enter}=require('./client.cjs');
const caseName=process.argv[2];
const fault={commitmove:'commitlost:1',commitlogout:'commitlost:1',saveerror:'error:1',savelost:'lost:1',savedelay:'delay:900'}[caseName];
assert(fault);
async function test(t){
    const {urls,sql,command,synced,seeded,dir,run}=t;
    const id=seeded.id;
    await sql('UPDATE characters SET x=40,y=40,map_id=0,hp=800,money=3123 WHERE character_id=?',[id]);
    const a=await enter(await seeded.select(),urls.z1);t.users.push(a);
    const data=async()=> (await sql('SELECT owner_zone,owner_seq,x,y,money FROM characters WHERE character_id=?',[id]))[0];
    const before=await data();
    await ready(t);await command('switch');await synced();
    const log=()=>fs.readFileSync(path.join(dir,'z1.log'),'utf8');
    assert(!log().includes('[fault] trigger'),'must inject after start');
    a.send(P.enc.moveStart(2,a.me.x,a.me.y));await delay(240);
    let b;
    if(caseName==='commitlogout'){
        a.close();
        await until(async()=>{
            const r=await t.row();
            if(r.phase===4)throw Error('commit response loss tripped emergency');
            return !(await sql('SELECT 1 FROM zone_lease WHERE char_id=?',[id])).length;
        },'logout commit');
        await delay(900);
        assert.equal((await t.row()).phase,1,'logout retry must recognize previous commit');
        b=await enter(await (await lobby(urls,a.user)).select(),urls.z2);
        t.users.push(b);
        assert.equal((await sql('SELECT COUNT(*) n FROM zone_transfer WHERE deployment=?',[run]))[0].n,0);
        await command('start');
    }else{
        await command('start');await notice(a,1);
        b=await transfer(t,a,'z2',false);
        const rows=await sql('SELECT stage,owner_seq FROM zone_transfer WHERE deployment=? AND char_id=?',[run,id]);
        assert.deepEqual(rows,[{stage:3,owner_seq:before.owner_seq}]);
        if(caseName==='savedelay')assert(b.handoff>=900);
        console.log('handoff ms',Math.round(b.handoff));
    }
    const injections=log().split(/\r?\n/).filter(s=>s.includes('[fault] trigger'));
    assert(injections.length===1 && injections[0].includes(fault.split(':')[0]) && injections[0].includes('character='+id),'injection not observed');
    const receipts=await sql('SELECT wave,owner_seq FROM zone_release WHERE deployment=? AND char_id=?',[run,id]);
    assert.equal(receipts.length,1);
    assert.equal(receipts[0].owner_seq,before.owner_seq);
    assert.equal(receipts[0].wave,caseName==='commitlogout'?0:(await t.row()).announced);
    const after=await data();
    assert.equal(after.owner_zone,2);assert.equal(after.owner_seq,before.owner_seq+1);
    assert.equal(after.money,before.money);assert(after.y>before.y && Math.abs(b.me.y-after.y)<.01);
    const leases=await sql('SELECT node,owner_seq FROM zone_lease WHERE char_id=?',[id]);
    assert.deepEqual(leases,[{node:2,owner_seq:after.owner_seq}]);
    await until(async()=>!(await t.ops.snapshot()).blockers.length,'drain');
    await command('finish');await until(()=>t.old.exitCode===0,'shutdown',20000);
    console.log('verified',caseName,before.owner_seq,after.owner_seq,after.money);
}
lab(test,{fault}).catch(e=>{console.error(e.stack);process.exitCode=1;});
