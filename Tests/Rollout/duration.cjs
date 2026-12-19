'use strict';
const assert=require('node:assert/strict');
const fs=require('node:fs'),path=require('node:path');
const {lab}=require('./lab.cjs');
const {ready}=require('./switch.cjs');
const {prepared,notice,transfer}=require('./moves.cjs');
const {until,delay,P}=require('./client.cjs');
const rehearsal=process.argv[2]==='durationcheck';
function checkPacket(p,who){
    if(p.type===P.MSG.S2C_UPDATE && p.kind===1)return true;
    if(p.type===1025 && p.targetId===who)throw Error('died before deadline');
    assert(![1096,1012,P.MSG.S2C_UPDATE].includes(p.type),'early transfer or abnormal state '+p.type+' '+p.kind+' map '+p.mapId);
    return false;
}
assert(checkPacket({type:P.MSG.S2C_UPDATE,kind:1},42));
for(const packet of [{type:P.MSG.S2C_UPDATE,kind:2},{type:1096},{type:1012},{type:1025,targetId:42}]){
    assert.throws(()=>checkPacket(packet,42));
}
async function duration(t){
    const {command,synced,sql,dir,run}=t;
    assert(!process.env.ROLL_CLEAR);
    assert(rehearsal?process.env.ROLL_GRACE_MS==='17500':!process.env.ROLL_GRACE_MS);
    const seed='map_id=4,x=60,y=111,level=50,hp=500000,mp=300,money=4747,job=2';
    const a=await prepared(t,'z1',seed), b=await prepared(t,'z1',seed), pair=[a,b];
    assert(pair.every(g=>g.me.hp===500000),'duration fixture HP');
    await delay(350);
    a.send(P.enc.partyRequest(b.me.playerId));
    b.send(P.enc.partyAnswer((await b.take(1056)).requestId,true));
    const party=await until(()=>a.messages.find(p=>p.type===1059&&p.count===2),'party');
    await ready(t);await command('switch');await synced();
    const state=await command('start');
    assert.equal(state.deadline-state.announced,rehearsal?17500:1800000);
    const calls=await Promise.all(pair.map(g=>notice(g,1)));
    for(const n of calls)assert.equal(n.deadline,state.deadline);
    a.send(P.enc.updateRoom(5,state.deadline));
    for(const g of pair)assert.equal((await g.take(1012)).mapId,3);
    const record={run,started:state.announced,deadline:state.deadline,players:pair.map(g=>g.id),samples:[],alerts:[[],[]]};
    const write=()=>fs.writeFileSync(path.join(dir,'duration.json'),JSON.stringify(record,null,2));
    write();
    console.log('room waiting',run,new Date(state.deadline).toISOString());
    let nextBeat=0,nextSample=0;
    while(Date.now()<state.deadline-800){
        const now=Date.now();
        for(const [index,g] of pair.entries()){
            assert.equal(g.ws.readyState,1);
            for(const p of g.messages.splice(0)){
                if(checkPacket(p,g.me.playerId)){
                    assert.equal(p.deadline,state.deadline);
                    record.alerts[index].push(p.deadline-now);
                    g.send(P.enc.updateReply(1,p.wave));
                    console.log('reminder',index,p.deadline-now);
                    write();
                }
            }
            if(now>=nextBeat)g.send(P.enc.heartbeat());
        }
        if(now>=nextBeat)nextBeat=now+10000;
        if(now>=nextSample){
            const r=await t.row();
            const count=(await sql('SELECT COUNT(*) n FROM zone_transfer WHERE deployment=?',[run]))[0].n;
            const source=(await t.members()).find(m=>m.node===1);
            assert(r.phase===2 && r.deadline===state.deadline && source && count===0);
            record.samples.push({at:now,blocked:source.blocked,remaining:r.deadline-now});
            write();
            console.log('protected',source.blocked,'remaining',Math.ceil((state.deadline-now)/1000));
            nextSample=now+(rehearsal?2000:60000);
        }
        await delay(180);
    }
    const arrivals=await Promise.all(pair.map(g=>transfer(t,g,'z2',false)));
    record.completed=Date.now();write();
    for(const [i,g] of arrivals.entries()){
        const map=await g.take(1010);
        assert.equal(map.mapId,4);assert.equal(map.channelIndex,0);
        assert(g.me.x===60 && g.me.y===107);
        const partyState=await until(()=>g.messages.find(p=>p.type===1059 && p.count===2),'party after 30 minutes');
        assert.equal(partyState.partyId,party.partyId);
        for(const ms of rehearsal?[10000]:[600000,300000,60000,10000]){
            assert(record.alerts[i].some(n=>Math.abs(n-ms)<2500),'missing reminder '+ms);
        }
    }
    const rows=await sql('SELECT t.char_id,t.stage,ROUND(UNIX_TIMESTAMP(t.started)*1000) started,c.money,c.exp,c.owner_zone,HEX(c.room_lockouts) locks FROM zone_transfer t JOIN characters c ON t.char_id=c.character_id WHERE deployment=?',[run]);
    assert.equal(rows.length,2);
    for(const r of rows){
        assert(+r.started>=state.deadline && r.stage===3 && r.money===4747 && r.exp===0 && r.owner_zone===2 && (!r.locks||r.locks.length<=4));
    }
    record.rows=rows;write();
    await until(async()=>!(await t.ops.snapshot()).blockers.length,'drain');
    await command('finish');await until(()=>t.old.exitCode===0,'source stop',20000);
    write();console.log(rehearsal?'verified reminder rehearsal':'verified 30 minutes',record.completed-record.started);
}
lab(duration,{duration:true}).catch(e=>{console.error(e.stack);process.exitCode=1;});
