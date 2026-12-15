'use strict';
// 캐릭터 서버가 같은 복구 요청을 다시 받는 간격은 1.5초다. 첫 단절도 분산한다.
class UpdateRetry {
  constructor(random=Math.random,clock=performance) {
    this.random=random;
    this.clock=clock;
    this.reset();
  }
  reset(){
    clearTimeout(this.timer);
    this.timer=null;
    this.wave=0;
    this.deadline=0;
    this.attempt=0;
  }
  waitMs(){
    const first=this.attempt===0;
    const min=first?200:1600;
    const max=first?1200:Math.min(8000,3200*2**Math.min(this.attempt-1,2));
    return Math.floor(min+(max-min)*this.random());
  }
  schedule(wave,resume,expired){
    if(!wave)return;
    if(this.wave!==wave){
      this.reset();
      this.wave=wave;
      this.deadline=this.clock.now()+180000;
    }
    if(this.timer!==null)return;
    const left=this.deadline-this.clock.now();
    if(left<=0){expired();return;}
    const wait=Math.min(left,this.waitMs());
    ++this.attempt;
    const timer=setTimeout(()=>{
      if(this.timer!==timer || this.wave!==wave)return;
      this.timer=null;
      if(this.clock.now()>=this.deadline)expired();
      else resume();
    },wait);
    this.timer=timer;
  }
}
if(typeof module!=='undefined')module.exports={UpdateRetry};
