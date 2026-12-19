'use strict';
const fs=require('node:fs'),path=require('node:path');
const assert=require('node:assert/strict');
const {lab}=require('./lab.cjs');
const {ready}=require('./switch.cjs');
const {notice}=require('./moves.cjs');
const {lobby,enter,until,P,socket}=require('./client.cjs');

const changes={
    money:'UPDATE characters SET money=money-1 WHERE character_id=?',
    enhance:'UPDATE inventory SET enhance=3 WHERE slot=0 AND character_id=?',
    stock:'UPDATE inventory SET count=count+1 WHERE slot=500 AND character_id=?',
    reward:'UPDATE character_quest SET done_count=done_count+1 WHERE quest_id=1 AND character_id=?'
};
const mode=process.argv[2];
assert(Object.hasOwn(changes,mode));
async function test(t){
    const {sql,run,urls}=t;
    const login=await lobby(urls),id=login.id;
    await sql('UPDATE characters SET map_id=0,x=42,y=42,money=2500 WHERE character_id=?',[id]);
    await sql('INSERT INTO inventory(character_id,slot,item_id,count) VALUES (?,500,3,5)',[id]);
    await sql('INSERT INTO character_quest(character_id,quest_id,state,progress1) VALUES (?,1,1,4)',[id]);
    if(mode==='enhance')await sql('INSERT INTO inventory(character_id,slot,item_id,count,enhance) VALUES (?,0,4,1,2)',[id]);
    const g=await enter(await login.select(),urls.z1);
    t.users.push(g);
    await ready(t);
    await t.command('switch');await t.synced();await t.command('start');
    await notice(g,1);await notice(g,2);
    const move=await g.take(1096);
    g.close();
    const verify=async()=>assert.deepEqual(await sql('SELECT t.stage,k.verified,l.node,c.owner_zone,c.owner_seq=l.owner_seq sameOwner '+
        'FROM zone_transfer t JOIN zone_cargo k USING(deployment,char_id,wave) JOIN zone_lease l USING(deployment,char_id) '+
        'JOIN characters c ON t.char_id=c.character_id WHERE t.deployment=? AND t.char_id=?',[run,id]),
        [{stage:1,verified:0,node:1,owner_zone:1,sameOwner:1}]);
    await verify();
    assert.equal((await sql(changes[mode],[id])).affectedRows,1);
    const arrival=await socket(urls.z2,P);
    t.users.push(arrival);
    arrival.send(P.enc.enterGame(0,move.enterCode));
    await until(async()=> (await t.row()).phase===4,'mismatch emergency');
    await until(()=>fs.existsSync(path.join(t.dir,'z2','maintenance-'+run+'.hold')),'local hold');
    assert(!arrival.messages.some(p=>p.type===1004));
    await verify();
    const [row]=await sql('SELECT COUNT(*) n FROM zone_release WHERE deployment=? AND char_id=?',[run,id]);
    assert.equal(row.n,1);
    const log=fs.readFileSync(path.join(t.dir,'z2.log'),'utf8');
    assert(log.includes('transfer cargo mismatch character='+id));
    console.log('verified mismatch',mode,'no destination save or admission');
}
lab(test,{drill:true}).catch(e=>{console.error(e.stack);process.exitCode=1;});
