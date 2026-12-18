'use strict';
const fs=require('node:fs');
const path=require('node:path');
const http=require('node:http');
const crypto=require('node:crypto');
const {setTimeout:delay}=require('node:timers/promises');
const actions=['switch','start','pause','resume','undo','reverse','finish','emergency'];

function summarize(d){
    const {row:r,nodes,leases,moves}=d;
    const source=nodes.find(n=>n.node===r.source_id);
    const target=nodes.find(n=>n.node===r.target_id);
    const blockers=[];
    if(r.phase!==2) blockers.push('이전 진행 단계가 아님');
    if(nodes.length!==5 || nodes.some(n=>!n.live || n.revision!==r.revision)) blockers.push('서버 응답 또는 단계 확인 필요');
    if(nodes.filter(n=>[-1,-2].includes(n.node) && n.synced===3).length!==2)blockers.push('접속 명단 동기화 대기');
    if(!source || !target || source.boot!==r.source_boot || target.boot!==r.target_boot) blockers.push('실행본 재확인 필요');
    if(nodes.some(n=>n.slow)) blockers.push('처리 지연');
    if(source && (source.sessions || source.tickets))blockers.push('접속자·입장권 잔류');
    if(nodes.some(n=>n.node!==r.target_id && (n.work || n.transfers)))blockers.push('저장·입장 회신 대기');
    if(leases.some(l=>l.node===r.source_id))blockers.push('출발지 저장 권한 잔류');
    if(moves.some(m=>m.stage<3))blockers.push('이전 미확정');
    if(target && source && target.capacity-target.sessions-target.tickets<source.sessions+source.tickets+r.headroom)blockers.push('도착지 정원 부족');
    // 역방향 준비 중에는 이전 방향의 공지 번호가 남아 있다.
    const current=moves.filter(m=>m.wave===r.announced && m.src===r.source_id && r.phase>=2);
    const transfers=new Map(current.map(m=>[m.char_id,m.stage]));
    const owners=new Map(leases.map(l=>[l.char_id,l.node]));
    const labels=new Map();
    const counts={total:0,waiting:0,moving:0,arrived:0,logout:0,unknown:0,newcomers:0};
    if(r.phase!==0)for(const member of d.roster){
        const id=member.char_id, stage=transfers.get(id);
        ++counts.total;
        if(stage===3){labels.set(id,'도착 확인');++counts.arrived;}
        else if(stage>=0 && stage<3){labels.set(id,['예약','저장 확정','인수 완료'][stage]);++counts.moving;}
        else if((stage===5 || stage===6 || stage===7) && !member.logged_out){labels.set(id,'정산 대조 필요');++counts.unknown;}
        else if(stage===7){labels.set(id,owners.get(id)===r.target_id?'입장 취소 후 재접속':'스폰 전 입장 취소');++counts.logout;}
        else if(member.logged_out){labels.set(id,owners.get(id)===r.target_id?'저장 후 재접속':'저장 후 종료');++counts.logout;}
        else if(owners.get(id)===r.source_id){labels.set(id,'출발지 대기');++counts.waiting;}
        else{labels.set(id,'대조 필요');++counts.unknown;}
    }
    for(const l of leases)if(!labels.has(l.char_id)){
        if(l.node===r.target_id){labels.set(l.char_id,'도착지 신규');++counts.newcomers;}
        else if(r.phase===0)labels.set(l.char_id,'출발지 접속');
        else{labels.set(l.char_id,'명단 누락');++counts.unknown;}
    }
    for(const m of current)if(!labels.has(m.char_id)){
        labels.set(m.char_id,'명단 누락');++counts.unknown;
    }
    if(counts.unknown)blockers.push('잔류 명단 대조 필요');
    const people=[...labels].map(([id,label])=>({id,label}));
    const ms=current.filter(m=>m.stage===3).map(m=>Number(m.ms)).sort((a,b)=>a-b);
    const percentile=p=>ms.length?ms[Math.ceil(ms.length*p)-1]:null;
    return {row:r,nodes,people,moves,counts,blockers,observed:d.observed,
        time:[percentile(.5),percentile(.95),percentile(.99),percentile(1)]};
}
function controller(sql,id){
    const read=async()=>{
        const [row]=await sql('SELECT * FROM zone_rollout WHERE id=?',[id]);
        if(!row)throw Error('배포 번호를 확인해 주세요.');
        return row;
    };
    async function snapshot(){
        const row=await read();
        const nodes=await sql('SELECT *,heartbeat>NOW(3)-INTERVAL 3 SECOND live FROM zone_member WHERE deployment=? ORDER BY node',[id]);
        // 한 문장으로 조회해 퇴장·인수 중 서로 다른 시점의 세 명단을 비교하지 않는다.
        const entries=await sql(`SELECT 0 kind,char_id,node,logged_out,NULL wave,NULL src,NULL dst,NULL stage,NULL ownerSeq,NULL ms
            FROM zone_cohort WHERE deployment=? AND node=?
            UNION ALL SELECT 1,char_id,node,NULL,NULL,NULL,NULL,NULL,NULL,NULL FROM zone_lease WHERE deployment=?
            UNION ALL SELECT 2,char_id,NULL,NULL,wave,src,dst,stage,owner_seq,TIMESTAMPDIFF(MICROSECOND,started,updated)/1000
            FROM zone_transfer WHERE deployment=?`,[id,row.source_id,id,id]);
        const leases=[],roster=[],moves=[];
        for(const {kind,char_id,node,logged_out,wave,src,dst,stage,ownerSeq,ms} of entries){
            if(kind===0)roster.push({char_id,logged_out});
            if(kind===1)leases.push({char_id,node});
            if(kind===2)moves.push({wave,char_id,src,dst,stage,ownerSeq,ms});
        }
        if((await read()).revision!==row.revision)throw Error('전환 중입니다. 다시 조회해 주세요.');
        return summarize({row,nodes,leases,moves,roster,observed:Date.now()});
    }
    async function command(name,rev,operator){
        const [group]=await sql('SELECT fleet FROM zone_fleet_group WHERE deployment=?',[id]);
        if(group){
            if(!operator)throw Error('다중 묶음 명령은 운영자 도구에서 실행하세요.');
            return require('./operations.cjs').issue(sql,group.fleet,id,name,rev,operator);
        }
        if(!actions.includes(name) || !Number.isSafeInteger(rev)) throw Error('잘못된 명령');
        const urgent=name==='emergency';
        const result=urgent?
            await sql("UPDATE zone_rollout SET command_name='',phase=4,result='emergency',revision=revision+1 WHERE id=? AND phase<>4",[id]):
            await sql("UPDATE zone_rollout SET command_name=? WHERE id=? AND revision=? AND command_name='' AND phase<>4",[name,id,rev]);
        if(!result.affectedRows) throw Error('오래된 명령 또는 점검 상태입니다.');
        for(let i=0;i<60;i++){
            const r=await read();
            if(r.revision>rev && !r.command_name) return r;
            await delay(100);
        }
        throw Error('응답 미확정. 명령을 다시 보내기 전에 상태를 확인하세요.');
    }
    return {read,snapshot,command};
}
function html(data,token=''){
    const safe=JSON.stringify(data).replaceAll('<','\\u003c');
    return fs.readFileSync(path.join(__dirname,'dashboard.html'),'utf8')
        .replace('__SNAPSHOT__',()=>safe).replace('__TOKEN__',()=>token);
}
function serve(control,port=0){
    const token=crypto.randomBytes(24).toString('hex');
    const server=http.createServer(async(req,res)=>{
        const origin='http://127.0.0.1:'+server.address().port;
        res.setHeader('Cache-Control','no-store');
        res.setHeader('X-Frame-Options','DENY');
        res.setHeader('X-Content-Type-Options','nosniff');
        res.setHeader('Content-Security-Policy',"default-src 'none'; style-src 'unsafe-inline'; script-src 'unsafe-inline'; connect-src 'self'; frame-ancestors 'none'");
        try{
            if(req.headers.host!==origin.slice(7))throw Error('주소 오류');
            if(req.method==='GET' && req.url==='/'){
                res.setHeader('Content-Type','text/html; charset=utf-8');
                return res.end(html(await control.snapshot(),token));
            }
            res.setHeader('Content-Type','application/json; charset=utf-8');
            if(req.method==='GET' && req.url==='/state')return res.end(JSON.stringify(await control.snapshot()));
            const route=/^\/command\/([a-z]+)\/([0-9]+)$/.exec(req.url);
            if(!route || req.method!=='POST'||req.headers.origin!==origin||req.headers['x-command']!==token)throw Error('요청 거절');
            const r=await control.command(route[1],Number(route[2]));
            res.end(JSON.stringify({result:r.result}));
        }catch(e){res.statusCode=409;res.end(JSON.stringify({error:e.message}));}
    });
    return server.listen(port,'127.0.0.1',()=>console.log('http://127.0.0.1:'+server.address().port));
}
async function main(){
    const [action='status',arg]=process.argv.slice(2);
    const file=fs.readFileSync(process.env.MMO_ROLLING,'utf8').split(/\r?\n/);
    const [id,,host,port,user,database]=file[0].trim().split(/\s+/);
    const db=await require('mysql2/promise').createConnection({host,port:Number(port),user,database,password:file[1]});
    const c=controller(async(q,a)=>(await db.execute(q,a))[0],Number(id));
    if(action==='serve')return serve(c,Number(arg||0));
    try{
        if(action==='status')console.log(JSON.stringify(await c.snapshot(),null,2));
        else if(action==='report')fs.writeFileSync(arg,html(await c.snapshot()),{flag:'wx'});
        else{
            const result=await c.command(action,Number(arg));
            console.log(result.revision,result.result);
            if(result.result==='refused')process.exitCode=2;
        }
    }finally{await db.end();}
}
if(require.main===module) main().catch(e=>{console.error(e.message);process.exitCode=1;});
module.exports={controller,serve,html,summarize};
