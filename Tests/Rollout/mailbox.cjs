'use strict';
const assert=require('node:assert/strict');
const {lab}=require('./lab.cjs');
const {ready}=require('./switch.cjs');
const {notice,transfer}=require('./moves.cjs');
const {until,P,lobby,enter}=require('./client.cjs');

async function mailbox(t){
    const {sql,run,command,synced,urls}=t;
    const pairs=[];
    for(let i=0;i<16;i++){
        const a=await lobby(urls), b=await lobby(urls);
        const [row]=await sql('SELECT name FROM character_roster WHERE character_id=?',[b.id]);
        await sql('UPDATE characters SET map_id=0,x=67,y=40,hp=-1,mp=-1,money=IF(character_id=?,1000,0) WHERE character_id IN (?,?)',[a.id,a.id,b.id]);
        await sql('INSERT INTO inventory(character_id,slot,item_id,count) VALUES (?,100,1,10)',[a.id]);
        const games=await Promise.all([a,b].map(async login=>enter(await login.select(),urls.z1)));
        t.users.push(...games);
        pairs.push({games,name:row.name});
    }
    const keeper=g=>until(()=>g.messages.flatMap(p=>p.type===1005?[p]:p.type===1020?p.entries:[])
        .find(e=>e.displayChar===P.DISPLAY_NPC && e.defId===2),'keeper');
    async function stored(g,npc,expected){
        g.send(P.enc.storageOpen(npc));
        const rows=(await g.take(1131)).entries;
        assert.deepEqual(rows,expected?[{slot:500,itemId:1,count:expected}]:[]);
    }
    const result=async(g,action,expected)=>{
        const packet=await until(()=>{
            const i=g.messages.findIndex(p=>p.type===1091 && p.actionName===action);
            if(i!==-1)return g.messages.splice(i,1)[0];
        },'mail '+action);
        assert.equal(packet.resultName,expected);
        return packet;
    };
    const slot=(g,n)=>until(()=>g.messages.find(p=>p.type===1031 && p.slot===500 && p.itemId===1 && p.count===n),'warehouse '+n);
    await ready(t);await command('switch');await synced();
    await command('start');
    await Promise.all(pairs.flatMap(x=>x.games).map(g=>notice(g,1)));
    await Promise.all(pairs.map(async({games:[a],name})=>{
        const npc=(await keeper(a)).playerId;
        await stored(a,npc,0);
        a.send(P.enc.storagePut(npc,100,4,1));
        await slot(a,4);
        a.send(P.enc.mailSend(name,'이전 시험','금창약 세 개',200,[{slot:100,count:3,itemId:1}]));
        await result(a,'SEND','OK');
    }));
    console.log('mail submitted',pairs.length);
    await Promise.all(pairs.map(async({games})=>{
        const [a,b]=await Promise.all(games.map(g=>transfer(t,g,'z2')));
        const npc=(await keeper(a)).playerId;
        await stored(a,npc,4);
        assert((await a.take(1030)).entries.some(e=>e.slot===100 && e.itemId===1 && e.count===3));
        a.send(P.enc.storageTake(npc,500,2,1));await slot(a,2);
        b.send(P.enc.mailList(0));
        const {lines}=await b.take(1089);
        assert.equal(lines.length,1);
        const [mail]=lines;
        assert.equal(mail.money,200);assert.deepEqual(mail.items,[{itemId:1,count:3}]);
        b.send(P.enc.mailTake(mail.mailId));assert.equal((await result(b,'TAKE','OK')).mailId,mail.mailId);
        b.send(P.enc.mailTake(mail.mailId));await result(b,'TAKE','GONE');
        a.close();b.close();
    }));
    await until(async()=>!(await sql('SELECT 1 FROM zone_lease WHERE deployment=?',[run])).length,'all saved');
    for(const {games:[a,b]} of pairs){
        const items=async id=>sql('SELECT slot,item_id,count FROM inventory WHERE character_id=? ORDER BY slot',[id]);
        assert.deepEqual(await items(a.id),[{slot:100,item_id:1,count:5},{slot:500,item_id:1,count:2}]);
        assert.deepEqual(await items(b.id),[{slot:100,item_id:1,count:3}]);
        for(const [g,money] of [[a,700],[b,200]]){
            const [r]=await sql('SELECT money,owner_seq FROM characters WHERE character_id=?',[g.id]);
            assert.deepEqual(r,{money,owner_seq:2});
        }
        const [mail]=await sql('SELECT COUNT(*) n,COUNT(taken_at) collected FROM character_mail WHERE character_id=?',[b.id]);
        assert.deepEqual(mail,{n:1,collected:1});
    }
    const done=await until(async()=>{const s=await t.ops.snapshot();return !s.blockers.length && s;},'drain');
    assert.equal(done.counts.arrived,2*pairs.length);
    assert.equal(done.counts.total,done.counts.arrived);
    await command('finish');await until(()=>t.old.exitCode===0,'source stop',20000);
    console.log('mail and storage verified',pairs.length);
}
lab(mailbox,{lateAccount:true}).catch(e=>{console.error(e.stack);process.exitCode=1;});
