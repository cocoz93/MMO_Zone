// 도트 고르게 키우기 — 월드 그림(땅 · 나무 · 집 · 사람 · 몬스터 · 스킬 이펙트)을 화면 크기로 미리 구워 두고 1:1 로 찍는다
//   왜: 한 칸 36점을 44.77px(창 세로 985)처럼 딱 안 떨어지는 배율로 키우면 한 점이 1px 이거나 2px 가 되고, 걸을 때 그 자리가 매 장 바뀌어 그림이 떨린다
//   어떻게: 도트 확대 규칙(Scale2x 두 번 = 4배)으로 키운 뒤 화면 크기로 넓이 평균을 내고 또렷함을 되살린다. 땅처럼 꽉 찬 그림은 Lanczos3
//   굽기는 워커가 한다 — 다 구울 때까지는 옛 방식으로 그린다(멈추지 않게). 기본은 켜짐 · 주소 ?crisp=0 또는 F9 로 끔
//   비교 자료: MyDocs/claude-plans/pixel-compare-20261223/index.html
//   스킬 이펙트는 띠를 통째로 구운 뒤에만 쓴다(fxReady) — 내 직업 것은 접속할 때 미리 굽고(fxWarm), 남의 것은 처음 한 번만 옛 방식으로 나온다
(() => {
// 값의 근거 — 비교 10장면에서 옛 방식과 또렷함이 같아지는 세기(사람 · 몬스터 62 → 61 · 땅 19.3 → 19.6). 0.3 은 흐리고 0.8(땅)은 자글거렸다
const SHARP_SPRITE = 0.6, SHARP_GROUND = 0.4;
const BIG = 400;                       // 이 폭부터는 도트 확대 규칙 대신 Lanczos3(가장 큰 사냥터 물건 396 은 도트로)
const TILE = 512, WHOLE_MAX = 1024;    // 화면에서 WHOLE_MAX px 보다 큰 그림(마을 땅 3760px)은 TILE px 조각으로 — 보이는 조각만 굽는다
const MEM_MAX = 192 * 1024 * 1024;     // 구운 그림을 들고 있을 바이트 — 넘으면 오래 안 쓴 것부터 버린다
const WORKERS = 2, IN_FLIGHT = 4;      // 워커 수 · 한 번에 맡길 장 수(나머지는 줄 — 지금 보이는 것이 먼저)

// ---- 워커에서 도는 부분(글자로 떠서 넘긴다 — 바깥 이름을 쓰지 말 것) ----
function workerMain(){
  const sinc = x => x === 0 ? 1 : Math.sin(Math.PI*x)/(Math.PI*x), lz = x => Math.abs(x) < 3 ? sinc(x)*sinc(x/3) : 0;
  // 화면 점 i(= o0 ~ o0+n) 하나가 원본 어느 점을 얼마씩 섞나. 원본 점 번호는 전체 그림 기준이고 [lo,hi] 밖은 끝 점으로 — 돌려줄 때 lo 를 뺀다
  const tapsArea = (S, D, o0, n, lo, hi) => { const r=[]; for(let i=o0;i<o0+n;i++){ const a=i*S/D, b=(i+1)*S/D, l=[];
    for(let k=Math.floor(a); k<Math.ceil(b-1e-9); k++){ const w=(Math.min(b,k+1)-Math.max(a,k))*D/S; if(w>1e-6 && k>=lo && k<=hi) l.push(k-lo, w); } r.push(l); } return r; };
  const tapsLz = (S, D, o0, n, lo, hi) => { const s=Math.max(1,S/D), r=[]; for(let i=o0;i<o0+n;i++){ const c=(i+.5)*S/D-.5, l=[]; let t=0;
    for(let k=Math.ceil(c-3*s); k<=c+3*s; k++){ const w=lz((k-c)/s); if(w){ l.push(Math.min(hi,Math.max(lo,k))-lo, w); t+=w; } } for(let j=1;j<l.length;j+=2) l[j]/=t; r.push(l); } return r; };
  // Scale2x — 색이 비슷한 이웃끼리만 비스듬히 잇는다(새 색을 안 만든다)
  function up2(u, w, h){ const o=new Uint32Array(w*h*4);
    const eq=(a,b)=> a===b || ((a>>>24)===(b>>>24) && (a>>>24)>0 && Math.abs((a&255)-(b&255))+Math.abs((a>>8&255)-(b>>8&255))+Math.abs((a>>16&255)-(b>>16&255))<24);
    for(let y=0;y<h;y++){ const up=(y?y-1:0)*w, dn=(y<h-1?y+1:y)*w, me=y*w; for(let x=0;x<w;x++){
      const e=u[me+x], b=u[up+x], g=u[dn+x], d=u[me+(x?x-1:0)], f=u[me+(x<w-1?x+1:x)], i=y*4*w+x*2; let p=e,q=e,r=e,s=e;
      if(!eq(b,g) && !eq(d,f)){ if(eq(d,b)) p=d; if(eq(b,f)) q=f; if(eq(d,g)) r=d; if(eq(g,f)) s=f; }
      o[i]=p; o[i+1]=q; o[i+2*w]=r; o[i+2*w+1]=s; } }
    return o; }
  // j = { rx,ry 받은 조각의 원본 자리 · sw,sh 원본 전체 크기 · W,H 화면 전체 크기 · ox,oy,ow,oh 구울 화면 네모 }
  function bake(px, rw, rh, j){
    let opaque=true; for(let i=3;i<px.length;i+=4) if(px[i]<255){ opaque=false; break; }
    // 이펙트는 칸이 커도 도트 그림이다(칸 380~440)
    const big=opaque || (!j.fx && j.sw>=j.big); let {rx,ry}=j, S=j.sw, T=j.sh, x0=j.ox-1, y0=j.oy-1, x1=j.ox+j.ow+1, y1=j.oy+j.oh+1;   // 둘레 1px 더 — 또렷하게 하기가 이웃을 본다
    let u=new Uint32Array(px.buffer, px.byteOffset, rw*rh);
    if(!opaque){   // 빈 둘레를 잘라 낸다(88px 사람은 160 칸의 1/4 만 찬다)
      let a=rw,b=rh,c=-1,d=-1; for(let y=0;y<rh;y++)for(let x=0;x<rw;x++) if(px[(y*rw+x)*4+3]){ if(x<a)a=x; if(x>c)c=x; if(y<b)b=y; if(y>d)d=y; }
      if(c<0) return null;
      a=Math.max(0,a-2); b=Math.max(0,b-2); c=Math.min(rw-1,c+2); d=Math.min(rh-1,d+2);
      const w=c-a+1, h=d-b+1, v=new Uint32Array(w*h); for(let y=0;y<h;y++) v.set(u.subarray((b+y)*rw+a,(b+y)*rw+a+w), y*w);
      u=v; rx+=a; ry+=b; rw=w; rh=h;
      x0=Math.max(x0,Math.floor(rx*j.W/S)-3); y0=Math.max(y0,Math.floor(ry*j.H/T)-3); x1=Math.min(x1,Math.ceil((rx+rw)*j.W/S)+3); y1=Math.min(y1,Math.ceil((ry+rh)*j.H/T)+3);
    }
    x0=Math.max(0,x0); y0=Math.max(0,y0); x1=Math.min(j.W,x1); y1=Math.min(j.H,y1);
    const W=x1-x0, H=y1-y0; if(W<1 || H<1) return null;
    if(!big) for(let k=0;k<2;k++){ u=up2(u,rw,rh); rw*=2; rh*=2; rx*=2; ry*=2; S*=2; T*=2; }
    const taps=big?tapsLz:tapsArea, tx=taps(S,j.W,x0,W,rx,rx+rw-1), ty=taps(T,j.H,y0,H,ry,ry+rh-1), p=new Uint8Array(u.buffer,u.byteOffset,u.length*4);
    const m=new Float32Array(W*rh*4), n=new Float32Array(W*H*4);
    for(let y=0;y<rh;y++)for(let x=0;x<W;x++){ const l=tx[x]; let r=0,g=0,b=0,A=0; for(let k=0;k<l.length;k+=2){ const i=(y*rw+l[k])*4, a=p[i+3]*l[k+1]/255; r+=p[i]*a; g+=p[i+1]*a; b+=p[i+2]*a; A+=a; } const o=(y*W+x)*4; m[o]=r; m[o+1]=g; m[o+2]=b; m[o+3]=A; }
    for(let y=0;y<H;y++){ const l=ty[y]; for(let k=0;k<l.length;k+=2){ const v=l[k+1]; for(let i=l[k]*W*4,o=y*W*4,e=o+W*4;o<e;i++,o++) n[o]+=m[i]*v; } }
    const out=new ImageData(W,H), o=out.data, am=big?j.ground:j.sprite, L=W*4;
    for(let y=0;y<H;y++)for(let x=0;x<W;x++){ const i=(y*W+x)*4, A=n[i+3]; if(A<=.004) continue;
      const a=x>0 && n[i-1]>=.5 ? 1/n[i-1] : 0, b=x<W-1 && n[i+7]>=.5 ? 1/n[i+7] : 0, c=y>0 && n[i-L+3]>=.5 ? 1/n[i-L+3] : 0, d=y<H-1 && n[i+L+3]>=.5 ? 1/n[i+L+3] : 0;   // 이웃 넷 — 반 넘게 찬 것만(1/덮임)
      const N=(a>0)+(b>0)+(c>0)+(d>0);
      for(let k=0;k<3;k++){ const v=n[i+k]/A; let t=0; if(a) t+=n[i-4+k]*a; if(b) t+=n[i+4+k]*b; if(c) t+=n[i-L+k]*c; if(d) t+=n[i+L+k]*d; o[i+k]= N ? v+am*(v-t/N) : v; }
      // 이펙트는 반투명 빛이 있어 투명한 정도를 반(.5) 쪽으로 밀지 않고 이웃과의 차이만 되살린다
      const E = j.fx ? A+am*(A-((x>0?n[i-1]:0)+(x<W-1?n[i+7]:0)+(y>0?n[i-L+3]:0)+(y<H-1?n[i+L+3]:0))/4) : (A-.5)*(1+am)+.5;
      o[i+3]= opaque ? 255 : 255*Math.min(1,Math.max(0,E)); }
    // 덧댄 둘레를 떼고 돌려준다
    const cx=Math.max(x0,j.ox), cy=Math.max(y0,j.oy), cw=Math.min(x1,j.ox+j.ow)-cx, ch=Math.min(y1,j.oy+j.oh)-cy; if(cw<1 || ch<1) return null;
    const c=new OffscreenCanvas(cw,ch); c.getContext('2d').putImageData(out, x0-cx, y0-cy); return { bmp:c.transferToImageBitmap(), x:cx, y:cy };
  }
  onmessage = e => { const j=e.data, t0=performance.now(); let r=null, err='';
    try{ const w=j.bmp.width, h=j.bmp.height, c=new OffscreenCanvas(w,h), g=c.getContext('2d',{willReadFrequently:true}); g.drawImage(j.bmp,0,0); j.bmp.close(); r=bake(g.getImageData(0,0,w,h).data,w,h,j); }
    catch(x){ err=String(x); }
    postMessage({ key:j.key, r, err, ms:performance.now()-t0 }, r ? [r.bmp] : []); };
}

function create(){
  const ids=new WeakMap(), cache=new Map(), now=[], later=[], idle=[]; let nextId=0, bytes=0, busy=0, workers=null;
  const stat={ baked:0, bakeMs:0, bakeMax:0, old:0, crisp:0, evicted:0, errors:0 };
  const self={ on:false, frame:0, stat, bytes:()=>bytes, waiting:()=>busy+now.length+later.length+idle.length };
  function start(){ if(workers) return; const url=URL.createObjectURL(new Blob(['('+workerMain+')()'],{type:'text/javascript'}));
    workers=[...Array(WORKERS)].map(()=>{ const w=new Worker(url); w.onmessage=done; w.onerror=e=>{ console.warn('[crisp] 워커 오류 — 옛 방식으로 그린다', e.message); self.on=false; }; return w; }); }
  function done(e){ const {key,r,err,ms}=e.data, c=cache.get(key); busy--;
    if(err){ stat.errors++; console.warn('[crisp] 굽기 실패', key, err); }
    stat.baked++; stat.bakeMs+=ms; stat.bakeMax=Math.max(stat.bakeMax,ms);
    if(c){ c.state = err ? 'bad' : 'ready'; if(r){ c.bmp=r.bmp; c.x=r.x; c.y=r.y; bytes+=r.bmp.width*r.bmp.height*4; } } else if(r) r.bmp.close();
    if(bytes>MEM_MAX) evict(); pump(); }
  function evict(){ for(const [k,c] of [...cache].filter(([,c])=>c.state==='ready' && c.used<self.frame-2).sort((a,b)=>a[1].used-b[1].used)){ if(bytes<=MEM_MAX*0.8) break;
    if(c.bmp){ bytes-=c.bmp.width*c.bmp.height*4; c.bmp.close(); } cache.delete(k); stat.evicted++; } }
  function pump(){ while(busy<IN_FLIGHT){ const c=now.shift()||later.shift()||idle.shift(); if(!c) return;
    if(!c.keep && c.used<self.frame-120){ cache.delete(c.key); continue; }   // 창 크기를 끄는 동안 쌓인 옛 크기 · 지나간 자리는 안 굽는다
    busy++; const w=workers[(self.turn=(self.turn||0)+1)%WORKERS], j=c.job; c.job=null;
    createImageBitmap(c.im, j.sx+j.rx, j.sy+j.ry, j.rw, j.rh).then(bmp=>{ c.im=null; w.postMessage({...j,key:c.key,bmp,big:BIG,sprite:SHARP_SPRITE,ground:SHARP_GROUND},[bmp]); }).catch(
      x=>{ busy--; c.state='bad'; stat.errors++; console.warn('[crisp] 그림을 못 읽음', x); pump(); }); } }
  // 구운 조각 하나 — 없으면 맡기고 null. (sx,sy,sw,sh) 원본 네모를 W×H 로 키운 그림의 (ox,oy,ow,oh) 부분
  function piece(im, id, sx,sy,sw,sh, W,H, ox,oy,ow,oh, line=now, fx=false){
    const key=id+'|'+sx+'|'+sy+'|'+sw+'|'+sh+'|'+W+'|'+H+'|'+ox+'|'+oy; let c=cache.get(key);
    if(c){ if(line===now){ c.used=self.frame; if(c.state==='wait' && c.job)for(const l of [later,idle]){ const i=l.indexOf(c); if(i>=0){ l.splice(i,1); now.push(c); break; } } } return c; }
    const mx=Math.ceil(4*Math.max(1,sw/W))+1, my=Math.ceil(4*Math.max(1,sh/H))+1;   // 조각 둘레로 더 떠 줄 원본 점 — 이웃 조각과 이음매가 안 생기게
    const rx=Math.max(0,Math.floor(ox*sw/W)-mx), ry=Math.max(0,Math.floor(oy*sh/H)-my), rw=Math.min(sw,Math.ceil((ox+ow)*sw/W)+mx)-rx, rh=Math.min(sh,Math.ceil((oy+oh)*sh/H)+my)-ry;
    c={ key, im, state:'wait', used:self.frame, keep:line===idle, bmp:null, x:0, y:0, job:{sx,sy,sw,sh,rx,ry,rw,rh,W,H,ox,oy,ow,oh,fx} };
    cache.set(key,c); line.push(c); return c;
  }
  const TINT=document.createElement('canvas'), tx=TINT.getContext('2d');
  // drawImage 와 같은 인자. 그렸으면 true · 못 그리면(아직 굽는 중 · 돌린 그림) false — 부른 쪽이 옛 방식으로 그린다. tint = 맞았을 때 덮을 색
  self.draw=(ctx, im, a, tint)=>{
    const iw=im.naturalWidth||im.width, ih=im.naturalHeight||im.height; let sx=0,sy=0,sw=iw,sh=ih,dx,dy,dw,dh;
    if(a.length===8) [sx,sy,sw,sh,dx,dy,dw,dh]=a; else [dx,dy,dw=iw,dh=ih]=a;
    const t=ctx.getTransform(); if(t.b || t.c || t.a<=0 || t.d<=0 || dw<=0 || dh<=0 || sx%1 || sy%1 || sw%1 || sh%1){ stat.old++; return false; }
    const X=Math.round(t.e+dx*t.a), Y=Math.round(t.f+dy*t.d), W=Math.round(dw*t.a), H=Math.round(dh*t.d), CW=ctx.canvas.width, CH=ctx.canvas.height;
    if(W<1 || H<1 || X>=CW || Y>=CH || X+W<=0 || Y+H<=0) return true;   // 화면 밖
    let id=ids.get(im); if(!id) ids.set(im,id=++nextId);
    const parts=[]; let ready=true;
    if(W<=WHOLE_MAX && H<=WHOLE_MAX) parts.push(piece(im,id,sx,sy,sw,sh,W,H,0,0,W,H));
    else for(let y=Math.max(0,Math.floor(-Y/TILE)); y*TILE<H && Y+y*TILE<CH; y++) for(let x=Math.max(0,Math.floor(-X/TILE)); x*TILE<W && X+x*TILE<CW; x++)
      parts.push(piece(im,id,sx,sy,sw,sh,W,H,x*TILE,y*TILE,Math.min(TILE,W-x*TILE),Math.min(TILE,H-y*TILE)));
    // 한 줄짜리 동작 시트면 나머지 장도 미리 — 걷기 첫 바퀴에 옛 그림이 섞여 깜빡이지 않게
    if(a.length===8 && sy===0 && sh===ih && sw===sh && iw>sw && iw%sw===0) for(let f=0;f<iw;f+=sw) if(f!==sx) piece(im,id,f,0,sw,sh,W,H,0,0,W,H,later);
    pump();
    for(const c of parts) if(c.state!=='ready') ready=false;
    if(!ready && (parts.length===1 || tint)){ stat.old++; return false; }
    ctx.save(); ctx.setTransform(1,0,0,1,0,0); ctx.imageSmoothingEnabled=false;
    if(!ready){ stat.old++; ctx.drawImage(im,sx,sy,sw,sh,X,Y,W,H); } else stat.crisp++;   // 큰 땅은 옛 그림을 깔고 다 된 조각만 덮는다
    for(const c of parts){ if(!c.bmp) continue; const w=c.bmp.width, h=c.bmp.height;
      if(!tint){ ctx.drawImage(c.bmp,X+c.x,Y+c.y); continue; }
      if(TINT.width<w) TINT.width=w; if(TINT.height<h) TINT.height=h;
      tx.globalCompositeOperation='copy'; tx.drawImage(c.bmp,0,0); tx.globalCompositeOperation='source-atop'; tx.fillStyle=tint; tx.fillRect(0,0,w,h);
      ctx.drawImage(TINT,0,0,w,h,X+c.x,Y+c.y,w,h); }
    ctx.restore(); return true;
  };
  // ---- 스킬 이펙트 — 정사각 칸을 가로로 이은 띠. W = 화면에서 한 칸의 px ----
  // 띠를 통째로 맡긴다. 이미 다 구워 뒀으면 true
  function strip(im, W, line){ let id=ids.get(im), all=true; if(!id) ids.set(im,id=++nextId); const cell=im.naturalHeight;
    for(let x=0;x+cell<=im.naturalWidth;x+=cell){ const c=piece(im,id,x,0,cell,cell,W,W,0,0,W,W,line,true); if(c.state==='ready') c.used=self.frame; else all=false; }
    pump(); return all; }
  // 새 방식으로 그려도 되나 — 재생을 시작할 때 한 번 묻는다. 한 번 도는 동안 두 방식이 섞이면 번쩍여서 장마다 묻지 않는다
  //   WHOLE_MAX 보다 큰 것(화면을 다 덮는 이펙트)은 안 굽는다 — 1500×750px 짜리 124장이면 MEM_MAX 를 혼자 넘긴다
  self.fxReady=(im, W)=> W>0 && W<=WHOLE_MAX && strip(im, W, later);
  // 미리 굽기 — list = [[띠, W], …]. 땅 · 사람을 다 구운 뒤에 돈다. 다시 부르면 아직 못 구운 옛 크기는 버린다
  self.fxWarm=list=>{ for(const c of idle) cache.delete(c.key); idle.length=0; for(const [im,W] of list) if(W>0 && W<=WHOLE_MAX) strip(im, W, idle); };
  // f 번째 장을 (cx,cy) 가운데에, turn × 90도 돌려 찍는다. 구운 것이 없으면(재생 중에 창 크기가 바뀜) false
  self.fx=(ctx, im, f, cx, cy, W, turn)=>{
    const id=ids.get(im), cell=im.naturalHeight; if(!id) return false;
    const c=piece(im,id,f*cell,0,cell,cell,W,W,0,0,W,W,now,true); pump(); if(c.state!=='ready'){ stat.old++; return false; }
    stat.crisp++; if(!c.bmp) return true;   // 빈 장
    const t=ctx.getTransform(), X=Math.round(t.e+cx*t.a-W/2)+W/2, Y=Math.round(t.f+cy*t.d-W/2)+W/2, C=[1,0,-1,0][turn&3], S=[0,1,0,-1][turn&3];
    ctx.save(); ctx.setTransform(C,S,-S,C,X,Y); ctx.imageSmoothingEnabled=false; ctx.drawImage(c.bmp,c.x-W/2,c.y-W/2); ctx.restore(); return true;
  };
  // 워커를 못 만드는 창에서도 게임은 떠야 한다 — 그때는 꺼진 채로
  self.set=on=>{ try{ if(on) start(); self.on=!!on; }catch(x){ self.on=false; console.warn('[crisp] 켜지 못함 — 옛 방식으로 그린다', x); } };
  return self;
}
window.CRISP={ create };
})();
