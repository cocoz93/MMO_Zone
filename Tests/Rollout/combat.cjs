'use strict';
const fs=require('node:fs'),path=require('node:path');
const assert=require('node:assert/strict');
const mysql=require('mysql2/promise');
const {lab}=require('./lab.cjs');
const {ready}=require('./switch.cjs');
const {notice,transfer,prepared}=require('./moves.cjs');
const {until,delay,P}=require('./client.cjs');
const {ticks}=require('./approval.cjs');
const mode=process.argv[2],n=Number(process.env.ROLL_USERS||32);
assert(['control','fixed','paced','pressure'].includes(mode) && Number.isInteger(n) && n>=2 && n<=128);
const adaptive=['paced','pressure'].includes(mode);
const pct=(data,p)=>data.slice().sort((a,b)=>a-b)[Math.ceil(data.length*p)-1];

async function battle(t){
    const {command,sql,synced,run,dir}=t;
    t.moveTimeout=32000+n*700;
    const combatants=[],trace=[],actors=new Set(),damage=new Map();
    const pressure=async()=>{
        const [p]=await sql('SELECT allowance,reason,arrival_ms,save_ms,pending,tick_us FROM zone_pressure WHERE deployment=? AND node=1',[run]);
        if(p)trace.push({time:Date.now(),...p});return p;
    };
    await ready(t);
    for(let i=0;i<n;i+=6){
        const batch=await Promise.all(Array.from({length:Math.min(n-i,6)},(_,j)=>
            prepared(t,'z1','map_id=1,x=60,y=61,level=60,job=2,hp=6000,mp=300,money='+(1000+i+j))));
        combatants.push(...batch);
    }
    const a=combatants[0];
    const mob=await until(()=>a.messages.flatMap(p=>p.type===1005?[p]:p.type===1020?p.entries:[]).find(p=>p.displayChar===1 && p.defId===111 && Math.hypot(p.x-60,p.y-61)<4),'target');
    console.log("spawn",mob.playerId,mob.x,mob.y,a.me.playerId,a.me.x,a.me.y);
    const first=await ticks(t,'z1');
    const observe=()=>{
        for(const g of combatants){
            for(let i=g.messages.length-1;i>=0;i--){
                const p=g.messages[i];
                if(p.type!==1024)continue;
                g.messages.splice(i,1);
                if(p.targetId!==mob.playerId||p.damage<=0||p.attackerId!==g.me.playerId)continue;
                actors.add(p.attackerId);
                damage.set(p.remainHp,{attacker:p.attackerId,amount:p.damage,remaining:p.remainHp,at:p.receivedAt});
            }
            if(g.ws.readyState===1 && !g.messages.some(p=>p.type===P.MSG.S2C_UPDATE&&p.kind===2))
                g.send(P.enc.attack(mob.playerId));
        }
    };
    const attacks=setInterval(observe,400);
    let lock;
    try{
        try{await until(()=>actors.size===n,'each actor dealt damage',8000);}
        catch(e){console.log('attack sample',actors.size,damage.size,a.messages.filter(p=>p.type===1023).slice(-2));throw e;}
        const inputs=await Promise.all(combatants.map(async g=>{
            const at=performance.now();g.send(P.enc.channelListReq(0));await g.take(1094);return performance.now()-at;
        }));
        if(mode==='pressure'){
            lock=await mysql.createConnection({host:'127.0.0.1',port:Number(process.env.MYSQL_TCP_PORT),database:'gamedb_test',
                user:'root',password:process.env.MYSQL_PWD});
            await lock.beginTransaction();
            const [rows]=await lock.query('SELECT character_id FROM characters WHERE character_id IN (?) FOR UPDATE',[combatants.map(g=>g.id)]);
            assert.equal(rows.length,n);
        }
        const started=Date.now(),timer=performance.now();
        let elapsed=0,latencies=[],saves=[],end;
        if(mode==='control'){
            await delay(6000);end=await ticks(t,'z1');
        }else{
            await command('switch');await synced();await command('start');await synced();
            await Promise.all(combatants.map(g=>notice(g,1)));
            let complete=false;
            const watch=async()=>{
                if(!adaptive)return;
                while(!complete){await pressure();await delay(80);}
            };
            if(lock){
                let once=true;
                t.beforeArrival=async()=>{if(once){once=false;await delay(2200);}};
            }
            const moving=Promise.all(combatants.map(g=>transfer(t,g,'z2',false)));
            moving.catch(()=>{});
            const watcher=watch();
            try{
                if(lock){
                    // 전투 중 자동 저장이 먼저 대기하면 인계 저장을 시작하지 않는다.
                    await until(()=>trace.some(x=>(x.reason==='save' && x.save_ms>=350) ||
                        (x.reason==='pending' && x.pending>=16)),'DB slowdown',11000);
                    await lock.rollback();
                    await until(()=>trace.some(x=>x.reason==='arrival' && x.arrival_ms>=1500),'arrival slowdown',9000);
                }
                const joined=await moving;
                latencies=joined.map(g=>Math.round(g.elapsed));
                saves=joined.map(g=>Math.round(g.handoff));
                assert.equal(new Set(joined.map(g=>g.id)).size,n);
            }finally{complete=true;await watcher;}
            end=await ticks(t,'z1');
            elapsed=Math.round(performance.now()-timer);
            await until(async()=>!(await t.ops.snapshot()).blockers.length,'all arrived');
            const rows=await sql(`SELECT t.char_id,t.stage,c.map_id,c.money,c.owner_zone,c.owner_seq,t.owner_seq src,
                (SELECT COUNT(*) FROM zone_release r WHERE r.deployment=t.deployment AND r.char_id=t.char_id AND r.wave=t.wave) receipts
                FROM zone_transfer t JOIN characters c ON c.character_id=t.char_id WHERE t.deployment=?`,[run]);
            assert.equal(rows.length,n);
            for(const [i,g] of combatants.entries()){
                const v=rows.find(r=>String(r.char_id)===String(g.id));
                assert(v && v.stage===3 && v.map_id===1 && +v.money===1000+i && v.owner_zone===2 && v.owner_seq===v.src+1 && v.receipts===1);
            }
            assert(Array.from(damage.values()).some(d=>d.at>timer),'no attack during switch');
            if(adaptive){
                assert(trace.length && trace.some(x=>x.allowance>1) && trace.every(x=>x.allowance<=8));
                if(lock){
                    console.log('verified pressure',Array.from(new Set(trace.map(x=>x.reason))));
                    const i=trace.findLastIndex(x=>x.reason==='arrival');
                    assert(i>=0 && trace.slice(i+1).some(x=>x.reason==='steady'),'no recovery');
                }
            }
            await command('finish');await until(()=>t.old.exitCode===0,'old stop',20000);
        }
        const count=end.total-first.total;
        assert(count>0 && actors.size===n && damage.size>=n);
        const summary={run,mode,n,started,elapsed,attacking:actors.size,hits:damage.size,ticks:count,over:count-end.within+first.within,
            listP99:Math.ceil(pct(inputs,.99)),freezeP99:pct(latencies,.99)??null,handoffP99:pct(saves,.99)??null,
            maxAllowance:adaptive?Math.max(...trace.map(p=>p.allowance)):mode==='fixed'?1:0};
        fs.writeFileSync(path.join(dir,'combat.json'),JSON.stringify({summary,trace,latencies,saves,inputs,hits:[...damage.values()]}));
        console.log('verified combat',JSON.stringify(summary));
    }finally{
        clearInterval(attacks);
        if(lock){await lock.rollback();await lock.end();}
    }
}
lab(battle,{combat:true,adaptive}).catch(e=>{console.error(e.stack);process.exitCode=1;});
