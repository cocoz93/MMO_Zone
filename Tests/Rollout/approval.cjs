'use strict';
const assert=require('node:assert/strict');
const path=require('node:path');
const fs=require('node:fs');
const crypto=require('node:crypto');
const {until,delay,lobby,P}=require('./client.cjs');
const {manifest,schema,compare,verify}=require('../../Tools/Rollout/compat.cjs');
const {inspect,judge}=require('../../Tools/Rollout/operations.cjs');

function operator(reason,evidence={}){
    return {actor:'isolated-lab',role:'operator',reason,request:crypto.randomUUID(),evidence};
}
async function ticks(t,zone){
    const res=await fetch('http://127.0.0.1:'+t.monitors[zone]+'/metrics');
    const text=await res.text();assert(res.ok);
    const metric=name=>Number(text.split(/\r?\n/).find(x=>x.startsWith(name+' '))?.split(' ')[1]);
    const total=metric('mmo_tick_duration_seconds_count');
    const within=metric('mmo_tick_duration_seconds_bucket{le="0.04"}');
    assert(Number.isFinite(total) && Number.isFinite(within));
    return {total,within};
}
async function sample(t,join,user,dst,deployment){
    const start=Date.now(),initial=await ticks(t,dst);
    const g=await join(await lobby(t.urls,user),dst);
    g.send(P.enc.moveStart(2,g.me.x,g.me.y));await delay(340);
    const time=performance.now();g.close();
    const saved=await until(async()=>{
        const [p]=await t.sql('SELECT x,y FROM characters c WHERE character_id=? AND NOT EXISTS (SELECT 1 FROM zone_lease l WHERE l.char_id=c.character_id)',[g.id]);
        return p && Math.hypot(p.x-g.me.x,p.y-g.me.y)>.01 && p;
    },'probe logout save');
    const saveP99=performance.now()-time,restart=performance.now();
    const again=await join(await lobby(t.urls,user),dst);
    assert(Math.hypot(again.me.x-saved.x,again.me.y-saved.y)<.01);
    again.send(P.enc.channelListReq(0));await again.take(1094);
    const inputP99=performance.now()-restart;
    again.close();
    await until(async()=>!(await t.sql('SELECT 1 FROM zone_lease WHERE char_id=?',[g.id])).length,'probe lease');
    const final=await ticks(t,dst),count=final.total-initial.total;
    return {scenario:'probe save and rejoin',deployment,start,end:Date.now(),logins:2,resumes:1,ticks:count,
        longTicks:count-final.within+initial.within,loginFailures:0,resumeFailures:0,inputP99,saveP99,
        unknown:0,duplicate:0,lost:0,rewardErrors:0};
}
// 이 수치는 결정을 시험하기 위한 입력이다. 운영 승인에 사용하지 않는다.
const policy={samples:1,observeMs:200,maxAgeMs:60000,loginFailureRate:0,resumeFailureRate:0,inputP99:5000,
    saveP99:5000,longTickRate:1,maxRatio:100};
async function certify(t,join,cmd,a,b){
    const {sql,base,run,other}=t,root=path.resolve(__dirname,'../..');
    const build=k=>manifest(root,path.join(base,'hosts','fleet',k));
    const old=build('z1'),next=build('z2'),contract=await schema(sql);
    const signature=compare(old,next);
    for(const key of ['packets','storage','tables','heal']){
        const bad=structuredClone(next);delete bad[key][Object.keys(bad[key])[0]];
        assert.throws(()=>compare(old,bad),/incompatible/);
    }
    const changed=structuredClone(next);changed.heal[1]=350;
    assert.throws(()=>compare(old,changed),/incompatible/);compare(old,changed,{1:350});
    assert.equal(compare(build('z3'),build('z4')),signature);
    await assert.rejects(verify(sql,await a.read(),old,next,contract),/재입장/);
    const candidate=await sample(t,join,t.probe,'z2',run);
    const reference=await sample(t,join,t.secondProbe,'z4',other);
    for(const ops of [a,b]){
        const r=await ops.read();
        assert.equal(r.verified,0);
        await cmd(ops,'switch','refused');
        const live=await ops.read();
        await assert.rejects(verify(sql,live,old,next,'incompatible'),/DB 계약/);
        if(ops===a){
            const write=(name,body)=>{
                const f=path.join(t.dir,name+'.json');fs.writeFileSync(f,JSON.stringify(body));return f;
            };
            const request=write('verify',{...operator('호환성 검사'),revision:live.revision,deployment:live.id,
                from:write('from',old),to:write('to',next),contract});
            const result=JSON.parse(await require('./operator.cjs').cli(t,'verify',request));
            assert.equal(result.signature,signature);
        }else{
            await assert.rejects(verify(sql,live,old,next,contract),/기동된/);
            await verify(sql,live,build('z3'),build('z4'),contract);
        }
        await cmd(ops,'switch','refused');
    }
    for(const change of [{resumes:1.5},{scenario:' '},{longTicks:999999},{start:1,end:500},{ticks:0},{inputP99:9000},{unknown:1},{lost:1},{duplicate:1},{rewardErrors:1},{resumes:0},{saveP99:undefined}])
        assert(judge(reference,{...candidate,...change},policy).length);
    assert(judge(reference,candidate,{}).length);
    const approve=async (ops,ref,sample,extra={})=>{
        const r=await ops.read();
        const proof={signature,boot:r.target_boot,deployment:r.id,reference:ref,candidate:sample,policy,...extra};
        return ops.command('approve',r.revision,operator('시험 배포 승인',proof));
    };
    await assert.rejects(approve(b,reference,candidate),/선행 묶음/);
    await assert.rejects(approve(a,candidate,candidate),/대조군/);
    await assert.rejects(approve(a,reference,candidate,{policy:{}}),/기준/);
    await assert.rejects(approve(a,reference,{...candidate,lost:1}),/대조 실패/);
    await assert.rejects(approve(a,reference,candidate,{boot:0}),/기동 번호/);
    assert.equal((await approve(a,reference,candidate)).result,'approved');
    await cmd(a,'switch');await cmd(a,'undo');
    await assert.rejects(a.command('switch',(await a.read()).revision,operator('지난 승인 사용 거절')),/새 승인 필요/);
    assert.equal((await approve(a,reference,candidate)).result,'approved');
    console.log('verified compatibility, mismatches, empty metrics and canary checks');
    return approve;
}
async function capture(t,label){
    const data=await inspect(t.sql,t.run);
    fs.writeFileSync(path.join(t.dir,label+'.json'),JSON.stringify(data,null,2));
    return data;
}
module.exports={operator,certify,sample,capture,ticks};
