'use strict';
const fs=require('node:fs'), path=require('node:path'), net=require('node:net');
const {spawn}=require('node:child_process');
const {randomInt,createHash}=require('node:crypto');
const assert=require('node:assert/strict');
const mysql=require('mysql2/promise');
const {until,delay,name,lobby}=require('./client.cjs');
const root=path.resolve(__dirname,'../..');
const web=path.join(root,'WebClient');
const sha=f=>createHash('sha256').update(fs.readFileSync(f)).digest('hex');
const local='127.0.0.1';
const protocol=2; // Rollout::Protocol

async function lab(test,{lateAccount=false,boundary=false,balance=false,duration=false,fault=null,ttl=null,volume=0,fleet=false,adaptive=false,combat=false,booking=false,limit=0,restore=false,route=false,drill=false}={}){
    if(fault)assert(['commitlost:1','loadcommitlost:1','loadcommitlost:2','delay:900','error:1','lost:1'].includes(fault));
    let seeded;
    // 장시간 유예 시험은 고정된 전용 경로에서 실행한다. 단기 시험의 실행 파일을 점유하지 않는다.
    const lane=drill?'drill':booking?'booking':combat?'combat':fleet?'fleet':duration && !process.env.ROLL_GRACE_MS?'duration':volume?'volume':'';
    if(volume)assert(Number.isInteger(volume) && volume>=2 && volume<=1024);

    const base=path.resolve(process.env.ROLL_TEST_DIR);
    const port=Number(process.env.MYSQL_TCP_PORT);
    assert(port>=1024 && port!==3306 && process.env.MYSQL_HOST===local && process.env.MYSQL_PWD);
    const db=await mysql.createConnection({host:local,user:'root',password:process.env.MYSQL_PWD,port,database:'gamedb_test'});
    let run=Date.now(), dir, other;
    if(drill)db.on('error',e=>console.log('drill connection stopped',e.code));
    const sql=async(q,args=[])=> (await db.query(q,args))[0];
    const handle=[],ports=new Set(), users=[];
    const secondProbe=name(),moreBoots=[randomInt(1,2**44),randomInt(1,2**44)];
    const probe=name(),builds=[],boots=[randomInt(1,2**44),randomInt(1,2**44)];
    async function free(){
        const server=net.createServer();
        await new Promise((ok,bad)=>server.on('error',bad).listen(0,local,ok));
        const n=server.address().port;
        await new Promise(res=>server.close(res));
        if(ports.has(n))return free();
        ports.add(n); return n;
    }
    const server={}, urls={}, monitors={}, link={};
    const start=(label,exe,args,cwd=dir,more={})=>{
        const fd=fs.openSync(path.join(dir,label+'.log'),'a');
        const env={...process.env,...more};
        delete env.MYSQL_PWD;
        if(!more.MMO_DB_FAULT)delete env.MMO_DB_FAULT;
        const child=spawn(exe,args,{cwd,windowsHide:true,stdio:['ignore',fd,fd],env});
        fs.closeSync(fd);
        handle.push(child);
        child.on('error',e=>console.error(label,e.message));
        return child;
    };
    const row=async()=> (await sql('SELECT * FROM zone_rollout WHERE id=?',[run]))[0];
    const members=async()=>sql('SELECT * FROM zone_member WHERE deployment=? AND heartbeat>NOW(3)-INTERVAL 3 SECOND',[run]);
    const required=[];
    const synced=async(n=5)=>until(async()=>{
        for(const child of required)
            if(child.exitCode!==null)throw Error('startup failed '+path.basename(child.spawnfile)+' exit '+child.exitCode);
        const r=await row(), m=await members();
        return m.length===n && m.every(x=>x.revision===r.revision && (n!==5 || ![-1,-2].includes(x.node)||x.synced===3));
    },'sync',30000);
    const {controller}=require('../../Tools/Rollout/control.cjs');
    async function command(action,expected='ok'){
        const r=await row();
        const next=await controller(sql,run).command(action,r.revision);
        assert.equal(next.result,expected,action);
        console.log(action,next.result,next.revision,next.active_id);
        return next;
    }
    const launch=(key,kind,zone=0,copy=zone)=>{
        const cwd=path.join(base,'hosts',lane,key);
        const logs=path.join(dir,key);
        fs.mkdirSync(cwd,{recursive:true});
        fs.mkdirSync(logs,{recursive:true});
        const bin=path.join(base,'bin');
        for(const f of fs.readdirSync(bin)){
            if(!/\.(ini|csv|dll)$/i.test(f) || /\.local\.ini$/i.test(f)) continue;
            if(!f.endsWith('.ini')){fs.copyFileSync(path.join(bin,f),path.join(cwd,f));continue;}
            const read=(zone===2 || zone===4) && f==='MMOServerConfig.ini'?'MMOServerConfig.zone2.ini':f;
            let s=fs.readFileSync(path.join(bin,read),'latin1');
            s=s.replace(/^Database=(gamedb|accountdb)\r?$/gm,'Database=$1_test\r')
                .replace(/^(AllowDevEnter|AllowDevAdmin)=1/gm,'$1=0')
                .replace(/^PublicWsAddr=.*/m,'PublicWsAddr='+urls['z'+zone])
                .replace(/^MaxClients=6000/m,'MaxClients='+(limit||Math.max(200,volume+32)))
                .replace(/^Port=\d+/m,'Port='+server[key])
                .replace(/^MonitorPort=\d+/m,'MonitorPort='+monitors[key]);
            if(zone && f==='MMOServerConfig.ini')s=s.replace(/^ZoneServerId=\d+/m,'ZoneServerId='+zone);
            if(ttl && zone===2 && f==='MMOServerConfig.ini'){
                assert(Number.isInteger(ttl) && ttl>=1 && ttl<=120);
                assert(s.includes('EnterCodeTtlSec=120'));
                s=s.replace('EnterCodeTtlSec=120','EnterCodeTtlSec='+ttl);
            }
            // 웹 주소 61011 등을 내부 포트 6101로 오인하지 않는다. 새 값도 다시 치환하지 않는다.
            if(f==='ServerLink.ini'){
                s=s.replace(/^(InternalAddr=127\.0\.0\.1:)(6201|6101|6301)(?=\r?$)/gm,(_,prefix,old)=>prefix+link[old]);
                for(const p of Object.values(link))assert(s.split(/\r?\n/).includes('InternalAddr=127.0.0.1:'+p));
            }
            if(/^(Account|Character|MMO)ServerConfig\.ini$/i.test(f)){
                if(restore){
                    assert(drill);
                    const fields=s.split(/(^\[DB\]\r?$)/m);
                    assert.equal(fields.length,3);
                    fields[2]=fields[2].replace(/^Port=\d+/m,'Port='+port);
                    s=fields.join('');
                }
                const config=s.split(/^\[DB\]\r?$/m)[1]?.split(/^\[/m)[0] || '';
                const required={Host:local,Port:String(port),Database:f.startsWith('Account')?'accountdb_test':'gamedb_test',
                    PasswordFile:path.join(base,'local.ini')};
                for(const [k,v] of Object.entries(required))
                    assert.deepEqual(config.split(/\r?\n/).filter(l=>l.startsWith(k+'=')),[k+'='+v],f+' '+k);
            }
            fs.writeFileSync(path.join(cwd,f),s,'latin1');
        }
        if((combat || fleet) && zone){
            const spawn=path.join(cwd,'SpawnRegion.csv'),mob=path.join(cwd,'MonsterTable.csv');
            const text=fs.readFileSync(spawn,'utf8'),data=fs.readFileSync(mob,'utf8');
            assert(text.includes('1,5,5,55,55,111,23,3') && data.includes('111,뱀,90,19,0,4,'));
            // 전투 중 교체를 재현한다. 일반 몬스터 한 마리를 고정 범위에 놓고 시험 사본에서 체력을 늘리고 이동 속도를 낮춘다.
            fs.writeFileSync(spawn,text.replace('1,5,5,55,55,111,23,3','1,60,60,62,62,111,1,3'));
            fs.writeFileSync(mob,data.replace('111,뱀,90,19,0,4,','111,뱀,1000000,19,0,1,'));
        }
        if(balance && zone===2){
            // 시험 복사본의 효과 수치만 바꾼다. 식별자와 저장 형식은 두 버전에서 같다.
            const f=path.join(cwd,'ItemTable.csv'),csv=fs.readFileSync(f,'utf8');
            const original='1,금창약,use,99,200,';
            assert.equal(csv.split(original).length,2);
            fs.writeFileSync(f,csv.replace(original,original.replace(',200,',',350,')));
        }
        if(duration && zone){
            // 장시간 잠수 중 쓰러져 마을로 돌아가는 별도 경로를 분리한다. 유예 시각은 건드리지 않는다.
            const f=path.join(cwd,'LevelTable.csv'), csv=fs.readFileSync(f,'utf8');
            const line='50,417423,4012,65,10,531,2';
            assert(csv.includes(line));
            fs.writeFileSync(f,csv.replace(line,'50,417423,500000,65,10,531,2'));
        }
        if (process.env.ROLL_RESPAWN && zone){
            for(const [name,before,after] of [['SpawnRegion.csv','4,59,107,62,110,119,1,1800','4,60,108,61,109,119,1,20'],
                ['MonsterTable.csv','119,이무기,1630,','119,이무기,30,']]){
                const f=path.join(cwd,name),src=fs.readFileSync(f,'utf8');
                assert(src.includes(before));
                fs.writeFileSync(f,src.replace(before,after));
            }
        }
        if(boundary && zone){
            const f=path.join(cwd,'MonsterTable.csv'),csv=fs.readFileSync(f,'utf8');
            assert(csv.includes('3,뱀왕,1000,'));
            fs.writeFileSync(f,csv.replace('3,뱀왕,1000,','3,뱀왕,1,'));
        }
        if ((process.env.ROLL_CLEAR || boundary) && zone){
            const spawn=path.join(cwd,'SpawnRegion.csv');
            const csv=fs.readFileSync(spawn,'utf8');
            assert(csv.includes('3,13,4,17,8,3,1,0'));
            fs.writeFileSync(spawn,csv.replace('3,13,4,17,8,3,1,0','3,15,21,16,22,3,1,0'));
        }
        const file=path.join(logs,'rollout.local');
        const group=zone>2?other:run,boot=zone?(zone>2?moreBoots[zone-3]:boots[zone-1]):0;
        fs.writeFileSync(file,[group,boot,local,port,'game_server','gamedb_test'].join(' ')+'\n'+process.env.MYSQL_PWD+'\n'+(fleet?'fleet '+run+'\n':''),{mode:0o600});
        // 서버는 실행 파일 옆의 설정을 읽는다. 역할별 경로를 고정하고 기록만 회차별로 나눈다.
        const exe=path.join(cwd,kind+'Server.exe');
        const source=zone?path.join(base,key==='z1'&&fault?'fault.exe':'version'+copy+'.exe'):path.join(bin,kind+'Server.exe');
        if(!fs.existsSync(exe) || sha(exe)!==sha(source))fs.copyFileSync(source,exe);
        const args={MMO_ROLLING:file,MMO_TEST_LOOPBACK:'1'};
        if(fault && key==='z1')args.MMO_DB_FAULT=fault+',character='+seeded.id+',times=1';
        const child=start(key,exe,[],cwd,args);
        child.once('exit',()=>fs.rmSync(file,{force:true}));
        return child;
    };
    const relays={};
    const relay=key=>relays[key]=start('relay-'+key,process.execPath,[path.join(web,'relay.js'),'--ws',String(new URL(urls[key]).port),'--server-port',String(server[key])]);
    try{
        let info=(await sql('SELECT @@datadir d,@@port p'))[0];
        assert.equal(info.p,port);
        assert(path.resolve(info.d).toLowerCase().startsWith((base+path.sep).toLowerCase()));
        assert.equal((await sql('SELECT GET_LOCK(?,0) ok',['rollout.local.lab'+lane]))[0].ok,1,'다른 배포 시험 실행 중');
        for(const exe of ['AccountServer.exe','CharacterServer.exe','WorldServer.exe','version1.exe','version2.exe']){
            const src=path.join(base,exe.startsWith('version')?'':'bin',exe);
            assert(fs.readFileSync(src).includes('MMO_TEST_LOOPBACK'),'로컬 전용 리스너를 지원하는 빌드가 필요합니다.');
        }
        if(fault){
            const binary=fs.readFileSync(path.join(base,'fault.exe'));
            assert(binary.includes('MMO_TEST_LOOPBACK') && binary.includes('MMO_DB_FAULT'),'격리 DB 시험용 빌드가 필요합니다.');
        }
        // 서로 다른 시험이 같은 밀리초에 시작할 수 있다. 폴더 확보 후에만 DB 번호를 확정한다.
        for(;;++run){
            dir=path.join(base,'run-'+run);
            try{fs.mkdirSync(dir);break;}
            catch(e){if(e.code!=='EEXIST')throw e;}
        }
        other=run+100000000000;
        const ops=controller(sql,run);
        console.log('run',run);
        const schema=fs.readFileSync(path.join(root,'MMOServer/MMOServer/DB/rolling_update.sql'),'utf8');
        // 다른 실행에서 행 잠금을 잡고 있을 수 있다. 이미 있는 표에 DDL을 다시 보내지 않는다.
        const tables=new Set((await sql('SELECT table_name tbl FROM information_schema.tables WHERE table_schema=DATABASE()')).map(x=>x.tbl));
        for(const q of schema.split(';')) if(q.trim()){
            const match=q.match(/CREATE TABLE IF NOT EXISTS (zone_[a-z_]+)/);
            assert(match,'unknown rollout schema statement');
            if(!tables.has(match[1]))await sql(q);
        }
        for(const k of ['account','character','world','z1','z2','wrong','duplicate',...(fleet?['z3','z4']:[])]){
            server[k]=await free(); monitors[k]=await free();
            urls[k]='ws://'+local+':'+await free();
        }
        for(const p of [6201,6101,6301])link[p]=await free();
        const httpPort=await free();
        urls.web='http://'+local+':'+httpPort;
        for(const i of [1,2])builds.push(sha(path.join(base,'version'+i+'.exe')));
        assert.notEqual(...builds);
        console.log('hash',...builds);
        const account=(await sql('INSERT INTO accountdb_test.accounts(login_name) VALUES (?)',[probe])).insertId;
        await sql('INSERT INTO zone_rollout(id,source_id,target_id,active_id,source_build,target_build,source_boot,target_boot,protocol_id,probe_id,grace_ms) VALUES (?,1,2,1,1,2,?,?,?,?,?)',
            [run,...boots,protocol,account,Number(process.env.ROLL_GRACE_MS||1800000)]);
        if(fleet){
            const probe2=(await sql('INSERT INTO accountdb_test.accounts(login_name) VALUES (?)',[secondProbe])).insertId;
            await sql('INSERT INTO zone_rollout(id,source_id,target_id,active_id,source_build,target_build,source_boot,target_boot,protocol_id,probe_id) VALUES (?,3,4,3,1,2,?,?,?,?)',[other,...moreBoots,protocol,probe2]);
            await sql('INSERT INTO zone_fleet(id,group_count,allow_isolation,max_saves) VALUES(?,2,1,8)',[run]);
            await sql('INSERT INTO zone_fleet_group(deployment,fleet,slot) VALUES(?,?,0),(?,?,1)',[run,run,other,run]);
        }
        const routed=[];
        if(route){
            assert(fleet);
            // 홀수 계정도 같은 파티의 기존 소속(슬롯 0)을 우선한다.
            for(const parity of [0,1]){
                for(;;){
                    const login=name();
                    const id=(await sql('INSERT INTO accountdb_test.accounts(login_name) VALUES (?)',[login])).insertId;
                    if(id%2!==parity)continue;
                    await sql('INSERT INTO zone_affinity VALUES(?,?,0)',[run,id]);
                    routed.push(login);break;
                }
            }
        }
        if(fleet||adaptive){
            for(const id of fleet?[run,other]:[run])
                await sql('INSERT INTO zone_flow VALUES(?,8,350,1500,16)',[id]);
        }
        start('web',process.execPath,[path.join(web,'serve.js'),'--port',String(httpPort)]);
        for(const key of ['account','character','z1','z2',...(fleet?['z3','z4']:[])])relay(key);
        // 존 등록 상태와 계정 서버 연결은 별개다. 첫 로그인에 실패한 뒤 재시도하지 않는다.
        const linkState=async key=>{
            const response=await fetch('http://127.0.0.1:'+monitors[key]+'/metrics',
                {signal:AbortSignal.timeout(1000)}).catch(()=>null);
            if(!response?.ok)return null;
            const line=(await response.text()).match(/^mmo_link_up\{peer="account"\} ([01])\r?$/m);
            return line?Number(line[1]):null;
        };
        async function waitLinks(value){
            await until(async()=>{
                for(const child of required)assert.equal(child.exitCode,null,'common server stopped');
                const states=await Promise.all(['character','world'].map(linkState));
                if(states.every(x=>x===value))return true;
                await delay(120);
            },'character and world account link '+value,30000);
            console.log('account links',value);
        }
        const common=[];
        if(!lateAccount)common.push(launch('account','Account'));
        common.push(launch('character','Character'),launch('world','World'));
        required.push(...common);
        if(lateAccount){
            await waitLinks(0);
            const service=launch('account','Account');
            common.unshift(service);required.push(service);
        }
        await waitLinks(1);
        if(fault){
            await synced(3);
            seeded=await lobby(urls);
            console.log('fault source',sha(path.join(base,'fault.exe')),seeded.id,fault);
        }
        // 이전 서버가 완전히 종료된 자리에서만 새 빌드를 띄운다.
        const replace=(key,zone,boot)=>{
            assert((zone===1||zone===3) && key==='z'+zone && Number.isSafeInteger(boot));
            assert(fs.readFileSync(path.join(base,'version3.exe')).includes('MMO_TEST_LOOPBACK'));
            (zone===1?boots:moreBoots)[0]=boot;
            return launch(key,'MMO',zone,3);
        };
        const old=launch('z1','MMO',1);
        required.push(old);
        await synced(4);
        await until(async()=> (await members()).filter(x=>x.synced===1).length===2,'source');
        const target=()=>{
            const process2=launch('z2','MMO',2);
            required.push(process2);
            return process2;
        };
        await test({run,other,secondProbe,sql,ops,users,seeded,base,dir,urls,monitors,probe,launch,replace,command,routed,old,common,target,synced,row,members,relay,relays});
        console.log('PASS',run);
    }catch(e){
        console.error('FAILED',run,e.message);
        console.table(await members().catch(()=>[]));
        throw e;
    }finally{
        for(const u of users)u.close();
        await Promise.all(handle.reverse().map(async child=>{
            if(child.exitCode!==null || child.signalCode || !child.pid)return;
            const stopped=new Promise(resolve=>child.once('exit',resolve));
            if(child.kill())await stopped;
        }));
        await db.end();
    }
}
module.exports={lab};
