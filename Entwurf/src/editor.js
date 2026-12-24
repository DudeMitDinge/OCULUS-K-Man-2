'use strict';
let view='pitch',noiseView=false,logTime=true,showWave=true,slot=0,edit=null,drag=null,audio=null;
const initialSelection=i=>({pitch:i===1?4:0,amp:i===2||i===3?0:2});
let selected=initialSelection(factoryOrder[0]),voices=[patch(),patch()],ctx,playing,notice;
const current=()=>voices[slot],points=()=>current()[view];
const snapshot=p=>({...p,amp:p.amp.map(n=>({...n})),pitch:p.pitch.map(n=>({...n}))});
const histories=[{past:[],future:[]},{past:[],future:[]}];
const historyFor=()=>histories[slot];
const curveIndex=()=>Math.min(selected[view],points().length-2);
function classicSweep(){
  const a=points()[0];
  return view==='pitch'&&points().length===2&&!a.plane&&a.k>=sweepBend(0)&&a.k<=sweepBend(1);
}
const curveLabel=()=>classicSweep()?'vSweep':'Curve';
const curveValue=n=>classicSweep()?sweepSpeed(n.k):n.k;
let scale=1;
function fit(){
  const mobile=innerWidth<740 && innerWidth<innerHeight;
  device.classList.toggle('compact',mobile);
  const w=device.offsetWidth,h=device.offsetHeight;
  scale=mobile?innerWidth/w:Math.min(innerWidth/w,innerHeight/h);
  device.style.transform='scale('+scale+')';
  $('.stage').style.width=w*scale+'px';$('.stage').style.height=h*scale+'px';
  if(audio) drawGraph();
  if(edit)positionInput($('[data-edit="'+edit.key+'"]'));
}
function message(text){
  clearTimeout(notice);
  const box=$('#message');box.textContent=text;box.hidden=false;
  notice=setTimeout(()=>box.hidden=true,2400);
}
function clearMessage(){
  clearTimeout(notice);
  $('#message').hidden=true;
}
function draw(changed=true){
  const p=current();
  if(changed) audio=window.kmanHost?.display(p)??synthesize(p);
  for(const key of ['pitch','amp']) selected[key]=clamp(selected[key],0,p[key].length-1);
  device.dataset.view=noiseView?'noise':view;
  for(const name of ['pitch','amp','noise'])active('#'+name,device.dataset.view===name);
  $('#pointsPanel').hidden=$('.tuning').hidden=noiseView;
  $('#noisePanel').hidden=$('#noiseCaption').hidden=!noiseView;
  active('#log',logTime);active('#linear',!logTime);
  active('#showwave',showWave);
  active('#a',slot===0);active('#b',slot===1);
  $('#undo').disabled=!historyFor().past.length;
  $('#redo').disabled=!historyFor().future.length;
  drawPreset(p);
  drawGraph();if(!noiseView)drawTable();drawRack();drawTuning();
  if(changed)window.kmanHost?.changed();
}
function remember(before){
  const h=historyFor();
  h.past.push(before);if(h.past.length>60)h.past.shift();
  h.future.length=0;
}
function commit(fn){
  const old=snapshot(current());
  if(fn()===false) return;
  remember(old);current().modified=true;draw();
}
function undo(redo=false){
  const {past,future}=historyFor(),from=redo?future:past,to=redo?past:future;
  if(!from.length) return;
  to.push(snapshot(current()));voices[slot]=from.pop();draw();
}
function showSelection(){
  const container=$('#rows'),row=$('#rows .selected');
  if(row.offsetTop<container.offsetTop+container.scrollTop)container.scrollTop=row.offsetTop-container.offsetTop;
  else if(row.offsetTop+row.offsetHeight>container.offsetTop+container.clientHeight+container.scrollTop)
    container.scrollTop=row.offsetTop+row.offsetHeight-container.offsetTop-container.clientHeight;
}
function select(i){selected[view]=i;draw(false);showSelection()}
function read(key){
  const p=current();
  if(key==='noiseLevel')return p.noise;
  if(key==='start')return p.pitch[0].v;
  if(key==='end')return p.pitch.at(-1).v;
  if(key==='decay')return p.decay*toneLength(p);
  if(key==='curve')return curveValue(points()[curveIndex()]);
  if(/^[tvk]\d+$/.test(key)){
    const n=points()[Number(key.slice(1))];
    if(key[0]==='t')return n.t*p.sweep;
    if(key[0]==='v')return view==='pitch'?n.v:db(n.v);
    return curveValue(n);
  }
  return p[key];
}
function sweepTo(ms){
  const p=current(), old=p.sweep;
  if(!(ms>=10&&ms<=500))return 'Sweep range is 10 to 500 ms';
  const sets=[p.amp,p.pitch];
  const times=sets.map(s=>s.map(n=>n.lock?n.t*old/ms:n.t));
  if(times.some(tt=>tt.some((v,i)=>i>0&&v-tt[i-1]<1e-8))) return 'Unlock the point first to shorten the sweep';
  sets.forEach((s,j)=>s.forEach((n,i)=>n.t=times[j][i]));p.sweep=ms;
}
function apply(key,val){
  const p=current(),arr=points();
  if(key==='noiseLevel')key='noise';
  if(['noise','synth','clickDb'].includes(key)&&val===-96)val=-Infinity;
  if(key==='sweep')return sweepTo(val);
  if(key==='decay'){
    const length=toneLength(p);
    if(!(val>=0&&val<=length))return 'Decay range is 0 to '+briefNumber(length)+' ms';
    p.decay=val/length;
    return;
  }
  if(/^t\d+$/.test(key)){
    const i=Number(key.slice(1));
    if(i===arr.length-1)return sweepTo(val);
    const u=val/p.sweep;
    if(!(u>arr[i-1].t+1e-8&&u<arr[i+1].t-1e-8)) return 'Time must lie between the adjacent points';
    arr[i].t=u;return;
  }
  if(key==='start'||key==='end'||/^v\d+$/.test(key)){
    const point=key==='start'?p.pitch[0]:key==='end'?p.pitch.at(-1):arr[Number(key.slice(1))];
    if(view==='amp'&&key[0]==='v'){
      if(val>6||(val< -160&&val!==-Infinity))return 'Enter a gain from −160 to +6 dB, or −inf';
      point.v=gain(val);
    }else{
      if(!(val>=1&&val<=20000))return 'Enter a frequency from 1 to 20000 Hz';
      point.v=val;
    }
    return;
  }
  if(key==='curve'||/^k\d+$/.test(key)){
    if(classicSweep()){
      if(!(val>=0&&val<=1))return 'vSweep range is 0 to 1';
      arr[0].k=sweepBend(val);
      return;
    }
    if(!(val>=-.9999&&val<=10000))return 'Curve range is −0.9999 to 10000';
    const i=key==='curve'?curveIndex():Number(key.slice(1)),n=arr[i];
    if(val===0)n.plane=drawingPlane();
    else if(n.v===arr[i+1].v)n.plane??=drawingPlane();
    n.k=val;
    return;
  }
  const limits={drive:[0,1],shape:[0,1],tail:[0,1000],offset:[-100,300],synth:[-96,6],noise:[-96,6],clickDb:[-96,6],
    noiseMs:[1,1000],noiseHz:[10,20000],noiseRes:[0,1]};
  if(!(val>=limits[key][0]&&val<=limits[key][1])&&!(['synth','noise','clickDb'].includes(key)&&val===-Infinity))return 'Enter a value between '+limits[key].join(' and ');
  p[key]=val;
}
function positionInput(el){
  const field=edit.input,row=el.closest('.row'),r=device.getBoundingClientRect();
  // Keep the entire value in its own row, even when it needs 17 significant digits.
  const needed=field.value.length*9.7+20;
  if(row){
    delete row.dataset.wide;
    if(needed>el.offsetWidth+6)row.dataset.wide=edit.key[0];
  }
  const b=el.getBoundingClientRect(),width=b.width/scale;
  const wide=row?width+5:Math.max(width,Math.min(255,needed),96);
  const center=(b.left+b.right-2*r.left)/scale/2;
  const x=el.closest('.value')?center-wide/2:(b.right-r.left)/scale-wide+3;
  const y=((b.top+b.bottom)/2-r.top)/scale;
  field.style.width=wide+'px';
  field.style.left=clamp(x,6,device.offsetWidth-wide-6)+'px';
  field.style.top=clamp(y-18,2,device.offsetHeight-40)+'px';
}
function openEdit(key,full=false){
  if(edit)finish(true);
  if(/^[tvk]\d+$/.test(key)) select(Number(key.slice(1)));
  const el=$('[data-edit="'+key+'"]');
  if(!el)return;
  if(device.classList.contains('compact'))el.scrollIntoView({block:'nearest'});
  const input=document.createElement('input');
  input.id='number'; input.type='text';input.inputMode='decimal';input.className='edit';input.spellcheck=false;
  input.setAttribute('aria-label',el.getAttribute('aria-label'));
  const original=read(key);
  if((key==='curve'||key==='k0')&&classicSweep()){
    input.value=full?String(original).replace('.',','):formatCurve(original);
  }else{
    input.value=original===-Infinity?'-inf':full?String(original):String(Number(original.toFixed(2)));
  }
  edit={input,key,original,before:snapshot(current()),raw:input.value,error:'',changed:false};
  device.classList.toggle('editingDecay',key==='decay'||key==='shape');
  device.append(input);positionInput(el);
  input.focus({preventScroll:true});input.select();
  input.addEventListener('input',()=>{
    clearMessage();
    let str=input.value.trim().replace(',','.').replace('−','-');
    const percent=key==='decay'&&str.endsWith('%');
    if(key==='decay')str=str.replace(/(ms|%)$/i,'').trim();
    let v=str==='-inf'||str==='-∞'?-Infinity:Number(str);
    if(percent)v=v/100*toneLength(edit.before);
    voices[slot]=snapshot(edit.before);
    const err=str===''||Number.isNaN(v)?'Enter a valid number':v===original?null:apply(key,v);
    edit.error=err||'';
    input.setAttribute('aria-invalid',String(!!err));
    edit.changed=!err&&v!==original;
    if(edit.changed)current().modified=true;
    draw();
    positionInput($('[data-edit="'+key+'"]'));
  });
  input.addEventListener('blur',()=>{if(edit?.input===input)finish(true)});
  input.onkeydown=e=>{
    e.stopPropagation();
    if(e.key==='Escape'){e.preventDefault();finish(false)}
    if(e.key==='Enter'||e.key==='Tab'){
      e.preventDefault();
      if(edit.error){message(edit.error);input.select();return}
      const keys=$$('[data-edit]').filter(el=>el.offsetWidth&&!el.disabled).map(el=>el.dataset.edit);
      finish(true);
      if(e.key==='Tab')openEdit(keys[(keys.indexOf(key)+(e.shiftKey?-1:1)+keys.length)%keys.length]);
      else $('[data-edit="'+key+'"]')?.focus({preventScroll:true});
    }
  };
}
function finish(save){
  if(!edit)return;
  const {input,error,changed,before}=edit;edit=null;
  device.classList.remove('editingDecay');
  input.remove();
  if(!save||error)voices[slot]=before;
  else if(changed)remember(before);
  if(!save)clearMessage();
  if(save&&error)message(error);
  draw();
}
function insertAt(ms){
 const i=split(points(),ms/current().sweep);
 if(i<0){message('Choose a free time inside the sweep');return false}
 selected[view]=i;
 return true;
}
function remove(){
  if(noiseView)return;
  const a=points(),i=selected[view];
  if(i===0||i===a.length-1)return;
  commit(()=>{
    const left=a[i-1];
    if(left.plane&&left.plane===a[i].plane){
      const ratio=portion(left,a[i+1],a[i].t);
      left.k=bendValue(left.plane,bendDepth(left.plane,left.k)/(ratio*ratio));
    }else if(!left.plane&&!a[i].plane){
      left.k=clamp(left.k+(1+left.k)*a[i].k,-.9999,10000);
    }
    a.splice(i,1);selected[view]--;
  });
}
function local(e){
  const r=chart.getBoundingClientRect();
  return {x:(e.clientX-r.left)*925/r.width,y:(e.clientY-r.top)*424/r.height};
}
const drawingPlane=()=>({pitch:view==='pitch',time:logTime?10/current().sweep:0});
function bendAt(d,dy){
  const list=points(),a=list[d.key],b=list[d.key+1];
  const target=iv(d.y0+dy*424/chart.clientHeight);
  if(a.plane||a.v===b.v){
    a.plane??=drawingPlane();
    const x=portion(a,b,d.u);
    const left=heightOf(a.plane,a.v),right=heightOf(a.plane,b.v);
    const h=(heightOf(a.plane,target)-left-(right-left)*x)/(4*x*(1-x));
    a.k=bendValue(a.plane,h);
  }else{
    // Invert the original KICK3 interpolation at the grabbed time. This
    // preserves the imported shape, even on the first subpixel movement.
    const x=portion(a,b,d.u),v=clamp((target-b.v)/(a.v-b.v),1e-10,1-1e-10);
    a.k=clamp(((1-x)/v-1)/x,-.9999,10000);
  }
}
function begin(e,kind,key){
  if(e.button!==0)return;
  e.preventDefault();
  if(edit)finish(true);
  if(document.activeElement instanceof HTMLButtonElement)document.activeElement.blur();
  if(kind==='node'||kind==='bend')select(key);
  drag={kind,key,id:e.pointerId,x:e.clientX,y:e.clientY,before:snapshot(current()),changed:false};
  if(kind==='noise')drag.length=noiseDuration(current());
  if(kind==='shape'){
    const r=shapeSlider.getBoundingClientRect(),at=(e.clientX-r.left)/r.width;
    drag.width=r.width;
    drag.initial=drag.before.shape;
    if(!e.shiftKey&&Math.abs(at-drag.initial)*r.width>10*scale){
      drag.initial=clamp(at,0,1);
      drag.changed=true;current().shape=drag.initial;current().modified=true;draw();
    }
  }
  if(kind==='bend'){
    const a=points()[key],b=points()[key+1];
    const pad=(b.t-a.t)*.015;
    drag.u=clamp(it(local(e).x)/current().sweep,a.t+pad,b.t-pad);
    drag.y0=sy(along(points(),drag.u));
    device.classList.add('bending');
    drawGraph();
  }
  if(kind==='dial'){
    const k=knobSpec(key);
    drag.initial=dialFraction(k,read(key));drag.spec=k;
    $('[data-knob="'+key+'"]').classList.add('dragging');
  }
  device.setPointerCapture(e.pointerId);
}
function dragMove(e){
  if(!drag||drag.id!==e.pointerId)return;
  const d=drag, factor=e.shiftKey?.1:1, dx=(e.clientX-d.x)/scale,dy=(e.clientY-d.y)/scale;
  if(!d.changed&&Math.abs(dx)+Math.abs(dy)<(d.kind==='bend'?3:1.5))return;
  voices[slot]=snapshot(d.before);
  const p=current(),list=points();
  if(d.kind==='shape'){
    p.shape=clamp(d.initial+(e.clientX-d.x)/d.width*factor,0,1);
  }else if(d.kind==='noise'){
    const r=chart.getBoundingClientRect();
    if(d.key==='noiseLevel')apply(d.key,clamp(Math.max(-96,d.before.noise)-dy*scale*424/r.height*102/YH*factor,-96,6));
    else {
      const t=d.before.noiseMs;
      const u=dx*scale*925/r.width/XW*factor;
      apply(d.key,clamp(logTime?(t+10)*Math.exp(u*Math.log1p(d.length/10))-10:t+u*d.length,1,1000));
    }
  }else if(d.kind==='bend'){
    if(dy!==0)bendAt(d,dy);
  }else if(d.kind==='node'){
    const i=d.key, n=list[i], size=chart.getBoundingClientRect();
    const x0=sx(n.t*p.sweep),y0=sy(n.v);
    const x=x0+dx*scale*925/size.width*factor,y=y0+dy*scale*424/size.height*factor;
    if(dx!==0&&i>0&&i<list.length-1&&!n.lock)n.t=clamp(it(x)/p.sweep,list[i-1].t+1e-6,list[i+1].t-1e-6);
    if(dy!==0)n.v=clamp(iv(y),view==='amp'?0:1,view==='amp'?gain(6):20000);
  }else{
    const v=dialValue(d.spec,clamp(d.initial+(dx*.5-dy)/174*factor,0,1));
    const err=apply(d.key,v);
    if(err){voices[slot]=d.last||snapshot(d.before);message(err);return}
  }
  d.changed=true;p.modified=true;d.last=p;draw();
}
function endDrag(e,cancel=false){
 if(!drag||e.pointerId!==drag.id)return;
 if(cancel)voices[slot]=drag.before;
 else if(drag.kind==='bend'&&!drag.changed){
   const a=points()[drag.key],plane=drawingPlane();
   if(a.k!==0||a.plane?.time!==plane.time||a.plane?.pitch!==plane.pitch){
     remember(drag.before);a.k=0;a.plane=plane;current().modified=true;
   }
 }
 else if(drag.changed)remember(drag.before);
 $('.dial.dragging')?.classList.remove('dragging');
 device.classList.remove('bending');
 drag=null;draw();
}
device.addEventListener('pointermove',dragMove);
device.addEventListener('pointerup',e=>endDrag(e));
device.addEventListener('pointercancel',e=>endDrag(e,true));
device.addEventListener('lostpointercapture',e=>endDrag(e,true));
document.addEventListener('keydown',e=>{
 if(e.key==='Shift')device.classList.add('shift');
 if(e.key==='Escape'&&drag)endDrag({pointerId:drag.id},true);
});
document.addEventListener('keyup',e=>{if(e.key==='Shift')device.classList.remove('shift')});
window.addEventListener('blur',()=>{
 device.classList.remove('shift');
 if(drag)endDrag({pointerId:drag.id},true);
});
$('#rows').addEventListener('scroll',()=>{
 if(!edit)return;
 const el=$('[data-edit="'+edit.key+'"]');
 if(!el?.closest('.row'))return;
 const b=el.getBoundingClientRect(),r=$('#rows').getBoundingClientRect();
 if(b.bottom>r.bottom||b.top<r.top)finish(true);else positionInput(el);
});
chart.onpointerdown=e=>{
 if(noiseView){
   const key=e.target.closest('[data-noise]')?.dataset.noise;
   if(key)begin(e,'noise',key);
   return;
 }
 const el=e.target.closest('[data-point]');
 const segment=e.target.closest('[data-segment]');
 if(el)begin(e,'node',Number(el.dataset.point));
 else if(e.shiftKey&&segment)begin(e,'bend',Number(segment.dataset.segment));
};
chart.ondblclick=e=>{
 if(noiseView)return;
 if(e.shiftKey||e.target.closest('[data-point]'))return;
 const t=it(local(e).x);
 commit(()=>insertAt(t));showSelection();
};
chart.oncontextmenu=e=>{
 e.preventDefault();const el=e.target.closest('[data-point]');
 if(el){select(Number(el.dataset.point));remove()}
};
device.addEventListener('pointerdown',e=>{
 if(!e.target.closest('.pick,#quickSave'))dismissMenu();
 if(edit&&e.target!==edit.input){
   const key=e.target.closest('[data-edit]')?.dataset.edit??e.target.closest('[data-field]')?.dataset.field;
   const locked=e.target.closest('[data-lock]')?.dataset.lock;
   const row=e.target.closest('[data-row]')?.dataset.row;
   finish(true);
   if(key){e.preventDefault();openEdit(key,e.shiftKey)}
   else if(locked!=null)toggleLock(Number(locked));
   else if(row!=null)select(Number(row));
 }
});
function toggleLock(i){
  commit(()=>{points()[i].lock=!points()[i].lock;selected[view]=i});
}
device.addEventListener('click',e=>{
 const field=e.target.closest('[data-edit],[data-field]'),lock=e.target.closest('[data-lock]'),line=e.target.closest('[data-row]');
 if(field)openEdit(field.dataset.edit??field.dataset.field,e.shiftKey);
 else if(lock)toggleLock(Number(lock.dataset.lock));
 else if(line)select(Number(line.dataset.row));
});
$('#add').onclick=()=>{
 const a=points(),i=curveIndex();
 const m=current().sweep*(a[i].t+a[i+1].t)*.5;
 const old=a.length;
 commit(()=>insertAt(m));if(a.length>old)openEdit('t'+selected[view]);
};
$('#remove').onclick=remove;
const shapeSlider=$('#shapeSlider');
shapeSlider.onpointerdown=e=>begin(e,'shape','shape');
shapeSlider.onkeydown=e=>{
  const step=e.shiftKey?.001:.01,v=current().shape;
  const target={ArrowLeft:v-step,ArrowDown:v-step,ArrowRight:v+step,ArrowUp:v+step,Home:0,End:1}[e.key];
  if(target===undefined)return;
  e.preventDefault();
  const next=clamp(target,0,1);
  if(next!==v)commit(()=>apply('shape',next));
};
$('#showwave').onclick=()=>{showWave=!showWave;draw(false)};
for(const name of ['amp','pitch','noise']) $('#'+name).onclick=()=>{
 const previous=noiseView;
 noiseView=name==='noise';
 if(!noiseView)view=name;
 if(noiseView!==previous)window.kmanHost?.noiseView(noiseView);
 draw(false);
 if(!noiseView)showSelection();
};
for(const name of ['log','linear']) $('#'+name).onclick=()=>{logTime=name==='log';draw(false)};
$('#undo').onclick=()=>undo();$('#redo').onclick=()=>undo(true);
$('#a').onclick=()=>{slot=0;draw()};$('#b').onclick=()=>{slot=1;draw()};
$('#copy').onclick=()=>{
 const other=1-slot;
 histories[other].past.push(snapshot(voices[other]));histories[other].future.length=0;
 voices[other]=snapshot(current());message('Copied to '+(slot?'A':'B'));
 window.kmanHost?.changed();
};
$('#tracking').onclick=()=>commit(()=>{current().tracking=!current().tracking});
$('#os').onclick=e=>{
 const btn=e.target.closest('button');
 if(btn)commit(()=>current().os=2**$$('#os button').indexOf(btn));
};
$('#help').onclick=()=>$('#guide').showModal();$('#dismiss').onclick=()=>$('#guide').close();
$('#expand').onclick=async()=>{
 try{if(document.fullscreenElement)await document.exitFullscreen();else await document.documentElement.requestFullscreen()}
 catch{message('Use the browser full screen command')}
};
function context(){return ctx??=(window.kmanHost?new OfflineAudioContext(1,1,rate):new AudioContext({sampleRate:rate}))}
async function play(){
 if(window.kmanHost)return window.kmanHost.preview();
 try{
  const c=context();await c.resume();
  if(playing){playing.onended=null;playing.stop()}
  const data=audio.wav;
  const buf=c.createBuffer(1,data.length,rate);buf.copyToChannel(data,0);
  playing=c.createBufferSource();playing.buffer=buf;
  playing.connect(c.destination);playing.start();
  $('#listen').classList.add('sounding');
  playing.onended=()=>{$('#listen').classList.remove('sounding');playing=null};
 }catch{message('Audio unavailable. Use WAV to hear the kick.')}
}
$('#listen').onclick=play;
$('#export').onclick=()=>downloadWav(audio.wav);
const sample=$('.sample');
$('#drop').onclick=$('#fileName').onclick=()=>$('#import').click();
$('#unload').onclick=()=>commit(()=>current().click=null);
async function loadClick(file){
  if(!file)return;
  try{
    if(file.size>25000000)throw Error();
    const buf=await context().decodeAudioData(await file.arrayBuffer());
    if(buf.duration>2){message('Choose a click up to 2 seconds long');return}
    const data=new Float32Array(buf.length);
    for(let i=0;i<buf.numberOfChannels;i++){
      const channel=buf.getChannelData(i);
      for(let j=0;j<data.length;j++)data[j]+=channel[j]/buf.numberOfChannels;
    }
    commit(()=>current().click={name:file.name,data});
  }catch{message('Choose a short WAV or audio file')}
}
$('#import').onchange=e=>{loadClick(e.target.files[0]);e.target.value=''};
sample.ondragover=e=>{e.preventDefault();sample.classList.add('dragover')};
sample.ondragleave=()=>sample.classList.remove('dragover');
sample.ondrop=e=>{e.preventDefault();sample.classList.remove('dragover');loadClick(e.dataTransfer.files[0])};
document.addEventListener('keydown',e=>{
 if(edit||drag||$('#guide').open||!$('#choices').hidden)return;
 if(e.code==='Space'){e.preventDefault();if(!e.repeat)play()}
 else if(e.key==='Delete'||e.key==='Backspace'){e.preventDefault();remove()}
 else if(e.key==='Escape')dismissMenu();
 else if((e.metaKey||e.ctrlKey)&&['y','z'].includes(e.key.toLowerCase())){e.preventDefault();undo(e.shiftKey||e.key.toLowerCase()==='y')}
});
initRack();
for(const el of $$('.dial')){
 const key=el.dataset.knob;
  el.onpointerdown=e=>{if(!el.closest('[inert]'))begin(e,'dial',key)};
 el.onkeydown=e=>{
  if(!['ArrowUp','ArrowDown','ArrowLeft','ArrowRight'].includes(e.key))return;
  e.preventDefault();const delta=['ArrowLeft','ArrowDown'].includes(e.key)?-1:1;
  const spec=knobSpec(key);
  const v=clamp(Math.max(spec[3],read(key))+delta*(e.shiftKey?.1:1)*10**(1-spec[5]),spec[3],spec[4]);
  commit(()=>!apply(key,v));
 };
}
window.addEventListener('resize',fit);
fit();draw();
document.fonts.ready.then(fit);
