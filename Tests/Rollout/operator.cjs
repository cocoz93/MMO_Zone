'use strict';
const assert=require('node:assert/strict');
const path=require('node:path');
const fs=require('node:fs');
const run=require('node:util').promisify(require('node:child_process').execFile);
const {watch,recovery}=require('../../Tools/Rollout/live.cjs');

async function cli(t,...args){
    const tool=path.resolve(__dirname,'../../Tools/Rollout/live.cjs');
    const env={...process.env,MMO_ROLLING:path.join(t.dir,'account','rollout.local')};
    return (await run(process.execPath,[tool,...args],{windowsHide:true,env})).stdout;
}
async function check(t,before){
    const proof=path.join(t.dir,'assets.json');
    await cli(t,'checkpoint',proof);
    const checked=JSON.parse(await cli(t,'reconcile',proof,proof));
    assert(checked.status==='review' && checked.characters>=3);
    const live=JSON.parse(await cli(t,'status'));
    assert.equal(live.fleet,t.run);
    const file=path.join(t.dir,'restart');
    await cli(t,'snapshot',file);
    const copy=JSON.parse(fs.readFileSync(file+'.json','utf8'));
    assert.equal(recovery(before,copy).status,'review');
    assert(fs.readFileSync(file+'.html','utf8').includes(String(t.run)));
    const broken=structuredClone(copy);
    broken.groups[0].audit.rows.pop();
    assert.equal(recovery(copy,broken).status,'blocked');
    const server=watch(async()=>copy,0);
    try{
        await require('node:events').once(server,'listening');
        const url='http://127.0.0.1:'+server.address().port;
        assert.equal((await (await fetch(url+'/state')).json()).fleet,t.run);
        assert.equal((await fetch(url+'/state',{method:'POST'})).status,403);
        assert.equal((await fetch(url+'/command/switch')).status,403);
        assert((await (await fetch(url)).text()).includes(String(t.run)));
    }finally{server.close();}
    console.log('verified restart, offline comparison and read-only viewer');
}
module.exports={check,cli};
