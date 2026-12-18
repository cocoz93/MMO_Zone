'use strict';
// 실제 브라우저 코드에 가상 타이머를 넣어 1,024명이 한꺼번에 끊겼을 때 예약된 시각을 대조한다.
const vm=require('node:vm'),path=require('node:path'),fs=require('node:fs');
const assert=require('node:assert/strict');
const timers=new Map();
let now=0,index=0,seed=75437;
const random=()=>((seed=Math.imul(1664525,seed)+1013904223>>>0)/4294967296);
const context={module:{},clearTimeout:id=>timers.delete(id),setTimeout(fn,ms){
    timers.set(++index,{fn,ms});return index;
}};
vm.runInNewContext(fs.readFileSync(path.join(__dirname,'../../WebClient/update-retry.js'),'utf8'),context);
const {UpdateRetry}=context.module.exports;
const clock={now:()=>now};
function tick(id){
    const t=timers.get(id);
    assert(t);
    timers.delete(id);
    now+=t.ms;t.fn();
}
function wave(rand){
    const bins=Array(10).fill(0);
    for(let i=0;i<1024;i++){
        now=0;
        const r=new UpdateRetry(rand,clock);
        let ran=0,expired=0;
        const schedule=()=>r.schedule(33,()=>ran++,()=>expired++);
        for(const [low,high] of [[200,1200],[1600,3200],[1600,6400],[1600,8000]]){
            schedule();schedule();
            assert.equal(timers.size,1);
            const {ms}=timers.get(r.timer);
            assert(ms>=low && ms<high && Number.isInteger(ms));
            if(!ran)bins[Math.floor((ms-200)/100)]++;
            tick(r.timer);
        }
        assert.equal(ran,4);
        now=179999;
        schedule();tick(r.timer);
        assert.equal(now,180000);assert.equal(expired,1);assert.equal(ran,4);
        r.reset();
        schedule();
        const stale=timers.get(r.timer);
        r.schedule(34,()=>ran++,()=>expired++);
        assert.equal(timers.size,1);
        stale.fn();
        assert.equal(ran,4);
        r.reset();
        assert.equal(timers.size,0,'cancel timer after wave change');
    }
    return bins;
}
function spread(bins){
    assert.equal(bins.reduce((a,b)=>a+b),1024);
    assert(bins.every(n=>n>0 && n<205),'retries concentrated');
}
const bins=wave(random);
spread(bins);
assert.throws(()=>spread(wave(()=>0)),/concentrated/);
const report={clients:1024,bins,deadline:180000};
if(process.argv[2])fs.writeFileSync(process.argv[2],JSON.stringify(report,null,2));
console.log('verified scheduled delays',JSON.stringify(report));
