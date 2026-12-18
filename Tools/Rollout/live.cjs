'use strict';
const fs=require('node:fs'),path=require('node:path'),os=require('node:os'),http=require('node:http');
const assert=require('node:assert/strict');
const {inspect,issue}=require('./operations.cjs');
const {manifest,schema,verify,digest}=require('./compat.cjs');
const {controller}=require('./control.cjs');
const json=file=>JSON.parse(fs.readFileSync(file,'utf8').replace(/^\uFEFF/,''));
function html(records,live=false){
    assert(Object.keys(records).length,'기록이 없습니다.');
    return fs.readFileSync(path.join(__dirname,'fleet.html'),'utf8')
        .replace('__LIVE__',String(live)).replace('__FLEET__',()=>JSON.stringify(records).replaceAll('<','\\u003c'));
}
function watch(load,port){
    // 서비스 동작을 바꾸는 경로는 웹에 두지 않는다.
    return http.createServer(async(req,res)=>{
        res.setHeader('Cache-Control','no-store');
        res.setHeader('X-Frame-Options','DENY');
        res.setHeader('X-Content-Type-Options','nosniff');
        res.setHeader('Content-Security-Policy',"default-src 'none'; style-src 'unsafe-inline'; script-src 'unsafe-inline'; connect-src 'self'; frame-ancestors 'none'");
        if(req.method!=='GET'||!['/','/state'].includes(req.url)||
            req.headers.host!=='127.0.0.1:'+req.socket.localPort){res.statusCode=403;res.end();return;}
        try{
            const view=await load();
            const viewOnly=req.url==='/';
            res.setHeader('Content-Type',viewOnly?'text/html; charset=utf-8':'application/json');
            res.end(viewOnly?html({'현재':view},true):JSON.stringify(view));
        }catch{res.statusCode=503;res.end();}
    }).listen(port,'127.0.0.1');
}
function recovery(before,after){
    // 재개는 별도 배포에서만 허용한다. 여기서는 미결 건을 제시하고 자동 정리하지 않는다.
    assert(before.fleet===after.fleet && before.groups.length>0 && after.at>=before.at,'대조 대상이 다릅니다.');
    const reasons=[];
    if(before.groups.length!==after.groups.length)reasons.push('묶음 수 변경');
    for(const old of before.groups){
        const cur=after.groups.find(g=>g.row.id===old.row.id);
        if(!cur){reasons.push('묶음 누락 '+old.row.id);continue;}
        if(old.group.slot!==cur.group.slot || old.row.announced!==cur.row.announced ||
            old.row.source_boot!==cur.row.source_boot || old.row.target_boot!==cur.row.target_boot)
            reasons.push('대조 대상 변경 '+old.row.id);
        if(cur.counts.unknown || cur.counts.waiting || cur.counts.moving ||
            cur.counts.arrived+cur.counts.logout!==cur.counts.total || cur.audit.rows.length!==cur.counts.total)
            reasons.push('미확정 '+old.row.id);
        for(const problem of cur.audit.problems)reasons.push(problem.id+' '+problem.why);
        const ids=new Map(cur.audit.rows.map(v=>[v.char_id,v]));
        if(ids.size!==cur.audit.rows.length)reasons.push('중복 명단 '+old.row.id);
        for(const r of old.audit.rows){
            const next=ids.get(r.char_id);
            if(!next || next.saved==null || next.saved<r.saved || (r.stage===3 && next.stage!==3) ||
               (r.receipt && !next.receipt) || (r.seal && (r.seal!==next.seal || r.cargo>next.cargo)))reasons.push('저장 또는 인계 누락 '+r.char_id);
        }
        const present=new Set(cur.people.map(p=>p.id));
        for(const person of old.people){
            if(!present.has(person.id) && !ids.has(person.id))
                reasons.push('접속자 기록 대조 필요 '+person.id);
        }
    }
    return {fleet:after.fleet,status:reasons.length?'blocked':'review',reasons,
        next:'거래·보상과 복구 사본을 확인한 뒤 운영자가 별도 배포를 승인해야 합니다.'};
}
async function main(){
    const [command,arg,...rest]=process.argv.slice(2);
    if(command==='reconcile'){
        const result=require('./reconcile.cjs').compare(json(arg),json(rest[0]));
        console.log(JSON.stringify(result,null,2));
        if(result.status==='blocked')process.exitCode=2;
        return;
    }
    if(command==='compare'){
        const result=recovery(json(arg),json(rest[0]));console.log(JSON.stringify(result,null,2));
        if(result.reasons.length)process.exitCode=2;
        return;
    }
    if(command==='manifest'){
        console.log(JSON.stringify(manifest(path.resolve(arg),rest[0] && path.resolve(rest[0]),rest[1]),null,2));return;
    }
    const input=fs.readFileSync(process.env.MMO_ROLLING,'utf8').split(/\r?\n/);
    const [id,,host,port,user,database]=input[0].trim().split(/\s+/),fleet=Number(input[2]?.trim().match(/^fleet (\d+)$/)?.[1]);
    assert(Number.isSafeInteger(fleet)&&fleet>0,'묶음 설정 필요');
    const connect=()=>require('mysql2/promise').createConnection({host,port:Number(port),user,database,password:input[1],connectTimeout:3000});
    async function using(fn){
        const connection=await connect();
        try{
            const sql=async(q,a=[])=> (await connection.query(q,a))[0];
            return await fn(sql);
        }finally{await connection.end();}
    }
    const load=()=>using(async sql=>{
        await sql('START TRANSACTION WITH CONSISTENT SNAPSHOT, READ ONLY');
        const view=await inspect(sql,fleet);
        await sql('COMMIT');return view;
    });
    if(command==='watch'){
        const server=watch(load,Number(arg||0));
        server.once('listening',()=>console.log('http://127.0.0.1:'+server.address().port));return;
    }
    if(command==='snapshot'){
        const data=await load();
        const bytes=JSON.stringify(data);
        fs.writeFileSync(arg+'.json',bytes,{flag:'wx'});
        fs.writeFileSync(arg+'.html',html({'저장 기록':data}),{flag:'wx'});
        console.log('기록 SHA-256',digest(bytes));return;
    }
    if(command==='checkpoint'){
        const proof=await using(async sql=>{
            const scope=await sql('SELECT g.deployment,f.group_count FROM zone_fleet_group g JOIN zone_fleet f ON f.id=g.fleet WHERE g.fleet=?',[fleet]);
            assert(scope.length && scope.length===scope[0].group_count,'배포 명단 누락');
            return require('./reconcile.cjs').capture(sql,scope.map(x=>x.deployment));
        });
        const bytes=JSON.stringify(proof);
        fs.writeFileSync(arg,bytes,{flag:'wx',mode:0o600});
        console.log('기록 SHA-256',digest(bytes));
        if(proof.issues.length)process.exitCode=2;
        return;
    }
    if(command==='contract'){
        console.log(await using(schema));return;
    }
    if(command==='status'){
        console.log(JSON.stringify(await load(),null,2));return;
    }
    assert(['verify','issue'].includes(command),'status, watch, snapshot, compare, checkpoint, reconcile, contract, manifest, verify, issue 중 하나를 선택하세요.');
    const request=json(arg);
    const deployment=Number(request.deployment??id);
    assert(Number.isSafeInteger(deployment)&&Number.isSafeInteger(request.revision),'대상 번호 필요');
    // 로컬 파일의 사용자 입력으로 실행자를 지정하지 않는다. 명령 권한은 DB 계정에서 분리한다.
    const actor=os.userInfo().username;
    await using(async sql=>{
        if(command==='verify'){
            assert(typeof request.reason==='string' && request.reason.trim() && request.reason.length<=240 &&
                typeof request.request==='string' && /^[a-zA-Z0-9_-]{8,64}$/.test(request.request),'사유와 명령 번호 필요');
            const row=await controller(sql,deployment).read();
            assert(row.revision===request.revision,'오래된 검증 요청');
            const [group]=await sql('SELECT fleet FROM zone_fleet_group WHERE deployment=?',[deployment]);
            assert.equal(group?.fleet,fleet);
            await sql('START TRANSACTION');
            try{
                const evidence=await verify(sql,row,json(request.from),json(request.to),request.contract,request.allowedHeal);
                await sql("INSERT INTO zone_operation(request_id,fleet,deployment,revision,actor,action,reason,outcome,evidence) VALUES (?,?,?,?,?,'verify',?,'ok',?)",
                    [request.request,fleet,deployment,row.revision,actor,request.reason,JSON.stringify(evidence)]);
                await sql('COMMIT');console.log(JSON.stringify(evidence));
            }catch(e){await sql('ROLLBACK');throw e;}
            return;
        }
        const op={role:'operator',actor,request:request.request,reason:request.reason,evidence:request.evidence};
        const r=await issue(sql,fleet,deployment,request.action,request.revision,op);
        console.log(JSON.stringify({deployment,r:r.revision,result:r.result}));
        if(!['emergency','approved','ok','prepared','settled'].includes(r.result))process.exitCode=2;
    });
}
module.exports={watch,html,recovery};
if(require.main===module)main().catch(e=>{console.error(e.code||e.message);process.exitCode=1;});
