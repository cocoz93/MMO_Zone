'use strict';
// restore.ps1이 방금 생성하고 대조한 사본에서만 실행한다. DB의 경로·포트·PID 파일 모두 확인한다.
const fs=require('node:fs'),path=require('node:path'),assert=require('node:assert/strict');
const {lab}=require('./lab.cjs');
const {capture}=require('./approval.cjs');
const {notice}=require('./moves.cjs');
const {until,name,lobby,enter}=require('./client.cjs');
const {operator}=require('./approval.cjs');
const {inspect,issue}=require('../../Tools/Rollout/operations.cjs');
const {recovery}=require('../../Tools/Rollout/live.cjs');
const base=path.resolve(process.env.ROLL_TEST_DIR),dir=path.resolve(process.env.ROLL_RESTORE_DIR);
assert.equal(path.dirname(dir),base);
assert(/^restore-\d+$/.test(path.basename(dir)));
const get=f=>JSON.parse(fs.readFileSync(path.join(dir,f+'.json'),'utf8'));
const restore=get('restore');
const runDir=id=>path.join(base,'run-'+id);
async function cloneOnly(sql){
    const [r]=await sql('SELECT @@port p,@@datadir d,@@pid_file pid,@@bind_address host');
    assert.equal(r.host,'127.0.0.1');
    assert.equal(r.p,Number(process.env.MYSQL_TCP_PORT));assert(r.p>1024 && r.p!==3306);
    assert.equal(path.resolve(r.d).toLowerCase(),path.join(dir,'data').toLowerCase());
    assert.equal(path.resolve(r.pid).toLowerCase(),path.join(dir,'pid').toLowerCase());
    assert.equal(Number(fs.readFileSync(r.pid,'ascii')),Number(process.argv[3]));
    const previous=await sql('SELECT phase FROM zone_rollout WHERE id IN (?) ORDER BY id',[[restore.run,restore.restoredAs]]);
    assert.deepEqual(previous,[{phase:4},{phase:0}]);
}
async function interrupt(t){
    const {run,other,sql,urls}=t;
    await cloneOnly(sql);
    t.launch('z3','MMO',3,1);
    t.target();t.launch('z4','MMO',4,2);
    await t.synced();
    await until(async()=> (await sql('SELECT COUNT(*) n FROM zone_member WHERE deployment=? AND (node NOT IN(-1,-2) OR synced=3)',[other]))[0].n===5,'B online');
    for(const slot of [0,1]){
        for(;;){
            const user=name();
            const acct=(await sql('INSERT INTO accountdb_test.accounts(login_name) VALUES (?)',[user])).insertId;
            if(acct%2!==slot)continue;
            const login=await lobby(urls,user);
            await sql('UPDATE characters SET map_id=0,x=45,y=45,money=471 WHERE character_id=?',[login.id]);
            t.users.push(await enter(await login.select(),slot?urls.z3:urls.z1));
            break;
        }
    }
    const before=await capture(t,'before');
    assert(before.groups.every(g=>!g.audit.problems.length && !g.offline));
    const rows=await sql('SELECT char_id,owner_seq FROM zone_lease WHERE deployment IN (?) ORDER BY char_id',[[run,other]]);
    assert.equal(rows.length,2);
    await cloneOnly(sql);
    fs.writeFileSync(path.join(dir,'outage.json'),JSON.stringify({run,other,rows}),{flag:'wx'});
    await sql('SHUTDOWN');
    await Promise.all(t.users.map(g=>notice(g,6,18000)));
    const roles=['z1','z2','z3','z4','account','character','world'];
    await until(()=>roles.every(k=>fs.existsSync(path.join(t.dir,k,'maintenance-'+run+'.hold'))),'all persistent holds',15000);
    console.log('verified both groups emergency and 7 holds');
}
async function confirm(){
    const {run,other,rows}=get('outage');
    const db=await require('mysql2/promise').createConnection({host:'127.0.0.1',port:Number(process.env.MYSQL_TCP_PORT),
        database:'gamedb_test',user:'root',password:process.env.MYSQL_PWD});
    const sql=async(q,a)=>(await db.query(q,a))[0];
    const folder=runDir(run);
    const save=(f,v)=>fs.writeFileSync(path.join(folder,f+'.json'),JSON.stringify(v,null,2),{flag:'wx'});
    try{
        await cloneOnly(sql);
        const before=JSON.parse(fs.readFileSync(path.join(folder,'before.json'),'utf8'));
        const after=await inspect(sql,run);
        save('after',after);
        assert(after.groups.every(g=>g.offline && g.audit.problems.length && !g.moves.length));
        assert.deepEqual(await sql('SELECT char_id,owner_seq FROM zone_lease WHERE deployment IN (?) ORDER BY char_id',[[run,other]]),rows);
        const counts=await sql('SELECT COUNT(*) n FROM zone_release WHERE deployment IN (?)',[[run,other]]);
        assert.equal(counts[0].n,0);
        const result=recovery(before,after);
        assert.equal(result.status,'blocked');save('compare',result);
        const rev=after.groups[0].row.revision;
        await assert.rejects(issue(sql,run,run,'switch',rev,operator('복구 직후 전환 시도')),/소유|서버|대조|미확인/);
        await issue(sql,run,run,'emergency',rev,operator('사본에 점검 상태 기록'));
        const held=await inspect(sql,run);
        assert(held.halted && held.groups.every(g=>g.row.phase===4));
        assert(held.history.some(x=>x.action==='switch' && x.outcome==='denied'));
        save('held',held);
        console.log('verified no auto-transfer, unchanged owners, command refused and explicit hold');
    }finally{await db.end();}
}
const action=process.argv[2];
assert(['interrupt','confirm'].includes(action));
(action==='interrupt'?lab(interrupt,{restore:true,drill:true,fleet:true}):confirm()).catch(e=>{console.error(e.stack);process.exitCode=1;});
