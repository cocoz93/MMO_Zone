'use strict';
const assert=require('node:assert/strict');
const {lab}=require('./lab.cjs');
const {until,delay,name,lobby,enter,P}=require('./client.cjs');
const {notice,transfer}=require('./moves.cjs');
const {controller}=require('../../Tools/Rollout/control.cjs');

const {operator,certify,sample,capture}=require('./approval.cjs');
async function fleet(t){
    const {run,other,sql,urls,users,launch}=t;
    const a=t.ops,b=controller(sql,other);
    const synced=async (ops,n=5)=>until(async()=>{
        const s=await ops.snapshot();
        return s.nodes.length===n && s.nodes.every(x=>x.live && x.revision===s.row.revision &&
            (![-1,-2].includes(x.node)||x.synced===(n===5?3:1)));
    },'shared server registration '+(await ops.read()).id,7500);
    const second=launch('z3','MMO',3,1);
    await synced(b,4);
    assert.equal(second.exitCode,null);
    console.log('verified shared lobby and world');
    const make=async slot=>{
        for(;;){
            const user=name();
            const id=(await sql('INSERT INTO accountdb_test.accounts(login_name) VALUES (?)',[user])).insertId;
            if(id%2===slot)return lobby(urls,user);
        }
    };
    const join=async (l,dst)=>{
        const g=await enter(await l.select(),urls[dst]);users.push(g);return g;
    };
    if(process.argv[2]==='partycap')return require('./partycap.cjs').partycap(t,{a,b,make,join,synced});
    const initial=await make(0);
    const forward=process.argv[2]==='forward';
    if(forward){
        await sql('UPDATE characters SET map_id=0,x=42,y=40,level=50,job=2,hp=800 WHERE character_id=?',[initial.id]);
        await sql('INSERT INTO inventory(character_id,slot,item_id,count) VALUES (?,100,1,4)',[initial.id]);
    }
    const one=await join(initial,'z1'),two=await join(await make(1),'z3');
    if(forward)await require('./forward.cjs').consume(one,200,3);
    const cmd=async (ops,action,result='ok')=>{
        const r=await ops.command(action,(await ops.read()).revision,operator('시험 '+action));
        assert.equal(r.result,result,action);
        if(action!=='finish')await synced(ops);return r;
    };
    t.firstTarget=t.target();launch('z4','MMO',4,2);
    await synced(a);await synced(b);
    const approve=await certify(t,join,cmd,a,b);
    if(process.argv[2]==='prespawn')return require('./settle.cjs').beforeSpawn(t,{a,join,synced,cmd,one,ttl});
    if(process.argv[2]==='settle')return require('./settle.cjs').settlement(t,{a,make,join,synced,cmd,one});
    const stale=(await a.read()).revision;
    const duplicate=operator('명령 번호 재사용');
    await assert.rejects(a.command('switch',stale,{...duplicate,role:'viewer'}),/권한/);
    await a.command('switch',stale,duplicate);await synced(a);
    await assert.rejects(a.command('start',(await a.read()).revision,duplicate),{code:'ER_DUP_ENTRY'});
    assert.equal((await a.read()).phase,1);
    await assert.rejects(a.command('start',stale,operator('지난 명령')));
    await cmd(a,'start');await notice(one,1);
    await cmd(a,'pause');
    assert.equal((await b.read()).phase,0);
    const late=await make(1);
    await sql('UPDATE characters SET map_id=1,x=60,y=61,level=60,job=2,hp=6000,mp=300 WHERE character_id=?',[late.id]);
    const visitor=await join(late,'z3');
    const monster=await until(()=>visitor.messages.flatMap(p=>p.type===1005?[p]:p.type===1020?p.entries:[])
        .find(p=>p.displayChar===1 && p.defId===111 && Math.hypot(p.x-60,p.y-61)<4),'B monster');
    const hit=async()=>{
        visitor.send(P.enc.attack(monster.playerId));
        const result=await until(()=>visitor.messages.findLast(p=>p.type===1024 && p.attackerId===visitor.me.playerId &&
            p.targetId===monster.playerId && p.damage>0),'B damage');
        visitor.messages.splice(visitor.messages.indexOf(result),1);
    };
    await hit();
    await cmd(a,'resume');
    const arrived=await transfer(t,one,'z2');
    await until(async()=>!(await a.snapshot()).blockers.length,'no pending',12000);
    await cmd(a,'finish');
    await until(()=>t.old.exitCode===0,'finished',18000);
    assert.equal((await b.read()).phase,0);
    console.log('verified independent switch pause resume finish');
    const done=await capture(t,'canary');
    assert.equal(done.groups[0].audit.problems.length,0);
    await require('./operator.cjs').check(t,done);
    if(forward){
        await assert.rejects(a.command('next',(await a.read()).revision,operator('동시 3버전 거절',
            {build:3,boot:987654321})),/선행 배포/);
    }
    if(forward || process.argv[2]==='expand'){
        if(forward)await require('./forward.cjs').consume(arrived,200,2);
        const candidate=await sample(t,join,t.probe,'z2',run);
        const reference=await sample(t,join,t.secondProbe,'z4',other);
        await approve(b,reference,candidate);
        await cmd(b,'switch');await cmd(b,'start');
        const pair=await Promise.all([two,visitor].map(async g=>{
            await notice(g,1);
            const next=await transfer(t,g,'z4',g!==visitor);
            // 전투 중에는 최초 접속 시점에서 체력이 변한다. 최종 저장을 도착 패킷과 대조한다.
            if(g===visitor){
                const [saved]=await sql('SELECT hp,x,y,owner_zone FROM characters WHERE character_id=?',[g.id]);
                assert(saved.owner_zone===4 && saved.hp===next.me.hp && saved.hp>0 &&
                    Math.hypot(saved.x-next.me.x,saved.y-next.me.y)<.01);
            }
            return next;
        }));
        assert(pair.length===2);
        await until(async()=>!(await b.snapshot()).blockers.length,'B drained',10000);
        await cmd(b,'finish');await until(()=>second.exitCode===0,'finished B',18000);
        const result=await capture(t,'expanded');
        assert.deepEqual(result.groups.map(x=>[x.row.phase,x.counts.arrived,x.audit.problems.length]),[[5,1,0],[5,2,0]]);
        // 복구 시험에 필요한 실행별 장부의 사본만 변경한다.
        await sql('START TRANSACTION');
        try{
            await sql('DELETE FROM zone_release WHERE deployment=? AND char_id=? AND wave<>0',[run,one.id]);
            const broken=await require('../../Tools/Rollout/operations.cjs').ledger(sql,run);
            assert(broken.problems.some(x=>x.why==='출발지 저장 누락'));
        }finally{await sql('ROLLBACK');}
        console.log('verified two waves, offline reconciliation detects missing receipt');
        if(forward)await require('./forward.cjs').cycle(t,{a,b,arrived,pair,join,cmd,synced,approve});
        return;
    }
    const active=t.firstTarget;
    assert(active.kill());
    await until(async()=> (await a.read()).phase===6,'isolation',6500);
    assert.equal((await b.read()).phase,0);
    assert.equal((await sql('SELECT halted FROM zone_fleet WHERE id=?',[run]))[0].halted,0);
    assert.equal((await sql('SELECT node FROM zone_lease WHERE char_id=?',[arrived.id]))[0].node,2);
    await hit();
    console.log('verified B damage on pause and after isolation');
    const oldB=two.me;
    two.send(P.enc.moveStart(2,oldB.x,oldB.y));await delay(400);two.close();
    await until(async()=>!(await sql('SELECT 1 FROM zone_lease WHERE char_id=?',[two.id])).length,'B saved');
    const rejoined=await join(await lobby(urls,two.user),'z3');
    assert(Math.hypot(rejoined.me.x-oldB.x,rejoined.me.y-oldB.y)>.05);
    assert.equal(visitor.ws.readyState,1);
    console.log('verified isolated A and B saved/rejoined');
    const blocked=await capture(t,'isolated');
    assert(blocked.groups[0].audit.problems.some(x=>x.why==='소유자 소실 또는 불일치'));
    await assert.rejects(approve(b,{},{}),/대조 필요/);
    await assert.rejects(b.command('switch',(await b.read()).revision,operator('격리 후 전환 거절')),/대조 필요/);
    await a.command('emergency',(await a.read()).revision,operator('전체 점검'));
    await until(async()=> (await b.read()).phase===4,'global emergency');
    await notice(rejoined,6);
    assert((await capture(t,'halted')).halted);console.log('verified global emergency');
}
const cap=process.argv[2]==='partycap';
const ttl=cap?2:['settle','prespawn'].includes(process.argv[2])?8:null;
lab(fleet,{fleet:true,limit:cap?4:0,ttl,route:cap}).catch(e=>{console.error(e.stack);process.exitCode=1;});
