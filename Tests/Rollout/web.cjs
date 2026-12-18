'use strict';
const assert=require('node:assert/strict');
const {chromium}=require('playwright-core');
const {lab}=require('./lab.cjs');
const {ready}=require('./switch.cjs');
const {until,P,name,delay}=require('./client.cjs');
const path=require('node:path');
async function web(t){
    const {urls,command,synced,sql,run,dir,old}=t;
    const browser=await chromium.launch({executablePath:process.env.CHROME_PATH||'C:\\Program Files\\Google\\Chrome\\Application\\chrome.exe',
        headless:true,args:['--disable-background-timer-throttling','--disable-renderer-backgrounding']});
    const page=await browser.newPage({viewport:{width:1280,height:820}});
    page.setDefaultTimeout(18000);
    let dropped=false;
    if(process.argv[2]==='webreload'){
        // 첫 도착지 입장만 보류한다. 새로고침으로 이전 페이지의 복구 키까지 잃는다.
        await page.routeWebSocket(url=>url.href.replace(/\/$/,'')===urls.z2,ws=>{
            ws.connectToServer();
            if(!dropped)ws.onMessage(()=>{dropped=true;});
        });
    }
    const freezeLost=process.argv[2]==='webfreeze';
    if(freezeLost || process.argv[2]==='webcomplete'){
        // 출발지 입력 정지 또는 도착지 조작 재개 안내 직전에 연결이 끊긴 상황.
        const victim=freezeLost?urls.z1:urls.z2;
        await page.routeWebSocket(url=>url.href.replace(/\/$/,'')===victim,ws=>{
            const upstream=ws.connectToServer();
            let cut=false;
            const packets=new P.Reassembler(p=>{
                if(!dropped && p.type===P.MSG.S2C_UPDATE && p.kind===(freezeLost?2:4)){ cut=true; dropped=true; }
            });
            upstream.onMessage(data=>{
                if(cut)return;
                packets.push(data);
                if(cut){
                    console.log(freezeLost?'dropped freeze before client':'dropped completion before client');
                    upstream.close();ws.close();
                }else ws.send(data);
            });
        });
    }
    const spawned = new Map();
    page.on('websocket',socket=>{
        const url=socket.url().replace(/\/$/,'');
        if (![urls.z1,urls.z2].includes(url)) return;
        let map;
        const decoder=new P.Reassembler(p=>{
            if(p.type===1010) map=p.mapId;
            if(p.type===1004) spawned.set(url,[p.x,p.y,p.hp,map]);
            if(p.type===P.MSG.S2C_UPDATE) console.log('web notice',p.kind);
        });
        socket.on('framereceived',e=>decoder.push(e.payload));
    });
    page.on('pageerror',e=>console.log('browser error',e.message));
    try{
        const user=name();
        await page.goto(urls.web+'/login.html?'+new URLSearchParams({accountWs:urls.account,charWs:urls.character}));
        await page.fill('#name',user); await page.click('#go');
        await page.click('#make0');
        await page.fill('#makerName',user.slice(0,6));
        await page.click('#job1');
        await page.click('#makerOk');
        await page.click('#enter0');
        await page.waitForURL('**/live.html*');
        await until(()=>spawned.has(urls.z1),'initial character');
        console.log('web login source');
        const id=(await sql('SELECT character_id FROM character_roster r JOIN accountdb_test.accounts a USING(account_id) WHERE login_name=?',[user]))[0].character_id;
        await page.evaluate(()=>{
            const box=document.getElementById('updateNotice');
            window.freezeTimes={};
            new MutationObserver(()=>{
                if(box.classList.contains('locked'))window.freezeTimes.start??=performance.now();
                else if(window.freezeTimes.start)window.freezeTimes.end??=performance.now();
            }).observe(box,{attributes:true,attributeFilter:['class']});
        });
        await ready(t);
        await command('switch');
        await synced();
        const before=spawned.get(urls.z1);
        await command('start');
        await page.waitForSelector('#updateNotice:not([hidden])');
        console.log('notice',await page.innerText('#updateNotice'));
        await page.screenshot({path:path.join(dir,'announce.png')});
        if(process.argv[2]==='webreload'){
            await until(()=>dropped,'destination ticket waiting');
            const stage=async()=> (await sql('SELECT stage FROM zone_transfer WHERE deployment=? AND char_id=?',[run,id]))[0].stage;
            assert.equal(await stage(),1);
            assert(await page.evaluate(()=>!sessionStorage.getItem('mmo.recovery')));
            await page.reload({waitUntil:'commit'}).catch(e=>{if(!/interrupted|ABORTED/i.test(e.message))throw e;});
            await page.waitForURL('**/character.html*');
            await page.click('#enter0');
            await page.waitForURL('**/live.html*');
            await page.getByText('서버 업데이트가 완료',{exact:false}).waitFor();
            await page.waitForFunction(()=>JSON.parse(document.documentElement.getAttribute('data-channel')||'{}').now===101);
            assert.equal(await stage(),3);
            assert.deepEqual(spawned.get(urls.z2),before);
            await page.screenshot({path:path.join(dir,'reloaded.png')});
            await until(async()=>!(await t.ops.snapshot()).blockers.length,'drain');
            await command('finish');await until(()=>old.exitCode===0,'source stopped',20000);
            console.log('verified webreload reauthenticated and arrived');return;
        }
        if(process.argv[2]==='webquit'){
            await page.click('#toLobby');
            await page.waitForURL('**/character.html*');
            await until(async()=>!(await sql('SELECT * FROM zone_lease WHERE char_id=?',[id])).length,'logout');
            await until(async()=>!(await t.ops.snapshot()).blockers.length,'drain');
            assert.equal((await sql('SELECT COUNT(*) n FROM zone_transfer WHERE deployment=?',[run]))[0].n,0);
            assert.equal((await t.ops.snapshot()).counts.logout,1);
            await command('finish');await until(()=>old.exitCode===0,'source stopped',20000);
            return;
        }
        await synced();
        await command('pause');
        await page.getByText('서버 이전이 일시 중지',{exact:false}).waitFor();
        await delay(1300);
        await synced();
        if(process.env.BREAK_RELAY){
            t.relays.z2.kill();
            await until(()=>t.relays.z2.exitCode!==null||t.relays.z2.signalCode,'relay exit');
        }
        await command('resume');
        if(process.env.BREAK_RELAY){
            await page.getByText('서버 이전 상태를 확인',{exact:false}).waitFor();
            console.log('relay failure observed');
            await delay(2200);
            t.relay('z2');
        }
        await page.getByText('서버 업데이트가 완료',{exact:false}).waitFor();
        await page.waitForFunction(()=>JSON.parse(document.documentElement.getAttribute('data-channel')||'{}').now===101);
        if(freezeLost || process.argv[2]==='webcomplete')assert(dropped);
        const times=await page.evaluate(()=>window.freezeTimes);
        assert(times.end>times.start);
        console.log('web blocked ms',Math.round(times.end-times.start));
        require('node:fs').writeFileSync(path.join(dir,'input.json'),JSON.stringify(times));
        const after=spawned.get(urls.z2);
        console.log('web arrival',before,after);
        assert.deepEqual(before,after);
        await page.screenshot({path:path.join(dir,'arrival.png')});
        await page.keyboard.down('ArrowDown');await delay(350);await page.keyboard.up('ArrowDown');
        await delay(300);
        await until(async()=> (await sql('SELECT * FROM zone_transfer WHERE deployment=? AND char_id=? AND stage=3',[run,id])).length,'arrival');
        const [lease]=await sql('SELECT * FROM zone_lease WHERE char_id=?',[id]);
        assert.equal(lease.node,2);
        await until(async()=> (await t.members()).filter(n=>n.node===1&&!n.tickets&&!n.sessions&&!n.work&&!n.transfers).length,'drain');
        await command('finish');
        await until(()=>old.exitCode!==null,'graceful shutdown',20000);
        assert.equal(old.exitCode,0);
        console.log('old exited',old.exitCode,'lease',lease.owner_seq);
        await page.close();
        await until(async()=>!(await sql('SELECT * FROM zone_lease WHERE char_id=?',[id])).length,'logout');
        const [saved]=await sql('SELECT y FROM characters WHERE character_id=?',[id]);
        assert(Math.abs(saved.y-after[1])>0.2);
    }catch(e){
        if(!page.isClosed()){
            console.log('page',page.url(),(await page.locator('body').innerText()).slice(0,380));
            await page.screenshot({path:path.join(dir,'failure.png'),timeout:3000}).catch(()=>{});
        }
        throw e;
    }finally{await browser.close();}
}
lab(web).catch(e=>{console.error(e.stack);process.exitCode=1;});
