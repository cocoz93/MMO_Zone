'use strict';
const assert=require('node:assert/strict');
const fs=require('node:fs'),path=require('node:path');
const {lab}=require('./lab.cjs');
const {ready}=require('./switch.cjs');
const {prepared,notice,transfer}=require('./moves.cjs');
const {until,delay,P}=require('./client.cjs');
const {html,serve}=require('../../Tools/Rollout/control.cjs');
const {once}=require('node:events');
const n=Number(process.env.ROLL_USERS||12);
const adaptive=process.argv[2]==='adaptive';
const raw=[];
// 큰 표본에서는 여러 마을로 나눠 한 시야에 들어오는 인원과 이전 처리량을 구분한다.
const towns=[[0,40,41],[17,7,34],[18,73,32],[19,29,70],[20,21,14],[21,55,38],[22,41,70],[23,10,34],[24,15,75]];
const batch=8;
function seed(i){
    const [map,x,y]=towns[i%towns.length];
    return 'map_id='+map+',x='+x+',y='+y+',hp=800,mp=100,money='+(120+i);
}
function stats(a){
    assert(a.length>0 && a.every(x=>Number.isFinite(x) && x>0));
    const s=a.slice().sort((a,b)=>a-b);
    return [.5,.95,.99,1].map(p=>Math.round(s[Math.ceil(p*a.length)-1]));
}
function requireComplete(ids,moves){
    assert(ids.length && moves.length===ids.length);
    assert.equal(new Set(moves.map(m=>m.char_id)).size,ids.length);
    for(const id of ids)assert(moves.some(m=>String(m.char_id)===String(id)&&m.stage===3),'missing '+id);
}
async function metrics(t,z){
    const response=await fetch('http://127.0.0.1:'+t.monitors[z]+'/metrics');
    const text=await response.text();
    assert(response.ok && text.includes('mmo_tick_duration_seconds_count'));
    const counts={};
    for(const line of text.split(/\r?\n/)){
        const [key,value]=line.split(' ');
        if(/^mmo_(tick_duration_seconds|db_save|players_ingame|enter_)/.test(key) && Number.isFinite(+value))counts[key]=+value;
    }
    assert(counts.mmo_tick_duration_seconds_count>0);
    return counts;
}
async function bench(t){
    const {run,ops,synced,sql,command,dir,users}=t;
    const file=name=>path.join(dir,name);
    const server=serve(ops);
    await once(server,'listening');
    const url='http://127.0.0.1:'+server.address().port;
    try{
        const baseline=[];
        t.moveTimeout=Math.max(32000,n*1100+15000);
        for(let i=0;i<n;i+=batch){
            const jobs=Array.from({length:Math.min(batch,n-i)},async(_,j)=>{
                const [map,x,y]=towns[(i+j)%towns.length];
                const start=performance.now();
                const g=await prepared(t,'z1',seed(i+j));
                assert(g.me.x===x && g.me.y===y,'unexpected spawn '+map+' '+g.me.x+','+g.me.y);
                raw.push({mode:'login',ms:performance.now()-start});
                return g;
            });
            baseline.push(...await Promise.all(jobs));
            if(baseline.length%128===0)console.log('signed in',baseline.length);
        }
        console.log('initial login',stats(raw.map(v=>v.ms)));
        const target=await ready(t);
        const wave=async(group,dest)=>{
            const source=dest==='z2'?'z1':'z2';
            const values=async()=>{
                const rows=await sql('SELECT character_id,x,y,map_id,level,exp,hp,mp,money,HEX(room_lockouts) locks,owner_seq FROM characters WHERE character_id IN (?)',[group.map(g=>g.id)]);
                const indexed=new Map(rows.map(r=>[String(r.character_id),r]));
                assert.equal(indexed.size,n);
                return group.map(g=>indexed.get(String(g.id)));
            };
            const before=await values();
            const ids=group.map(p=>p.id);
            const sampleList=async mode=>Promise.all(group.map(async g=>{
                const at=performance.now();
                g.send(P.enc.channelListReq(0));
                const response=await g.take(1094);
                assert.equal(response.zoneServerId,Number(source[1]));
                raw.push({mode:mode+' '+dest,id:g.id,ms:response.receivedAt-at});
            }));
            const idle=await metrics(t,source);
            await sampleList('baseline');
            await delay(1400);
            const t0=await metrics(t,source);
            const r=await command('switch');
            await synced();
            await assert.rejects(ops.command('undo',r.revision-1));
            const state=await (await fetch(url+'/state')).json();
            assert.equal(state.row.revision,r.revision);
            const a=await command('start');
            await Promise.all(group.map(p=>notice(p,1)));
            await synced();
            await sampleList('notice');
            await delay(1250);
            const waiting=await metrics(t,source);
            const started=performance.now();
            let complete=false;
            const newcomers=(async()=>{
                for(let i=0;i<6 || !complete;i++){
                    await delay(i<6?530:2000);
                    let start=performance.now();
                    const g=await prepared(t,dest,seed(i));
                    raw.push({mode:'join '+dest,ms:performance.now()-start,at:start-started});
                    g.close();
                }
            })();
            let finished=0;
            const moving=Promise.all(group.map(async p=>{
                const next=await transfer(t,p,dest);
                next.send(P.enc.channelListReq(0));
                const list=await next.take(1094);
                assert.equal(list.zoneServerId,Number(dest[1]));
                next.elapsed=list.receivedAt-next.started;
                raw.push({mode:'move '+dest,id:next.id,ms:next.elapsed,handoff:next.handoff,at:next.started-started});
                if(++finished%128===0)console.log('arrived',dest,finished);
                return next;
            }));
            const screen=(async()=>{
                if(adaptive && n>=64)
                    await until(async()=> (await ops.snapshot()).counts.arrived>0,'first adaptive arrival',10000);
                else await delay(Math.max(1850,n*125));
                const snap=await ops.snapshot();
                assert(snap.blockers.length>0);
                const c=snap.counts;
                assert.equal(c.total,n);assert.equal(c.unknown+c.logout,0);
                assert.equal(c.arrived+c.waiting+c.moving,n);
                if(n>=64)assert(c.arrived>0 && c.waiting>0);
                console.log('progress',dest,JSON.stringify(c));
                fs.writeFileSync(file('progress-'+dest+'.html'),html(snap));
            })();
            const [next]=await Promise.all([moving.finally(()=>{complete=true;}),newcomers,screen]);
            console.log('wave duration ms',dest,Math.round(performance.now()-started));
            assert.equal(raw.filter(v=>v.mode==='move '+dest).length,n);
            const after=await values();
            for(let i=0;i<after.length;i++){
                const x=before[i], y=after[i];
                assert.equal(x.money,y.money);assert.equal(y.owner_seq,x.owner_seq+1);
                assert.equal(x.exp,y.exp);assert.equal(y.map_id,x.map_id);assert.equal(y.x,x.x);assert.equal(y.y,x.y);
                assert.equal(x.level,y.level);assert.equal(x.locks,y.locks);
                assert.equal(x.hp,y.hp);assert.equal(x.mp,y.mp);
            }
            const done=await until(async()=>{
                const d=await ops.snapshot();
                return !d.blockers.length && d;
            },'drain');
            const records=done.moves.filter(m=>m.wave===a.announced);
            requireComplete(ids,records);
            assert.equal(done.counts.arrived,n);assert.equal(done.counts.total,n);
            assert.equal(done.counts.unknown+done.counts.moving+done.counts.waiting+done.counts.logout,0);
            // 예약과 출발지의 최종 저장 기록을 동일한 캐릭터·실행본·소유 순번으로 짝짓는다.
            const receipts=await sql(`SELECT t.char_id,t.owner_seq,t.stage,
                TIMESTAMPDIFF(MICROSECOND,t.started,r.saved_at)/1000 reserve_to_receipt_ms
                FROM zone_transfer t JOIN zone_release r ON t.deployment=r.deployment AND t.wave=r.wave
                AND t.char_id=r.char_id AND t.src_boot=r.boot AND t.owner_seq=r.owner_seq
                WHERE t.deployment=? AND t.wave=?`,[run,a.announced]);
            requireComplete(ids,receipts);
            const index=new Map(before.map(r=>[String(r.character_id),r.owner_seq]));
            for(const r of receipts){
                assert.equal(r.owner_seq,index.get(String(r.char_id)));
                assert(Number(r.reserve_to_receipt_ms)>=0);
            }
            fs.writeFileSync(file('receipts-'+dest+'.json'),JSON.stringify(receipts,null,2));
            console.log('verified releases',dest,receipts.length);
            assert.throws(()=>requireComplete(ids,records.slice(1)));
            assert.throws(()=>requireComplete(ids,[...records.slice(1),records[1]]));
            assert.throws(()=>stats([]));
            fs.writeFileSync(file('report-'+dest+'.html'),html(done));
            await delay(1100);
            const end=await metrics(t,source);
            assert.equal(end.mmo_db_save_lost_total,0);
            assert.equal(end.mmo_db_save_pending_leave,0);
            assert(end['mmo_db_save_request_total{reason="handoff"}']>=n);
            for(const [a,b] of [[idle,t0],[t0,waiting],[waiting,end]]){
                assert(b.mmo_tick_duration_seconds_count>a.mmo_tick_duration_seconds_count);
            }
            fs.writeFileSync(file('metrics-'+dest+'.json'),JSON.stringify({idle,t0,waiting,end,done},null,2));
            console.log('move',dest,group.length,stats(next.map(p=>p.elapsed)));
            return next;
        };
        const moved=await wave(baseline,'z2');
        await command('reverse');await synced();
        await ready(t,'z1');
        const back=await wave(moved,'z1');
        assert.equal(back.length,n);
        await command('finish');
        await until(()=>target.exitCode!==null,'shutdown',20000);
        assert.equal(target.exitCode,0);
        for(const g of back)g.close();
        for(const key of ['z1','z2']){
            const joins=raw.filter(v=>v.mode==='join '+key),moved=raw.filter(v=>v.mode==='move '+key);
            assert(joins.length>=6 && moved.length===n);
            if(n>=32)assert(joins.some(x=>x.at>=moved[0].at && x.at<=moved[moved.length-1].at));
            console.log('concurrent count',key,joins.length);
        }
        console.log('concurrent login',stats(raw.filter(v=>v.mode.startsWith('join')).map(v=>v.ms)));
    }finally{
        fs.writeFileSync(file('raw.json'),JSON.stringify(raw,null,2));
        server.close();
        server.closeAllConnections();
    }
}
lab(bench,{volume:n,adaptive}).catch(e=>{console.error(e.stack);process.exitCode=1;});
