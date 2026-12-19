'use strict';
const assert=require('node:assert/strict');
const {until,lobby,enter,delay,P}=require('./client.cjs');
async function prepared(t,zone='z1',seed=''){
    const login=await lobby(t.urls);
    if(seed) await t.sql('UPDATE characters SET '+seed+' WHERE character_id=?',[login.id]);
    const person=await enter(await login.select(),t.urls[zone]);
    t.users.push(person);
    return person;
}
async function notice(person,kind,ms=12000){
    const packet=await until(()=>{
        const at=person.messages.findIndex(p=>p.type===P.MSG.S2C_UPDATE && p.kind===kind);
        if(at>=0)return person.messages.splice(at,1)[0];
        if(person.ws.readyState>1)throw Error('disconnected before notice '+kind);
    },'notice '+kind,ms);
    if(kind===1||kind===3)person.send(P.enc.updateReply(kind,packet.wave));
    return packet;
}
async function transfer(t,person,dest,check=true){
    const frozen=await person.take(P.MSG.S2C_UPDATE,t.moveTimeout||32000);
    if(frozen.kind!==2){
        if(frozen.kind===1)person.send(P.enc.updateReply(1,frozen.wave));
        return transfer(t,person,dest,check);
    }
    const begin=frozen.receivedAt;
    const next=await person.take(1096);
    assert.equal(next.wsAddr,t.urls[dest]);
    person.close();
    if(t.beforeArrival)await t.beforeArrival(person);
    const game=await enter({...next,zoneWs:next.wsAddr,id:person.id,user:person.user},next.wsAddr);
    t.users.push(game);
    await notice(game,3);
    await notice(game,4);
    game.elapsed=performance.now()-begin;
    game.started=begin;
    game.handoff=next.receivedAt-begin;
    if(check){
        const a=person.me,b=game.me;
        assert(Math.abs(a.x-b.x)<0.001 && Math.abs(a.y-b.y)<0.001 && a.hp===b.hp);
    }
    return game;
}
module.exports={prepared,notice,transfer};
