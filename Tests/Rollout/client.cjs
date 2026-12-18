'use strict';
const assert = require('node:assert/strict');
const {once} = require('node:events');
const {randomBytes} = require('node:crypto');
const {setTimeout:delay} = require('node:timers/promises');
const WS = require('ws');
const P = require('../../WebClient/proto.js');
require('../../WebClient/proto-lobby.js');
const L = global.LobbyProto;

// 번호가 겹치면 수신 switch에서 뒤쪽 패킷은 해석할 수 없다.
const packetIds=Object.values(P.MSG);
assert.equal(new Set(packetIds).size,packetIds.length,'중복된 게임 패킷 번호');

async function until(read, name, timeout=10000) {
    const end=Date.now()+timeout;
    while(Date.now()<end){
        const r=await read();
        if(r) return r;
        await delay(40);
    }
    throw new Error('timeout '+name);
}
async function socket(url, proto) {
    const ws=new WS(url);
    const messages=[];
    const decoder=new proto.Reassembler(p=>{
        Object.defineProperty(p,'receivedAt',{value:performance.now()});
        messages.push(p);
    });
    ws.on('message', data=>decoder.push(data));
    if(proto===P){
        const heartbeat=setInterval(()=>{ if(ws.readyState===1)ws.send(P.enc.heartbeat()); },15000);
        heartbeat.unref();
        ws.once('close',()=>clearInterval(heartbeat));
    }
    await once(ws,'open',{signal:AbortSignal.timeout(4000)});
    ws.on('error',()=>{});
    return {ws, messages, send:b=>ws.send(b), close:()=>ws.close(),
        take(type, timeout){return until(()=>{
            const i=messages.findIndex(p=>p.type===type);
            if(i!==-1) return messages.splice(i,1)[0];
            if(ws.readyState>1) throw new Error('closed waiting for '+type);
        }, 'packet '+type,timeout);}
    };
}
function name(){ return 'u'+randomBytes(6).toString('hex'); }
async function lobby(urls,user=name()){
    const a=await socket(urls.account,L);
    a.send(L.enc.accountLogin(user));
    const auth=await a.take(2001);
    a.close();
    assert.equal(auth.result,'OK','account');
    const c=await socket(urls.character,L);
    c.send(L.enc.charLogin(auth.token));
    assert.equal((await c.take(2101)).result,'OK','token');
    const roster=await c.take(2102);
    let id=roster.rows[0]?.id;
    if(!id){
        // 같은 시험 DB에 남은 이름과 겹친 경우에만 새 난수 이름을 시도한다.
        for(let attempt=0;!id;attempt++){
            const nickname=randomBytes(8).readBigUInt64LE().toString(36).padStart(6,'0').slice(-6);
            c.send(L.enc.charCreate({slot:0,name:nickname,job:1,
                look:{gender:1,skin:1,hair:1,top:1,bottom:1}}));
            const created=await c.take(2104);
            if(created.result==='TAKEN' && attempt<2){console.log('fixture name collision',nickname);continue;}
            assert.equal(created.result,'OK','create');
            id=created.characterId;
            assert(id);
        }
    }
    return {user,id,c,async select(expected='OK'){
        c.send(L.enc.charSelect(id));
        const ticket=await c.take(2110);
        c.close();
        assert.equal(ticket.result,expected,'select');
        return {user,id,...ticket};
    }};
}
async function enter(ticket,expected){
    assert.equal(ticket.zoneWs,expected);
    const g=await socket(ticket.zoneWs,P);
    g.send(P.enc.enterGame(0,ticket.enterCode));
    g.me=await g.take(1004);
    g.id=ticket.id;
    g.user=ticket.user;
    return g;
}
module.exports={until,socket,lobby,enter,name,delay,P,L};
