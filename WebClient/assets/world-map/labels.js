// 배경과 핀은 고정하고, 글자가 겹칠 때만 주변의 빈 자리로 옮긴다.
function layoutWorldMapLabels(figure){
  const area=figure.getBoundingClientRect();
  if(!area.width || !area.height) return;
  const labels=[...figure.querySelectorAll('.place-label')].filter(label=>label.offsetWidth);
  for(const label of labels) label.style.removeProperty('transform');
  const frames=labels.map(label=>label.getBoundingClientRect());
  const pins=labels.map(label=>{
    const r=label.parentElement.getBoundingClientRect();
    return {x:r.left+r.width/2,y:r.top+r.height/2};
  });
  const occupied=[], ns='http://www.w3.org/2000/svg';
  figure.querySelector('.label-leaders')?.remove();
  const leaders=document.createElementNS(ns,'svg');
  leaders.classList.add('label-leaders'); leaders.setAttribute('aria-hidden','true');
  const directions=[[0,-1],[0,1],[-1,0],[1,0],[-.7,-.7],[.7,-.7],[-.7,.7],[.7,.7]];
  for(let i=0;i<labels.length;i++){
    const rect=frames[i], pin=pins[i];
    function place(dx,dy){
      const x=rect.left+dx, y=rect.top+dy, right=x+rect.width, bottom=y+rect.height;
      if(x<area.left || right>area.right || y<area.top || bottom>area.bottom) return false;
      if(occupied.some(r=>x<r.right+2 && right>r.x-2 && y<r.bottom+2 && bottom>r.y-2)) return false;
      if(pins.some((p,j)=>i!==j && p.x>x-4 && p.x<right+4 && p.y>y-4 && p.y<bottom+4)) return false;
      if(dx || dy) labels[i].style.transform='translate(calc(-50% + '+dx+'px), '+dy+'px)';
      occupied.push({x,y,right,bottom});
      const endX=Math.max(x,Math.min(right,pin.x)), endY=Math.max(y,Math.min(bottom,pin.y));
      if(Math.hypot(endX-pin.x,endY-pin.y)>11){
        const line=document.createElementNS(ns,'line');
        line.setAttribute('x1',pin.x-area.left); line.setAttribute('y1',pin.y-area.top);
        line.setAttribute('x2',endX-area.left); line.setAttribute('y2',endY-area.top);
        leaders.append(line);
      }
      return true;
    }
    if(place(0,0)) continue;
    let placed=false;
    for(let distance=6;distance<=144 && !placed;distance+=6)
      placed=directions.some(([dx,dy])=>place(Math.round(dx*distance),Math.round(dy*distance)));
    if(!placed) occupied.push(rect);
  }
  figure.append(leaders);
}
