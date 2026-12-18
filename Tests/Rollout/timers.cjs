'use strict';
const assert=require('node:assert/strict');
const {lab}=require('./lab.cjs');
const {ready}=require('./switch.cjs');
const {notice,transfer,prepared}=require('./moves.cjs');
const {until,delay,P}=require('./client.cjs');
const move=process.argv[2]==='timers';
const {S2C_ACTOR_BUFF:buff,S2C_MY_STATS:stats,S2C_SKILL_COOLDOWN_REMAIN:cooldown}=P.MSG;

async function timers(t){
    const player=y=>prepared(t,'z1','map_id=0,x=42,y='+y+',level=50,hp=3000,mp=240,job=1,money=500');
    let a=await player(40), b=await player(41);
    const base=await a.take(stats),def=await b.take(stats);
    const raw=base.attack-def.defense,high=2*base.attack-def.defense;
    assert(raw>0 && high>raw);
    async function hit(){
        a.send(P.enc.moveStop(2,a.me.x,a.me.y));
        a.send(P.enc.attack(b.me.playerId));
        const result=g=>until(()=>{
            const i=g.messages.findIndex(p=>p.type===P.MSG.S2C_DAMAGE &&
                p.targetId===b.me.playerId && p.attackerId===a.me.playerId);
            if(i>=0)return g.messages.splice(i,1)[0];
        },'damage',2500);
        const [left,right]=await Promise.all([result(a),result(b)]);
        assert.equal(left.damage,right.damage);
        assert.equal(left.remainHp,right.remainHp);
        assert.equal(left.remainHp,b.me.hp-left.damage);
        b.me.hp=left.remainHp; // 다음 타격과 서버 이전 때 마지막으로 확인한 체력과 대조한다.
        return left.damage;
    }
    await delay(700);
    assert.equal(await hit(),raw);
    const anchor=performance.now(),wall=Date.now();
    a.send(P.enc.useSkill(3));
    const cast=await a.take(buff),boost=await a.take(stats);
    assert.deepEqual([cast.buffId,cast.remainMs,boost.attack],[1,30000,2*base.attack]);
    const due=cast.receivedAt+cast.remainMs,readyAt=cast.receivedAt+60000;
    async function waitFor(at){
        while(performance.now()<at)await delay(Math.ceil(at-performance.now()));
    }
    let savedDrift=0;
    if(move){
        // 출발 서버에서 충분히 오래 머물러 명목 틱과 실제 시간의 누적 오차를 잡는다.
        await waitFor(due-15000);
        await ready(t);await t.command('switch');await t.synced();await t.command('start');
        await Promise.all([notice(a,1),notice(b,1)]);
        t.beforeArrival=async person=>{
            if(person!==a)return;
            const [row]=await t.sql('SELECT buffs,skill_cooldowns FROM characters WHERE character_id=?',[a.id]);
            const end=Number(row.buffs.readBigInt64LE(4)),next=Number(row.skill_cooldowns.readBigInt64LE(4));
            assert.equal(next-end,30000);
            savedDrift=Math.round(end-wall-(due-anchor));
            console.log('saved deadline delta ms',savedDrift);
        };
        [a,b]=await Promise.all([transfer(t,a,'z2'),transfer(t,b,'z2')]);
        const active=await a.take(buff),cool=await a.take(cooldown);
        assert.deepEqual([active.buffId,cool.skillId,cool.remainMs-active.remainMs],[1,3,30000]);
        assert.equal((await a.take(stats)).attack,boost.attack);
        assert.equal((await b.take(stats)).defense,def.defense);
    }
    await waitFor(due-2500);
    assert.equal(await hit(),high);
    await waitFor(due+125);
    const when=performance.now(),damage=await hit();
    const ended=await a.take(buff),off=await a.take(stats);
    console.log('damage normal, buff, after deadline',raw,high,damage,'sent ms',Math.round(when-due),
        'expire ms',Math.round(ended.receivedAt-due),'stat ms',Math.round(off.receivedAt-due));
    assert.equal(damage,raw,'buff damage after deadline');
    assert.deepEqual([ended.buffId,ended.remainMs,off.attack],[1,0,base.attack]);
    for(const delta of [ended.receivedAt-due,off.receivedAt-due,savedDrift])assert(Math.abs(delta)<125);
    // 저장값·입장 패킷과 실제 사용 판정을 따로 확인한다.
    await waitFor(readyAt-650);
    a.send(P.enc.useSkill(3));
    const fail=await a.take(P.MSG.S2C_SKILL_FAIL,2000);
    assert.deepEqual([fail.skillId,fail.reasonName],[3,'COOLDOWN']);
    await waitFor(readyAt+125);
    a.send(P.enc.useSkill(3));
    const again=await a.take(buff,2000);
    assert.deepEqual([again.buffId,again.remainMs,(await a.take(stats)).attack],[1,30000,boost.attack]);
    console.log('recast rejected before and accepted after 60s, response ms',Math.round(again.receivedAt-readyAt));
}
// 시전이 있는 대치유는 끝 검사 통과 시점부터 60초다. 시작 시각으로 저장하면 약 1.5초가 빠진다.
async function castMove(t){
    const g=await prepared(t,'z1','map_id=0,x=42,y=40,level=50,hp=800,mp=240,job=4');
    await ready(t);
    g.send(P.enc.useSkill(34));
    const cast=await g.take(P.MSG.S2C_SKILL_CAST);
    assert.equal(cast.skillId,34);
    const reject=async (who,why)=>{
        who.send(P.enc.useSkill(34));
        const response=await who.take(P.MSG.S2C_SKILL_FAIL);
        assert.deepEqual([response.skillId,response.reasonName],[34,why]);
    };
    await reject(g,'CASTING');
    const heal=await g.take(P.MSG.S2C_ACTOR_STATS);
    assert(heal.hp>g.me.hp && heal.receivedAt-cast.receivedAt>=1400);
    g.me.hp=heal.hp;
    await reject(g,'COOLDOWN');
    await t.command('switch');await t.synced();await t.command('start');
    await notice(g,1);
    const next=await transfer(t,g,'z2');
    const remain=await next.take(cooldown);
    assert.equal(remain.skillId,34);
    const drift=remain.receivedAt+remain.remainMs-heal.receivedAt-60000;
    assert(Math.abs(drift)<250,'cooldown drift ms '+drift);
    await reject(next,'COOLDOWN');
    console.log('verified cast completion, duplicate rejection and cooldown after move, drift ms',Math.round(drift));
}
lab(process.argv[2]==='castmove'?castMove:timers,{booking:move}).catch(e=>{console.error(e.stack);process.exitCode=1;});
