'use strict';
const assert=require('node:assert/strict');
const {lab}=require('./lab.cjs');
const {ready}=require('./switch.cjs');
const {prepared,notice,transfer}=require('./moves.cjs');
const {until,delay,P}=require('./client.cjs');
const before=process.argv[2]==='lastclear', after=process.argv[2]==='latehit';
const boundary=before||after;
async function room(t){
    const {sql,run,command,synced}=t;
    const seed='map_id=4,x=60,y=111,level=50,hp=6500,mp=300,money=4747,job=2';
    const a=await prepared(t,'z1',seed),b=await prepared(t,'z1',seed);
    const all=[a,b];
    await delay(400);
    a.send(P.enc.partyRequest(b.me.playerId));
    const invite=await b.take(1056);
    b.send(P.enc.partyAnswer(invite.requestId,true));
    const party=await until(()=>a.messages.find(p=>p.type===1059&&p.count===2),'party');
    console.log('party',party.partyId);
    await ready(t);
    await command('switch'); await synced();
    await command('start');
    // 10초 미만 시험은 공지를 1회 받은 뒤 회신을 보류해 같은 방에서 양쪽 시점을 모두 검증한다.
    const [n]=await Promise.all(all.map(g=>boundary?g.take(P.MSG.S2C_UPDATE):notice(g,1)));
    assert.equal(n.kind,1);
    a.send(P.enc.portalUse(5));
    await a.take(1013);
    a.send(P.enc.updateRoom(5,n.deadline-1));
    await a.take(1013);
    a.send(P.enc.updateRoom(5,n.deadline));
    for(const g of all)assert.equal((await g.take(1012)).mapId,3);
    console.log('entered after confirmation');
    if(process.env.ROLL_CLEAR || boundary){
        const boss=await until(()=>a.messages.flatMap(p=>p.type===1005?[p]:p.type===1020?p.entries:[]).find(p=>p.displayChar===1 && p.defId===3),'room boss');
        console.log('target',boss.playerId,boss.x,boss.y);
        if(boundary){
            const at=n.deadline+(before?-190:40);
            await delay(Math.max(0,at-Date.now()));
            const sent=Date.now();
            assert(before?sent<n.deadline:sent>n.deadline);
            for(const g of all)g.send(P.enc.attack(boss.playerId));
            const died=()=>a.messages.find(p=>p.type===1025 && p.targetId===boss.playerId);
            if(before){
                await until(died,'last hit',1000);
                assert(Date.now()<n.deadline,'kill must be observed before cutoff');
            }else{
                await delay(400);
                assert(!died());
                assert(!a.messages.some(p=>p.type===1024 && p.targetId===boss.playerId));
            }
            console.log('boundary attack delta',sent-n.deadline,'observed',Date.now()-n.deadline,'kill',!!died());
            for(const g of all){
                assert(!g.messages.some(p=>p.type===1012 || p.type===1096 || (p.type===P.MSG.S2C_UPDATE && p.kind===2)));
                g.send(P.enc.updateReply(1,n.wave));
            }
        }else{
            await until(async()=>{
                for(const g of all)g.send(P.enc.attack(boss.playerId));
                await delay(240);
                return a.messages.find(p=>p.type===1025 && p.targetId===boss.playerId);
            },'room clear',25000).catch(e=>{console.log('hits',a.messages.filter(p=>p.type===1024).slice(-3));throw e;});
            console.log('room clear before deadline',n.deadline-Date.now());
            assert(Date.now()<n.deadline);
        }
    }else if(process.argv[2]==='pausedroom'){
        await synced();
        const hold=await command('pause');
        assert(hold.remaining>2000 && hold.deadline===0);
        for(const g of all)assert.equal((await notice(g,5)).deadline,0);
        await synced();
        await delay(Math.max(0,n.deadline-Date.now()+450));
        assert(Date.now()>n.deadline);
        const s=await t.ops.snapshot();
        assert.equal(s.row.phase,3);assert.equal(s.row.remaining,hold.remaining);
        assert.equal(s.counts.waiting,2);assert.equal(s.moves.length,0);
        assert(all.every(g=>!g.messages.some(p=>p.type===1012 || p.type===1096 || (p.type===P.MSG.S2C_UPDATE && p.kind===2))));
        await command('finish','refused');await synced();
        const at=Date.now(),resumed=await command('resume');
        assert(resumed.deadline>=at+hold.remaining && resumed.deadline<=Date.now()+hold.remaining);
        for(const g of all)assert.equal((await notice(g,1)).deadline,resumed.deadline);
        console.log('paused past initial deadline',n.deadline,'resumed until',resumed.deadline);
        await synced();
    }else await delay(3400);
    assert(!a.messages.some(p=>p.type===1096));
    await command('finish','refused');
    const dst=await Promise.all(all.map(g=>transfer(t,g,'z2',false)));
    for(const g of dst){
        const map=await g.take(1010);
        assert.equal(map.mapId,4);
        assert.equal(map.channelIndex,0);
        assert.equal(g.me.x,60);assert.equal(g.me.y,107);
        const info=await until(()=>g.messages.find(p=>p.type===1059 && p.count===2),'party on new zone');
        assert.equal(info.partyId,party.partyId);
    }
    const rows=await sql('SELECT map_id,x,y,HEX(room_lockouts) locks,money,exp,owner_zone FROM characters WHERE character_id IN (?,?)',[a.id,b.id]);
    console.log('exit',JSON.stringify(rows));
    assert.equal(rows.length,2);
    if(process.env.ROLL_CLEAR || before){
        if(!before)assert(Date.now()<n.deadline);
        for(const r of rows)assert(r.locks.startsWith('010103000000') && r.money===4947 && r.exp===1500 && r.owner_zone===2);
        const items=await sql('SELECT character_id,item_id,count FROM inventory WHERE character_id IN (?,?) AND item_id IN (25,6)',[a.id,b.id]);
        assert.equal(items.length,4);assert(items.every(r=>r.count===1));
        return;
    }
    if(after)assert.equal((await sql('SELECT COUNT(*) n FROM inventory WHERE character_id IN (?,?) AND item_id IN (25,6)',[a.id,b.id]))[0].n,0);
    if(process.argv[2]==='pausedroom'){
        const done=await until(async()=>{const s=await t.ops.snapshot();return !s.blockers.length && s;},'drain');
        assert.equal(done.counts.arrived,2);
        const times=await sql('SELECT UNIX_TIMESTAMP(started)*1000 ms FROM zone_transfer WHERE deployment=?',[run]);
        assert(times.length===2 && times.every(r=>Number(r.ms)>=done.row.deadline));
        await command('finish');await until(()=>t.old.exitCode===0,'source stop',20000);
    }
    for(const r of rows) assert(r.map_id===4 && r.money===4747 && r.exp===0 && r.owner_zone===2 && (!r.locks||r.locks.length<=4));
}
lab(room,{boundary}).catch(e=>{console.error(e.stack);process.exitCode=1;});
