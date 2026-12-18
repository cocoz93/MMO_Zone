'use strict';
const assert=require('node:assert/strict');
const {until,delay,lobby,enter,P,L,socket}=require('./client.cjs');
const {notice}=require('./moves.cjs');
const {certify,capture}=require('./approval.cjs');

async function partycap(t,{a,b,make,join,synced}){
    const {sql,urls,routed}=t;
    const pair=await Promise.all(routed.map(async user=>{
        const login=await lobby(urls,user);
        await sql('UPDATE characters SET map_id=0,x=42,y=41,hp=800,level=50 WHERE character_id=?',[login.id]);
        const g=await join(login,'z1');
        const {key}=await login.c.take(2112);
        return {g,key};
    }));
    const [one,two]=pair.map(x=>x.g);
    one.send(P.enc.partyRequest(two.me.playerId));
    const request=await two.take(1056);
    two.send(P.enc.partyAnswer(request.requestId,true));
    const party=await until(()=>one.messages.find(p=>p.type===1059 && p.count===2),'formed party');
    t.target();t.launch('z4','MMO',4,2);await synced(a);await synced(b);
    const cmd=async(ops,action,result='ok')=>{
        const r=await ops.command(action,(await ops.read()).revision,require('./approval.cjs').operator('정원 '+action));
        assert.equal(r.result,result);if(action!=='finish')await synced(ops);
    };
    await certify(t,join,cmd,a,b);
    await cmd(a,'switch');
    // 시작할 때 여유 한 자리를 둔다. 이후 그 자리가 일반 접속으로 채워지는 상황이다.
    const guest=await join(await make(0),'z2');
    await cmd(a,'start');
    await join(await make(0),'z2');
    await until(async()=> (await a.snapshot()).nodes.find(n=>n.node===2)?.sessions===2,'half full');
    await (await make(0)).select('ZONE_FULL');
    const wave=(await a.read()).announced;
    await Promise.all(pair.map(async({g})=>{
        assert.equal((await notice(g,1)).wave,wave);
        await notice(g,2);
        const out=await g.take(1096);assert.equal(out.wsAddr,urls.z2);
        g.close();
    }));
    // 두 장의 입장권을 모두 만료시킨다. 출발지도 비워져 장부의 예약만 남는다.
    await delay(2700);
    await until(async()=>{
        const d=await a.snapshot();
        return d.nodes.every(n=>!n.tickets) && d.nodes.find(n=>n.node===1)?.sessions===0 &&
            d.moves.length===2 && d.moves.every(m=>m.stage===1);
    },'saved party seats');
    await (await make(0)).select('ZONE_FULL');
    const arrived=await Promise.all(pair.map(async({g,key})=>{
        const c=await socket(urls.character,L);
        c.send(L.enc.recover(g.id,key,wave));
        const grant=await c.take(2110);c.close();
        assert.equal(grant.result,'OK');
        const dst=await enter({...grant,id:g.id},urls.z2);
        t.users.push(dst);
        await notice(dst,3);await notice(dst,4);
        return dst;
    }));
    for(const g of arrived){
        const state=await until(()=>g.messages.find(p=>p.type===1059 && p.count===2 && p.partyId===party.partyId),'same party');
        assert.equal(state.partyId,party.partyId);
        const map=await g.take(1010);
        assert.equal(map.mapId,0);assert.equal(map.channelIndex,0);
    }
    await until(async()=>{
        const s=await a.snapshot();
        return s.counts.arrived===2 && s.nodes.find(n=>n.node===2).sessions===4;
    },'party arrived at capacity',12000);
    const result=await capture(t,'partycap'),dst=result.groups[0].nodes.find(n=>n.node===2);
    assert.equal(dst.capacity,4);assert.equal(dst.sessions,4);
    assert.equal(result.groups[0].counts.arrived,2);
    assert.deepEqual(result.groups[0].audit.problems,[]);
    const phase=result.groups[0].row.phase;
    assert([2,3].includes(phase));
    assert.deepEqual(result.groups[0].blockers,phase===3?['이전 진행 단계가 아님','도착지 정원 부족']:['도착지 정원 부족']);
    await assert.rejects(cmd(a,'finish'),/잔여 작업/);
    guest.close();
    await until(async()=> (await a.snapshot()).nodes.find(n=>n.node===2)?.sessions===3,'spare capacity',12000);
    if((await a.read()).phase===3)await cmd(a,'resume');
    await until(async()=>!(await a.snapshot()).blockers.length,'after resume',12000);
    await cmd(a,'finish');await until(()=>t.old.exitCode===0,'party drained',18000);
    console.log('verified party affinity, both expired tickets, blocked outsiders and 4/4 seats');
}
module.exports={partycap};
