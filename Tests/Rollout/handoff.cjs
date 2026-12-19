'use strict';
const assert=require('node:assert/strict');
const {lab}=require('./lab.cjs');
const {ready}=require('./switch.cjs');
const {notice}=require('./moves.cjs');
const {until,delay,P,L,socket,lobby,enter}=require('./client.cjs');
const mode=process.argv[2];
async function handoff(t){
    const {users,sql,urls,run,command,synced}=t;
    const login=await lobby(urls);
    const {id}=login;
    await sql('UPDATE characters SET map_id=0,x=40,y=42,money=2211,hp=800 WHERE character_id=?',[id]);
    const ticket=await login.select();
    const secret=await login.c.take(2112);
    assert.equal(secret.id,id);
    const source=await enter(ticket,urls.z1);
    users.push(source);
    const owner=async()=> (await sql('SELECT owner_seq,owner_zone,money,x,y FROM characters WHERE character_id=?',[id]))[0];
    const moves=()=>sql('SELECT src,dst,stage,owner_seq FROM zone_transfer WHERE deployment=? AND char_id=?',[run,id]);
    const leases=()=>sql('SELECT node,owner_seq FROM zone_lease WHERE deployment=? AND char_id=?',[run,id]);
    const initial=await owner();
    const target=await ready(t);
    await command('switch');await synced();await command('start');
    let n;
    if(mode==='lostnotice'){
        n=await source.take(P.MSG.S2C_UPDATE);
        assert.equal(n.kind,1);
        // 첫 공지에 응답하지 않는다. 재통지 전에는 저장이나 이전이 시작되면 안 된다.
        const second=await notice(source,1);
        assert(second.receivedAt-n.receivedAt>=1750 && second.wave===n.wave);
        assert.equal((await moves()).length,0);
    }else n=await notice(source,1);
    const freeze=await notice(source,2);
    const move=await source.take(1096);
    assert.equal(move.wsAddr,urls.z2);
    assert.equal(freeze.wave,n.wave);
    source.close();
    await until(async()=> (await moves())[0]?.stage===1,'committed outgoing');
    assert.deepEqual(await leases(),[{node:1,owner_seq:initial.owner_seq}]);
    await command('finish','refused');
    const recover=async(wave=n.wave)=>{
        const c=await socket(urls.character,L);
        c.send(L.enc.recover(id,secret.key,wave));
        const grant=await c.take(2110);c.close();
        const confirmed=c.messages.find(p=>p.type===2114);
        return {...grant,id,confirmed:confirmed?.wave};
    };
    const rejected=async code=>{
        const g=await socket(urls.z2,P);
        g.send(P.enc.enterGame(0,code));
        await until(()=>g.ws.readyState>1,'expired or used ticket',5500);
        assert(!g.messages.some(p=>p.type===1004));
    };
    async function halt(expected){
        const before=await owner(),current=await leases(),transfers=await moves();
        assert(current.length===1 && current[0].node===expected);
        assert.equal(transfers[0].stage,expected);
        assert.equal(before.owner_zone,expected);
        target.kill();
        await until(async()=> (await t.row()).phase===4,'global stop');
        await assert.rejects(t.ops.command('resume',(await t.row()).revision));
        await assert.rejects(t.ops.command('finish',(await t.row()).revision));
        await delay(1200);
        assert.equal((await t.row()).phase,4);
        assert.deepEqual(await owner(),before);
        assert.deepEqual(await leases(),current);
        assert.deepEqual(await moves(),transfers);
        console.log('halted, pending',mode,current[0].node,transfers[0].stage);
    }
    if(mode==='beforeclaim')return halt(1);
    let grant={id,zoneWs:move.wsAddr,enterCode:move.enterCode};
    if(mode==='expired'){
        await delay(2250);
        await rejected(grant.enterCode);
        assert.equal((await recover(n.wave-1)).result,'BUSY');
        const replies=await Promise.all([recover(),recover()]);
        assert.deepEqual(replies.map(r=>r.result).sort(),['BUSY','OK']);
        grant=replies.find(r=>r.result==='OK');
    }
    let dest=await enter(grant,urls.z2);
    users.push(dest);
    const first=await dest.take(P.MSG.S2C_UPDATE);
    assert.equal(first.kind,3);
    assert.equal(first.wave,n.wave);
    if(mode==='afterclaim')return halt(2);
    if(mode==='retryarrival'){
        // 인수 회신이 유실된 뒤 도착지 연결마저 끊어진 경우
        const again=await dest.take(P.MSG.S2C_UPDATE);
        assert(again.kind===3 && again.wave===first.wave);
        await command('finish','refused');
        dest.close();
        await until(async()=>!(await leases()).length,'release before retry');
        await delay(450);
        grant=await recover();
        assert.equal(grant.result,'OK');
        dest=await enter(grant,urls.z2);users.push(dest);
        await notice(dest,3);
    }else dest.send(P.enc.updateReply(3,first.wave));
    await until(async()=> (await moves())[0]?.stage===3,'confirmed');
    if(mode==='lostcomplete'){
        // 유저가 도착 응답을 보냈지만 마지막 조작 재개 메시지를 받지 못한 상태에서 연결이 끊겼다.
        dest.close();
        await until(async()=>!(await leases()).length,'release after arrival');
        await delay(450);
        grant=await recover();
        assert.equal(grant.result,'OK','must be able to resume after completion response loss');
        dest=await enter(grant,urls.z2);users.push(dest);
    }
    if(mode==='lostcomplete')assert.equal(grant.confirmed,n.wave);
    else { assert(!grant.confirmed);await notice(dest,4); }
    dest.send(P.enc.channelListReq(0));
    assert.equal((await dest.take(1094)).zoneServerId,2);
    const after=await owner();
    assert.equal(after.owner_seq,initial.owner_seq+(['retryarrival','lostcomplete'].includes(mode)?2:1));
    assert(after.money===2211 && after.owner_zone===2 && after.x===initial.x && after.y===initial.y);
    assert.equal((await moves()).length,1);
    assert.deepEqual(await leases(),[{node:2,owner_seq:after.owner_seq}]);
    await rejected(move.enterCode);
    await rejected(grant.enterCode);
    assert.equal((await recover()).result,'BUSY');
    await until(async()=>!(await t.ops.snapshot()).blockers.length,'drain');
    await command('finish');await until(()=>t.old.exitCode===0,'shutdown',20000);
    console.log('single owner after',mode,after.owner_seq);
}
lab(handoff,{ttl:mode==='expired'?2:null}).catch(e=>{console.error(e.stack);process.exitCode=1;});
