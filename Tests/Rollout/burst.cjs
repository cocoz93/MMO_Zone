'use strict';
const fs=require('node:fs'),path=require('node:path');
const assert=require('node:assert/strict');
const {lab}=require('./lab.cjs');
const {ready}=require('./switch.cjs');
const {notice,transfer}=require('./moves.cjs');
const {until,delay,socket,lobby,enter,P,L}=require('./client.cjs');
const {UpdateRetry}=require('../../WebClient/update-retry.js');

const count=Number(process.env.ROLL_USERS);
assert(Number.isInteger(count) && count>=2 && count<=1024);
async function burst(t){
    const {sql,urls,run}=t;
    const guests=[];
    for(let i=0;i<count;i+=8){
        guests.push(...await Promise.all(Array.from({length:Math.min(count-i,8)},async(_,k)=>{
            const login=await lobby(urls),money=6000+i+k;
            const [map,x,y]=[[0,40,41],[17,7,34],[18,73,32],[19,29,70],[20,21,14],[21,55,38],[22,41,70],[23,10,34],[24,15,75]][(i+k)%9];
            await sql('UPDATE characters SET map_id=?,x=?,y=?,money=? WHERE character_id=?',[map,x,y,money,login.id]);
            const ticket=await login.select(),{key}=await login.c.take(2112);
            const g=await enter(ticket,urls.z1);
            t.users.push(g);
            return {g,key,id:login.id,money};
        })));
    }
    console.log('signed in',guests.length);
    t.moveTimeout=100000;
    await ready(t);
    await t.command('switch');await t.synced();await t.command('start');
    const wave=(await t.row()).announced;
    await Promise.all(guests.map(async p=>{
        assert.equal((await notice(p.g,1,30000)).wave,wave);
        p.dest=await transfer(t,p.g,'z2',false);
    }));
    // 조작 재개 응답이 이용자에게 전달되기 직전의 단절을 모의한다. 마지막 응답은 시험기가 확인만 하고 복구 상태를 유지한다.
    const old=t.relays.z2;
    assert(old.kill());
    await until(()=>old.signalCode||old.exitCode!==null,'relay down');
    await until(()=>guests.every(p=>p.dest.ws.readyState>1),'all dropped');
    const tally=async()=> (await sql('SELECT COUNT(*) n FROM zone_lease WHERE deployment=?',[run]))[0].n;
    await until(async()=>await tally()===0,'all disconnected',20000);
    const relay=t.relay('z2');
    await delay(450);
    assert.equal(relay.exitCode,null);
    const start=performance.now();
    const results=await Promise.all(guests.map(async({id,key})=>{
        const retry=new UpdateRetry();
        let first;
        for(;;){
            await new Promise((resolve,reject)=>retry.schedule(wave,resolve,()=>reject(Error('expired'))));
            first??=Math.round(performance.now()-start);
            const c=await socket(urls.character,L);
            c.send(L.enc.recover(id,key,wave));
            const grant=await c.take(2110);
            c.close();
            if(grant.result==='BUSY')continue;
            assert.equal(grant.result,'OK');
            assert.equal(c.messages.find(p=>p.type===2114)?.wave,wave);
            const g=await enter({...grant,id},urls.z2);
            t.users.push(g);
            g.send(P.enc.channelListReq(0));
            assert.equal((await g.take(1094)).zoneServerId,2);
            return {first,attempts:retry.attempt,elapsed:Math.round(performance.now()-start)};
        }
    }));
    assert.equal(await tally(),count);
    const rows=await sql('SELECT l.char_id,l.node,l.owner_seq,c.money,c.owner_zone,c.owner_seq saved,t.stage,k.verified '+
        'FROM zone_lease l JOIN characters c ON c.character_id=l.char_id JOIN zone_transfer t USING(deployment,char_id) '+
        'JOIN zone_cargo k ON k.deployment=l.deployment AND k.char_id=l.char_id AND k.wave=t.wave WHERE l.deployment=?',[run]);
    const ledger=new Map(rows.map(r=>[String(r.char_id),r]));
    assert.equal(rows.length,count);assert.equal(ledger.size,count);
    for(const {id,money} of guests){
        const r=ledger.get(String(id));
        assert(r && r.money===money && r.node===2 && r.owner_zone===2 && r.owner_seq===3 &&
            r.saved===3 && r.stage===3 && r.verified===1,'owner, money, transfer and cargo');
    }
    const [saves]=await sql('SELECT COUNT(*) n FROM zone_release WHERE deployment=? AND wave=?',[run,wave]);
    assert.equal(saves.n,count);
    // 재연결이 집중되면 자동 일시정지될 수 있다. 저장·인수·정원을 모두 대조하고 운영자 재개를 모의한다.
    await until(async()=>{
        const s=await t.ops.snapshot();
        if(![2,3].includes(s.row.phase))throw Error('unexpected phase '+s.row.phase);
        if(s.counts.arrived!==count || s.counts.unknown)return false;
        return !s.blockers.length || (s.row.phase===3 && s.blockers.length===1 && s.blockers[0]==='이전 진행 단계가 아님');
    },'all ready for review',20000);
    const paused=(await t.row()).phase===3;
    if(paused){
        await t.command('resume');
        await t.synced();
        console.log('verified explicit resume after burst');
    }
    await until(async()=>!(await t.ops.snapshot()).blockers.length,'finish');
    await t.command('finish');await until(()=>t.old.exitCode===0,'retired',20000);
    fs.writeFileSync(path.join(t.dir,'burst.json'),JSON.stringify({run,count,saves:saves.n,paused,results},null,2));
    console.log('verified relay restart and concurrent recovery',count,Math.max(...results.map(x=>x.elapsed)));
}
lab(burst,{volume:count,adaptive:true}).catch(e=>{console.error(e.stack);process.exitCode=1;});
