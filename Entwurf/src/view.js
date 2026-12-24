const $=s=>document.querySelector(s), $$=s=>Array.from(document.querySelectorAll(s));
const device=$('#device'), chart=$('#chart');
const icons={
  save:'<path d="M4 3h12l5 5v12a1 1 0 0 1-1 1H4a1 1 0 0 1-1-1V4a1 1 0 0 1 1-1ZM7 3v6h9V3M7 21v-8h10v8M13 5v2"/>',
  folder:'<path d="M3 17V5a1 1 0 0 1 1-1h5l3 3h8v4M3 20l3-9h16l-3 9Z"/>',
  noise:'<path d="M1 12h2l1-5 2 11 2-15 2 12 2-7 2 13 2-17 2 13 2-8 1 3h2"/>',
  undo:'<path d="M3 11h10a7 7 0 0 1 7 7v1M9 5l-6 6 6 6"/>',
  redo:'<path d="M21 11H11a7 7 0 0 0-7 7v1M15 5l6 6-6 6"/>',
  copy:'<rect x="8" y="8" width="13" height="13" rx="2"/><path d="M15 5a2 2 0 0 0-2-2H5a2 2 0 0 0-2 2v8a2 2 0 0 0 2 2"/>',
  left:'<path d="m15 5-7 7 7 7"/>',right:'<path d="m9 5 7 7-7 7"/>',down:'<path d="m5 9 7 7 7-7"/>',
  pitch:'<path d="M2 4c4 0 8 15 20 15"/><circle cx="3" cy="4" r="1.5" fill="currentColor"/><circle cx="20" cy="19" r="1.5" fill="currentColor"/>',
  amp:'<path d="m2 19 5-14 8 6 7 8"/><circle cx="7" cy="5" r="1.45" fill="currentColor"/><circle cx="15" cy="11" r="1.4" fill="currentColor"/>',
  play:'<path d="M5 4c0-1 .9-1.6 1.8-1.1L21 11q1.5 1 0 2l-14.2 8.1Q5 22 5 20Z" fill="currentColor" stroke="none"/>',
  expand:'<path d="M8 3H3v5M3 16v5h5M16 21h5v-5M21 8V3h-5"/>',
  wave:'<path d="M2 10v4m4-8v12m4-16v20m4-15v10m4-13v16m4-11v6"/>',
  plus:'<path d="M12 5v14m-7-7h14"/>', close:'<path d="m6 6 12 12M18 6 6 18"/>',
  lock:'<rect x="4.5" y="10" width="15" height="11" rx="2"/><path d="M8 10V7a4 4 0 1 1 8 0v3M12 15v2"/>',
  free:'<rect x="4.5" y="10" width="15" height="11" rx="2"/><path d="M8 10V7a4 4 0 1 1 8 0M12 15v2"/>',
  scope:'<circle cx="12" cy="12" r="7.5"/><path d="M12 1v6m0 10v6M1 12h6m10 0h6"/><circle cx="12" cy="12" r="1" fill="currentColor"/>',
  trash:'<path d="M3 6h18M9 6V3h6v3M6 6l1 15h10l1-15m-8 4 .3 7m3.7-7-.3 7"/>',
  signal:'<path d="M4 20v-3m5 3v-8m5 8V8m5 12V3" stroke-width="2.7"/>',
  download:'<path d="M12 2v13m-5-5 5 5 5-5M4 15v5h16v-5"/>',
  upload:'<path d="M12 16V3M7 8l5-5 5 5M3 15v5h18v-5"/>',
  help:'<circle cx="12" cy="12" r="10"/><path d="M9 9a3 3 0 1 1 4.5 2.6C12 12.5 12 13 12 14m0 3v.1"/>'
};
const icon=k=>'<svg class="ico" viewBox="0 0 24 24" aria-hidden="true">'+icons[k]+'</svg>';
for(const el of $$('[data-icon]')){
  el.innerHTML=icon(el.dataset.icon);
  if(el.title) el.setAttribute('aria-label',el.title);
}
const fmt=(n,d=2)=>Number.isFinite(n)?(Math.abs(n)<.5*10**(-d)?0:n).toFixed(d).replace('-','−'):'−∞';
const briefNumber=n=>Number.isFinite(n)?String(Number(n.toFixed(2))).replace('-','−'):'−∞';
const formatCurve=value=>classicSweep()?fmt(value,3).replace('.',','):fmt(value);
const pointName=(i,arr)=>i===0?'Start':i===arr.length-1?'End':'P'+i;
function numeric(key,value,label,read=false) {
  return read?'<span class="num read">'+value+'</span>':'<button class="num" data-edit="'+key+'" title="'+label+'" aria-label="'+label+'">'+value+'</button>';
}
const active=(selector,on)=>$(selector).setAttribute('aria-pressed',String(on));

const X0=63,X1=901,Y0=23,Y1=385,XW=X1-X0,YH=Y1-Y0;
const duration=()=>Math.max(toneLength(current()),audio.length*1000/rate);
const sx=t=>X0+XW*(logTime?Math.log1p(t/10)/Math.log1p(duration()/10):t/duration());
const it=x=>{const u=clamp((x-X0)/XW,0,1); return logTime?10*Math.expm1(u*Math.log1p(duration()/10)):duration()*u};
const pitchTop=()=>Math.max(12000,...current().pitch.map(p=>p.v*1.12));
const minPitch=()=>Math.min(16,...current().pitch.map(p=>p.v*.88));
const ampTop=()=>Math.max(1.15,...current().amp.map(p=>p.v*1.07));
function sy(v){
  const u=view==='pitch'? Math.log(v/minPitch())/Math.log(pitchTop()/minPitch()):v/ampTop();
  return Y1-clamp(u,0,1)*YH;
}
function iv(y){
  const u=clamp((Y1-y)/YH,0,1);
  return view==='pitch'?minPitch()*(pitchTop()/minPitch())**u:ampTop()*u;
}
function ticks(end,scaleX=sx){
  const source=logTime?[0,1,2,5,10,20,30,50,75,100,150,200,300,500,700,1000,1500,2000,3000,5000]:[];
  if(!logTime){
    const s=[.25,.5,1,2,5,10,20,25,50,100,200,250,500,1000].find(x=>end/x<=12)||1000;
    for(let i=0;i<end;i+=s) source.push(i);
  }
  let x=-100;
  const visible=[];
  for(const t of source){
    const gap=device.classList.contains('compact')?62:41;
    if(t>end||scaleX(t)-x<gap||X1-scaleX(t)<gap+2) continue;
    visible.push(t);x=scaleX(t);
  }
  return visible;
}
function drawGraph(){
  if(noiseView)return drawNoiseGraph();
  const p=current(), list=p[view], idx=selected[view], selection=list[idx];
  const end=duration(), sweepX=sx(p.sweep), pointMs=selection.t*p.sweep;
  const pointX=sx(pointMs),pointY=sy(selection.v);
  const mid=(Y0+Y1)/2;
  let grid='',labels='';
  const line=(x,y,x2,y2,stroke,w=1,dash='')=>'<path d="M'+x+' '+y+' L'+x2+' '+y2+'" stroke="'+stroke+'" stroke-width="'+w+'" stroke-dasharray="'+dash+'"/>';
  const text=(x,y,val,anchor='middle',c='')=>'<text x="'+x+'" y="'+y+'" class="'+c+'" text-anchor="'+anchor+'">'+val+'</text>';
  for(const t of ticks(end)){
    const x=sx(t);
    grid+=line(x,Y0,x,Y1,'#67443127');
    labels+=text(x,Y1+25,t);
  }
  labels+=text(X1+10,Y1+25,'ms','end');
  const major=view==='pitch'?[10000,5000,2000,1000,500,200,100,50,20]:[0,-3,-6,-9,-12,-18,-24,-Infinity];
  let prev=-500;
  for(const v of major){
    const y=sy(view==='pitch'?v:gain(v));
    if(y-prev<(device.classList.contains('compact')?26:21)) continue;
    prev=y;
    grid+=line(X0,y,X1,y,'#67443126');
    labels+=text(X0-14,y+4.5,view==='pitch'?(v>=1000?v/1000+'k':v):fmt(v,0),'end');
  }
  labels+=text(X0-14,16,view==='pitch'?'Hz':'dB','end');
  let wave='';
  if(showWave){
    const mag=YH*.39/Math.max(.18,audio.peak);
    const step=Math.max(1,Math.floor(audio.wav.length/11000));
    let points='M'+X0+' '+mid;
    for(let i=0;i<(audio.scopeRate?audio.wav.length:audio.length);i+=step){
      const x=sx(i/(audio.scopeRate||rate)*1000), y=mid-audio.wav[i]*mag;
      points+='L'+x.toFixed(2)+' '+y.toFixed(2);
    }
    wave='<path d="'+points+'L'+X1+' '+mid+'Z" fill="url(#waveFill)" stroke="#384c4e85" stroke-width=".89" stroke-linejoin="round"/>';
    wave+=line(X0,mid,X1,mid,'#49565785',1.2);
  }
  let path='M'+X0+' '+sy(list[0].v),segments='';
  const bending=drag?.kind==='bend';
  for(let j=0;j<list.length-1;j++){
    const a=list[j],b=list[j+1],x0=sx(a.t*p.sweep),x1=sx(b.t*p.sweep);
    const count=Math.max(8,Math.ceil((x1-x0)*1.5));
    let part='';
    for(let i=1;i<=count;i++){
      const x=x0+(x1-x0)*i/count;
      const value=i===count?b.v:along(list,it(x)/p.sweep);
      part+='L'+x.toFixed(2)+' '+sy(value).toFixed(2);
    }
    path+=part;
    const d='M'+x0+' '+sy(a.v)+part;
    segments+='<g data-segment="'+j+'" class="segment'+(bending&&drag.key===j?' bending':'')+'">'+
      '<path d="'+d+'" class="lineHit"/><path d="'+d+'" class="lineGlow"/></g>';
  }
  let nodes='';
  for(const [i,n] of list.entries()){
    const x=sx(n.t*p.sweep),y=sy(n.v),hot=i===idx;
    nodes+='<g data-point="'+i+'" role="button" aria-label="'+pointName(i,list)+' '+fmt(n.t*p.sweep)+' ms" class="point" transform="translate('+x+' '+y+')">'+
      '<circle r="17" fill="transparent"/>'+
      (n.lock&&!hot?'<circle r="11" fill="none" stroke="var(--spot)" stroke-width="1.4"/>':'')+
      (hot?'<circle r="15" fill="var(--jewel)" opacity=".23"/><circle r="11.4" fill="var(--cream)" stroke="var(--spot)" stroke-width="1.25"/>':'')+
      '<circle class="grip" r="'+(hot?8.3:7.15)+'" fill="'+(hot?'var(--trace)':'var(--cream)')+'" stroke="'+(hot?'var(--cream)':'var(--accent)')+'" stroke-width="2" filter="url(#pinShadow)"/>'+
      (hot?'<circle r="2.55" fill="var(--cream)"/>':'<circle r="2.9" fill="var(--trace)"/>')+
      '</g>';
  }
  const gradients='<defs><linearGradient id="waveFill" x1="0" x2="0" y1="0" y2="1">'+
   '<stop offset="0" stop-color="#455c60" stop-opacity=".68"/><stop offset=".46" stop-color="#57757a" stop-opacity=".38"/><stop offset="1" stop-color="#39565d" stop-opacity=".62"/></linearGradient>'+
   '<linearGradient id="tint" x1="0" x2="0" y1="0" y2="1"><stop stop-color="var(--jewel)" stop-opacity=".19"/><stop offset="1" stop-color="var(--jewel)" stop-opacity=".02"/></linearGradient>'+
   '<filter id="pinShadow" x="-60%" y="-60%" width="220%" height="220%"><feDropShadow dx="0" dy="1.3" stdDeviation="1.15" flood-color="#54391c" flood-opacity=".33"/></filter></defs>';
  let tail='';
  if(sweepX<X1-1){
    tail='<path fill="#fffaf127" d="M'+sweepX+' '+Y0+'H'+X1+'V'+Y1+'H'+sweepX+'Z"/>'+
      line(sweepX,Y0,sweepX,Y1,'#5e493d7d',1,'4 5')+
      (view==='pitch'?line(sweepX,sy(list.at(-1).v),X1,sy(list.at(-1).v),'var(--accent)',1.55,'4 4'):'');
    if(X1-sweepX>51) tail+=text((sweepX+X1)*.5,Y0+17,'Tail');
  }
  const guide=line(pointX,Y0,pointX,Y1,'var(--accent)',1.1,'4 4');
  const fadeX=sx(toneLength(p)-audio.fadeMs),endX=sx(toneLength(p));
  // The editable points describe the unscaled envelope. Draw the final
  // level separately, even if the fade starts before the last point.
  let decayTrace='';
  if(view==='amp'){
    const startX=Math.min(fadeX,sweepX),steps=Math.max(2,Math.ceil(endX-startX));
    let d='';
    for(let i=0;i<=steps;i++){
      const x=startX+(endX-startX)*i/steps,t=it(x);
      const u=clamp(1-(toneLength(p)-t)/audio.fadeMs,0,1);
      const level=along(list,t/p.sweep)*fadeGain(p.shape,u);
      d+=(i?'L':'M')+x.toFixed(2)+' '+sy(level).toFixed(2);
    }
    decayTrace='<path id="decayTrace" d="'+d+'" fill="none" stroke="var(--spot)" stroke-width="2.4" stroke-dasharray="5 5" stroke-linecap="round" pointer-events="none"/>';
  }
  const fadeLabel=read('decay')<300000/rate?'Min. fade '+briefNumber(audio.fadeMs):'Decay '+briefNumber(read('decay'));
  const fadeZone='<g class="decayRange" pointer-events="none">'+
    '<rect x="'+fadeX+'" y="'+Y0+'" width="'+(endX-fadeX)+'" height="'+YH+'" fill="#11767b1f"/>'+
    line(fadeX,Y0,fadeX,Y1,'#086f76',1.6,'4 4')+
    text(fadeX>X0+200?fadeX-8:fadeX+8,Y0+18,fadeLabel+' ms',fadeX>X0+200?'end':'start','decayLabel')+'</g>';
  chart.setAttribute('aria-label',view+' envelope');
  chart.innerHTML=gradients+grid+tail+labels+wave+fadeZone+
   '<path d="'+path+'V'+Y1+'H'+X0+'Z" fill="url(#tint)"/>'+guide+
   '<path d="'+path+'" fill="none" stroke="#fff9ef" stroke-opacity=".92" stroke-width="6"/>'+
   '<path d="'+path+'" fill="none" stroke="var(--trace)" stroke-width="3.3" stroke-linejoin="round"/>'+decayTrace+segments+nodes;
  const flag=$('#flag');
  const flagNumber=(key,label,value)=>'<button data-field="'+key+idx+'" title="Edit '+label+'">'+value+'</button>';
  const time=briefNumber(pointMs)+' ms', level=view==='pitch'?fmt(selection.v)+' Hz':fmt(db(selection.v))+' dB';
  flag.innerHTML=(selection.lock?icon('lock'):'')+
    '<span>'+(idx===0?time:flagNumber('t','time',time))+'</span><span>'+flagNumber('v',view,level)+'</span>';
  let anchorX=pointX,anchorY=pointY;
  if(bending){
    anchorX=sx(drag.u*p.sweep);
    anchorY=sy(along(list,drag.u));
    flag.innerHTML='<span>'+pointName(idx,list)+' → '+pointName(idx+1,list)+'</span><span>'+curveLabel()+' '+formatCurve(curveValue(list[idx]))+'</span>';
    chart.insertAdjacentHTML('beforeend','<circle cx="'+anchorX+'" cy="'+anchorY+'" r="5.6" fill="var(--cream)" stroke="var(--trace)" stroke-width="2.5" pointer-events="none"/>');
  }
  const margin=(flag.offsetWidth/2+3)*925/chart.clientWidth;
  const right=anchorX<margin&&anchorY<90;
  const fc=right?anchorX+margin+18*925/chart.clientWidth:clamp(anchorX,margin,925-margin);
  flag.classList.toggle('atRight',right);
  flag.classList.toggle('below',!right&&anchorY<(flag.offsetHeight+32)*424/chart.clientHeight);
  flag.style.left=(100*fc/925)+'%';flag.style.top=(100*anchorY/424)+'%';
  flag.style.setProperty('--tail','calc(50% + '+(anchorX-fc)*chart.clientWidth/925+'px)');
}
function drawTable(){
  const p=current(), list=p[view], idx=selected[view], isPitch=view==='pitch';
  $('#shapeControl').hidden=isPitch;
  if(!isPitch){
    shapeSlider.style.setProperty('--pos',p.shape*100+'%');
    shapeSlider.setAttribute('aria-valuenow',p.shape);
    $('[data-edit="shape"]').textContent=fmt(p.shape);
    let d='M2 2';
    for(let x=1;x<=30;x++)d+='L'+(x+2)+' '+(20-18*fadeGain(p.shape,x/30)).toFixed(2);
    $('#shapeCurve').setAttribute('d',d);
  }
  $('#pointTitle').textContent=isPitch?'Pitch points':'Amp points';
  $('#column').innerHTML=isPitch?'Pitch <em>Hz</em>':'Gain <em>dB</em>';
  $('.row.labels span:last-child').textContent=curveLabel();
  $('#rows').innerHTML=list.map((n,i)=>{
    const start=i===0,end=i===list.length-1,fixed=start||end,label=pointName(i,list);
    const lock=fixed?'<span></span>':'<button data-lock="'+i+'" class="lock '+(n.lock?'checked':'')+'" title="'+(n.lock?'Release time':'Lock time')+'" aria-label="Lock time for '+label+'" aria-pressed="'+n.lock+'">'+icon(n.lock?'lock':'free')+'</button>';
    return '<div class="row '+(idx===i?'selected':'')+'" data-row="'+i+'">'+
      '<button class="pointname" title="Select '+label+'">'+label+'</button>'+
      numeric('t'+i,fmt(n.t*p.sweep),label+' time in milliseconds',start)+lock+
      numeric('v'+i,fmt(isPitch?n.v:db(n.v)),label+(isPitch?' pitch in Hz':' gain in dB'))+
      (end?'<span class="blank">—</span>':numeric('k'+i,formatCurve(curveValue(n)),label+' '+curveLabel()+' to next point'))+'</div>';
  }).join('');
  $('#remove').disabled=idx===0||idx===list.length-1;
  $('#add').disabled=list.length>=32;
  const u=list[idx].t;
  $('#probeLabel').textContent=isPitch?'Amp':'Pitch';
  $('#probeValue').textContent=isPitch?fmt(db(along(p.amp,u)),2)+' dB':fmt(along(p.pitch,u),2)+' Hz';
  $('#phase').textContent=fmt(phaseAt(audio,u*p.sweep),1)+'°';
}

const knobs=[
 ['start','Start','Hz',20,12000,1,true],['end','End','Hz',10,500,4,true],
 ['sweep','Sweep','ms',10,500,2,true],['curve','Curve','',-.9999,10000,3,false],
 ['tail','Tail','ms',0,1000,2,false],['decay','Decay','ms',0,800,2,false],
 ['synth','Synth','dB',-96,6,2,false],
 ['noise','Noise','dB',-96,6,2,false],['drive','Drive','',0,1,2,false],
 ['noiseLevel','Volume','dB',-96,6,2,false],['noiseMs','Duration','ms',1,1000,2,true],
 ['noiseHz','Frequency','Hz',10,20000,2,true],['noiseRes','Resonance','',0,1,3,false]
];
function knobSpec(key){
 const spec=knobs.find(k=>k[0]===key);
 if(key==='curve'&&classicSweep())return ['curve','vSweep','',0,1,3,false];
 if(key!=='decay')return spec;
 const dynamic=spec.slice();
 dynamic[4]=toneLength(current());
 return dynamic;
}
const pos=(a,r)=>[51+Math.sin(a*Math.PI/180)*r,51-Math.cos(a*Math.PI/180)*r].map(t=>t.toFixed(3)).join(' ');
function dialScale(){
 let ticks='';
 for(let i=0;i<=20;i++){
   const a=-150+i*15;
   ticks+='<path d="M'+pos(a,i%2?42:40)+'L'+pos(a,47)+'" stroke="'+(i%2?'#756c6288':'#504941bd')+'" stroke-width="'+(i%2?1:1.35)+'"/>';
 }
 return '<svg class="scale" viewBox="0 0 102 102"><path d="M'+pos(-150,43.3)+' A43.3 43.3 0 1 1 '+pos(150,43.3)+'" fill="none" stroke="#bdb6af" stroke-width="6.8"/>'+ticks+
 '<path class="arc" fill="none" stroke="var(--accent)" stroke-width="2.4" stroke-linecap="round"/></svg>';
}
function initRack(){
 knobs.forEach(([key,label,unit,low,high],i)=>{
  const parent=$(i<6?'#quick':i<9?'#mix':i<11?'#noiseGainTime':'#noiseTone');
  parent.insertAdjacentHTML('beforeend','<div class="dial-group"><label>'+label+'</label>'+
   '<div tabindex="0" role="slider" aria-label="'+label+'" aria-valuemin="'+low+'" aria-valuemax="'+high+'" data-knob="'+key+'" title="Drag up or down. Shift for fine adjustment." class="dial">'+
   dialScale()+'<div class="cap"><div class="pointer"></div></div></div><div class="value">'+numeric(key,'',label+' '+unit)+(unit?'<em>'+unit+'</em>':'')+'</div></div>');
 });
}
function dialFraction(k,v){
 const [, , ,lo,hi,,ex]=k, x=clamp(v,lo,hi);
 if(k[0]==='tail')return Math.log1p(x/120)/Math.log1p(hi/120);
 if(k[0]==='curve'&&lo<0)return (Math.log1p(x)-Math.log1p(lo))/(Math.log1p(hi)-Math.log1p(lo));
 return ex?Math.log(x/lo)/Math.log(hi/lo):(x-lo)/(hi-lo);
}
function dialValue(k,fraction){
 const [, , ,lo,hi,,ex]=k;
 if(k[0]==='tail')return Math.min(hi,120*Math.expm1(fraction*Math.log1p(hi/120)));
 if(k[0]==='curve'&&lo<0)return Math.expm1(Math.log1p(lo)*(1-fraction)+Math.log1p(hi)*fraction);
 return ex?lo*(hi/lo)**fraction:lo+(hi-lo)*fraction;
}
function drawRack(){
 const p=current();
 for(const [key] of knobs){
   const k=knobSpec(key),value=read(key), d=$('[data-knob="'+key+'"]');
   const a=-150+300*dialFraction(k,value);
   d.querySelector('.pointer').style.transform='rotate('+a+'deg)';
   d.querySelector('.arc').setAttribute('d','M'+pos(-150,38.2)+' A38.2 38.2 0 '+(a>30?1:0)+' 1 '+pos(a,38.2));
   d.setAttribute('aria-valuemin',String(k[3]));
   d.setAttribute('aria-valuemax',String(k[4]));
   d.setAttribute('aria-valuenow',String(clamp(value,k[3],k[4])));
   if(key==='curve'){
     d.previousElementSibling.textContent=k[1];
     d.setAttribute('aria-label',k[1]);
     d.title=classicSweep()?'Pitch sweep speed from 0 to 1. Shift-click the line to straighten it.':'Bend the selected segment.';
     const field=$('[data-edit="curve"]');
     field.setAttribute('aria-label',k[1]);field.title=d.title;
   }
   if(key==='decay')d.title='Fade out over the end of Sweep + Tail. Enter ms or %. Minimum fade: 300 samples.';
   if(key==='tail')d.title='Hold the end pitch after the sweep.';
   const label=key==='curve'?formatCurve(value):['sweep','tail','decay','start'].includes(key)?briefNumber(value):fmt(value);
   d.setAttribute('aria-valuetext',label+' '+k[2]);
   $('[data-edit="'+key+'"]').textContent=label;
 }
 $('#drop').hidden=!!p.click;
 $('#loaded').hidden=!p.click;
 if(p.click){
   $('#fileName').textContent=p.click.name;
   $('#clickGain').innerHTML='Gain '+numeric('clickDb',fmt(p.clickDb,1)+' dB','Click gain in dB');
   $('#clickTime').innerHTML='Offset '+numeric('offset',fmt(p.offset)+' ms','Click offset in ms');
 }
 $('#peak').textContent=fmt(db(audio.peak),2)+' dBFS';
 $('#peak').style.color=audio.peak>1?'#a42220':'';
 $('#length').textContent=fmt(duration(),1)+' ms';
 drawNoiseControls();
 $$('#os button').forEach((el,i)=>el.setAttribute('aria-pressed',String(p.os===2**i)));
}
