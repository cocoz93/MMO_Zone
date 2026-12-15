'use strict';
const assert=require('node:assert/strict');
const fs=require('node:fs'),path=require('node:path');
const exec=require('node:util').promisify(require('node:child_process').execFile);
const {lab}=require('./lab.cjs');
const {ready}=require('./switch.cjs');
const {until}=require('./client.cjs');
const {prepared,notice,transfer}=require('./moves.cjs');
const {ledger}=require('../../Tools/Rollout/operations.cjs');

async function resources(children){
    const ids=children.map(child=>child.pid);
    assert(ids.every(Number.isSafeInteger));
    const {stdout}=await exec('powershell.exe',['-NoProfile','-NonInteractive','-Command',
        'Get-Process -Id '+ids.join(',')+' | Select-Object Id,PrivateMemorySize64,HandleCount | ConvertTo-Json -Compress'],{windowsHide:true});
    const values=JSON.parse(stdout);
    assert.equal(values.length,ids.length);
    return ids.map(id=>values.find(v=>v.Id===id));
}
async function repeat(t){
    const size=8,cycles=24,results=[];
    let guests=await Promise.all(Array.from({length:size},()=>prepared(t)));
    const target=await ready(t);
    const host=[t.old,target,...t.common];
    for(let round=1;round<=cycles;round++){
        const dest=round%2?'z2':'z1';
        if(round>1){
            await t.command('reverse');await t.synced();
            // 한 방향으로만 이동하면 마을 끝에 닿아 검증 계정이 멈춘다.
            await ready({...t,target:()=>target},dest,round%2?2:1);
        }
        await t.command('switch');await t.synced();await t.command('start');
        if(round===1){
            const deadline=Date.now()+3500;
            let stopped=false;
            while(Date.now()<deadline){
                await t.sql('UPDATE zone_pressure SET observed=NOW(3)-INTERVAL 5 SECOND WHERE deployment=? AND node=2',[t.run]);
                const [row]=await t.sql('SELECT allowance,reason FROM zone_pressure WHERE deployment=? AND node=1',[t.run]);
                if(row?.reason==='missing'){assert.equal(row.allowance,0);stopped=true;break;}
                await require('./client.cjs').delay(12);
            }
            assert(stopped,'missing measurement did not stop transfers');
            await until(async()=>(await t.sql("SELECT 1 FROM zone_pressure WHERE deployment=? AND node=1 AND allowance>0 AND reason='steady'",[t.run])).length,'pressure recovery');
            console.log('verified missing measurements and recovery');
        }
        guests=await Promise.all(guests.map(async g=>{
            await notice(g,1);return transfer(t,g,dest);
        }));
        const snapshot=await until(async()=>{
            const v=await t.ops.snapshot();
            return !v.blockers.length && v.nodes.every(n=>!n.work&&!n.tickets&&!n.transfers) && v;
        },'idle after wave',12000);
        assert.equal(snapshot.counts.arrived,size);
        assert.equal(snapshot.moves.length,size*round);
        assert.deepEqual((await ledger(t.sql,t.run)).problems,[]);
        const owners=await t.sql('SELECT char_id,node,owner_seq FROM zone_lease WHERE deployment=?',[t.run]);
        assert.equal(owners.length,size);
        assert(owners.every(x=>x.node===Number(dest[1]) && x.owner_seq===round+1 && guests.some(g=>String(g.id)===String(x.char_id))));
        const [receipts]=await t.sql('SELECT COUNT(*) n FROM zone_release WHERE deployment=? AND wave<>0',[t.run]);
        assert.equal(receipts.n,round*size);
        const processes=await resources(host);
        const row={round,dest,owners:owners.length,saved:receipts.n,processes,
            sessions:snapshot.nodes.map(n=>[n.node,n.sessions,n.work,n.tickets,n.transfers])};
        results.push(row);
        fs.writeFileSync(path.join(t.dir,'repeat.json'),JSON.stringify(results,null,2));
        console.log('verified round',round,dest,row.saved,processes.map(p=>p.PrivateMemorySize64));
    }
    await t.command('finish');await until(()=>target.exitCode===0,'stop after repeat',20000);
}
lab(repeat,{adaptive:true}).catch(e=>{console.error(e.stack);process.exitCode=1;});
