// SPDX-License-Identifier: AGPL-3.0-only
// A preset is one sound. A DAW document holds two of them plus the active slot.
const sampleBytes=new WeakMap();
function encode(data){
  if(sampleBytes.has(data))return sampleBytes.get(data);
  let s='';
  const a=new Uint8Array(data.buffer,data.byteOffset,data.byteLength);
  for(let i=0;i<a.length;i+=8192)s+=String.fromCharCode(...a.subarray(i,i+8192));
  const b=btoa(s);sampleBytes.set(data,b);return b;
}
function decode(b){
  const s=atob(b),a=new Uint8Array(s.length);
  for(let i=0;i<s.length;++i)a[i]=s.charCodeAt(i);
  const data=new Float32Array(a.buffer);sampleBytes.set(data,b);
  return data;
}
function packSound({click,...p}){
  return {...p,click:click?{name:click.name,pcm:encode(click.data)}:null};
}
function revive(p){
  if(p.preset>=0)p.name=presetNames[p.preset];
  if(p.click)p.click={name:p.click.name,data:decode(p.click.pcm)};
  for(const k of ['noise','synth','clickDb'])if(p[k]===null)p[k]=-Infinity;
  for(const list of [p.amp,p.pitch])for(let i=1;i<list.length;i++){
    const n=list[i],a=list[i-1];
    if(n.plane&&a.plane?.time===n.plane.time)n.plane=a.plane;
  }
  return p;
}
function checkPreset(ok){
  if(!ok)throw new Error('Invalid or unsupported preset.');
}
function between(n,min,max){return Number.isFinite(n)&&n>=min&&n<=max}
function checkPoints(list,gainKey,max,legacy=false){
  checkPreset(Array.isArray(list)&&list.length>=2&&list.length<=(legacy?10:32));
  checkPreset(list[0].t===0&&list.at(-1).t===1);
  for(const [i,n] of list.entries()){
    checkPreset(between(n.t,0,1)&&(!i||n.t>list[i-1].t)&&between(n[gainKey],max===20000?1:0,max));
    if(legacy)continue;
    checkPreset(between(n.k,-.99999,100000)&&typeof n.lock==='boolean'&&(!n.lock||i>0&&i<list.length-1));
    if(n.plane)checkPreset(n.plane.pitch===(max===20000)&&between(n.plane.time,0,10));
  }
}
// Preserve rounded control conversions for older presets. Edited K-Man 2 nodes stay double precision.
function legacySound(data,preset=-1){
  checkPreset(data.format==='okick'&&data.version===2&&data.params);
  const defaults=factoryData[3];
  checkPreset(Object.keys(defaults.params).some(k=>Object.hasOwn(data.params,k)));
  const a={...defaults.params,...data.params},amp=data.envelope??defaults.envelope;
  checkPoints(amp,'gain',1,true);
  const number=(key,lo=0,hi=1,stepped=false)=>{
    const x=a[key];checkPreset(between(x,lo,hi)&&(!stepped||Number.isInteger(x)));return x;
  };
  const lin=(key,lo,span)=>f(lo+f(span*f((number(key,lo,lo+span)-lo)/span)));
  const toggle=key=>!!number(key,0,1,true);
  const filter=number('noiseFilter',0,3,true),freq=number('noiseFreq',0,127,true)/127;
  const noise=f(number('noiseVolume')),os=a.oversampling==null?2:number('oversampling',0,3,true);
  const name=preset>=0?presetNames[preset]:String(data.name||'Imported kick').trim().slice(0,80)||'Imported kick';
  const limit=x=>x<=-96?-Infinity:Math.min(6,x);
  return {preset,name,modified:false,
    pitch:[node(0,lin('fStart',20,10000),f(36+f(1080*f(number('vSweep'))))*rate/48000),
           node(1,lin('fEnd',20,70))],
    amp:amp.map(p=>node(p.t,f(p.gain))),sweep:lin('tSweep',25,225),
    tail:number('tEnd',0,1000),decay:f(number('tDecay')),shape:f(number('decType')),
    synth:limit(db(f(number('volume')))),noise:limit(db(4*noise*noise)),
    noiseType:0,noiseFilter:(filter+1)%4,noiseHz:10+9990*freq*freq*freq,
    noiseMs:lin('noiseTime',10,740),noiseRes:f(number('noiseRes')),noiseMain:toggle('noiseMainEnv'),
    noiseFollow:toggle('noiseFollow'),drive:number('distortion'),os:1<<os,
    tracking:false,reference:60,poly:toggle('polyphony'),stop:toggle('midiStop'),
    click:null,clickDb:-12,offset:0};
}
function validateSound(p){
  checkPreset(typeof p.name==='string'&&p.name.length>0&&p.name.length<=512);
  checkPoints(p.pitch,'v',20000);checkPoints(p.amp,'v',4);
  for(const [key,min,max] of [['sweep',1,1000],['tail',0,1000],['decay',0,1],['shape',0,1],
      ['drive',0,1],['noiseHz',10,20000],['noiseRes',0,1],['noiseMs',1,1000],['offset',-100,300],
      ['reference',0,127],['noiseType',0,4],['noiseFilter',0,3]])checkPreset(between(p[key],min,max));
  for(const key of ['reference','noiseType','noiseFilter'])checkPreset(Number.isInteger(p[key]));
  for(const key of ['tracking','noiseFollow','noiseMain','poly','stop'])checkPreset(typeof p[key]==='boolean');
  for(const key of ['clickDb','synth','noise'])checkPreset(p[key]===-Infinity||between(p[key],-96,6));
  checkPreset([1,2,4,8].includes(p.os));
  if(p.click)checkPreset(typeof p.click.name==='string'&&p.click.name.length<=1024&&
    p.click.data.length>0&&p.click.data.length<=88200&&p.click.data.every(x=>between(x,-64,64)));
  return p;
}

// Display positions are independent of stored IDs and original file numbers.
const factoryOrder=[...Object.keys(factoryData).map(Number),0,2];
function presetNumber(id){
  const index=factoryOrder.indexOf(id);
  return index<0?'':String(index+1).padStart(2,'0');
}
const libraryPanel=$('#choices'),libraryList=$('#presetList'),entry=$('#presetEntry');
const demoPresets=new Map();
let userNames=[],userTab=false,replacing=false,requestNumber=0;
async function library(q){
  if(window.kmanHost)return window.kmanHost.library(q);
  // The standalone sketch downloads files and keeps a list for this page session.
  if(q.op==='list')return {names:[...demoPresets.keys()]};
  if(q.op==='save'){
    if(demoPresets.has(q.name)&&!q.replace)return {exists:true};
    const sound={...q.sound,name:q.name,preset:-1,modified:false};
    const doc=JSON.stringify({format:'okick2',version:1,name:q.name,sound});
    const a=document.createElement('a');
    a.href=URL.createObjectURL(new Blob([doc],{type:'application/json'}));
    a.download=q.name+'.okick2';a.click();setTimeout(()=>URL.revokeObjectURL(a.href),2000);
    demoPresets.set(q.name,doc);return {saved:q.name};
  }
  const doc=q.op==='load'?JSON.parse(demoPresets.get(q.name)):q.data;
  checkPreset(doc.format==='okick2'&&doc.version===1);
  return {sound:{...doc.sound,name:doc.name,preset:-1,modified:false}};
}
function drawPreset(p){
  const index=presetNumber(p.preset);
  $('#presetIndex').textContent=index;$('#presetIndex').hidden=!index;
  $('#presetName').textContent=p.name;
  $('#preset').dataset.tip=p.name+' · Browse presets, save this slot or load a preset file.';
  $('#edited').hidden=!p.modified;
  active('#tracking',p.tracking);
  $('#tracking span').textContent=p.tracking?'On':'Off';
  $('#tracking').dataset.tip='Transpose the pitch target with MIDI. The reference key is MIDI '+p.reference+'. Root note sets the base pitch.';
}
function dismissMenu(focus=false){
  requestNumber++;
  libraryPanel.hidden=true;$('#preset').setAttribute('aria-expanded','false');
  if(focus)$('#preset').focus({preventScroll:true});
}
function applyPreset(p){
  validateSound(p);
  remember(snapshot(current()));voices[slot]=p;selected=initialSelection(p.preset);
  dismissMenu(true);draw();
}
function loadPreset(i){applyPreset(patch(i))}
function libraryError(e){message(e instanceof Error&&e.name==='Error'?e.message:'Could not read this preset.')}
function renderList(){
  active('#factoryTab',!userTab);active('#userTab',userTab);
  libraryList.replaceChildren();
  const items=userTab?userNames:factoryOrder;
  if(!items.length){
    const empty=document.createElement('p');empty.className='libraryEmpty';
    empty.textContent='Save a kick here with Save as…';libraryList.append(empty);
  }
  for(const id of items){
    const button=document.createElement('button'),title=document.createElement('span');
    const chosen=userTab?current().preset===-1&&current().name===id:current().preset===id;
    button.setAttribute('aria-pressed',String(chosen));
    if(!userTab){
      button.dataset.preset=id;
      const number=document.createElement('small');number.textContent=presetNumber(id);
      button.append(number);
      title.textContent=presetNames[id];
      button.onclick=()=>loadPreset(id);
    }else{
      button.dataset.userPreset=id;
      title.textContent=id;button.onclick=()=>openUser(id);
    }
    button.append(title);libraryList.append(button);
  }
  libraryList.scrollTop=0;
  if(userTab)libraryList.querySelector('[aria-pressed=true]')?.scrollIntoView({block:'nearest'});
}
async function showLibrary(user=false){
  const serial=++requestNumber;
  libraryPanel.hidden=false;$('#preset').setAttribute('aria-expanded','true');
  $('#libraryPage').hidden=false;$('#presetForm').hidden=true;
  userTab=user;renderList();
  try{
    const reply=await library({op:'list'});
    if(serial!==requestNumber)return;
    userNames=reply.names.sort((a,b)=>a.localeCompare(b,undefined,{numeric:true}));
    if(userTab)renderList();
  }catch(e){if(serial===requestNumber)libraryError(e)}
}
function openSave(){
  requestNumber++;
  libraryPanel.hidden=false;$('#preset').setAttribute('aria-expanded','true');
  $('#libraryPage').hidden=true;$('#presetForm').hidden=false;
  entry.value=current().name.slice(0,80);entry.oninput();
  entry.focus({preventScroll:true});entry.select();
}
entry.oninput=()=>{
  replacing=false;
  $('#writePreset').textContent='Save';
  $('#presetHint').textContent='Slot '+(slot?'B':'A')+(current().click?' including the click sample':'')+' · .okick2';
};
$('#presetForm').onsubmit=async e=>{
  e.preventDefault();
  const name=entry.value.trim().replace(/\.okick2$/i,'').trim();
  const hint=$('#presetHint');
  if(!name||name.endsWith('.')||/[<>:"/\\|?*\x00-\x1f]/.test(name)||/^(con|prn|aux|nul|com\d|lpt\d)(\.|$)/i.test(name)){
    hint.textContent='Choose a valid Windows file name.';entry.focus();return;
  }
  const serial=++requestNumber,chosenSlot=slot;
  const sound=packSound(current());
  $('#writePreset').disabled=true;
  try{
    const result=await library({op:'save',name,sound,replace:replacing});
    if(serial!==requestNumber||chosenSlot!==slot)return;
    if(result.exists){
      replacing=true;hint.textContent='A user preset with this name exists. Replace it?';
      $('#writePreset').textContent='Replace';return;
    }
    if(!userNames.includes(name))userNames.push(name);
    if(JSON.stringify(sound)===JSON.stringify(packSound(current()))){
      Object.assign(current(),{preset:-1,name,modified:false});draw();
    }
    dismissMenu(true);message('Saved '+name);
  }catch(err){hint.textContent=err.message}
  finally{$('#writePreset').disabled=false}
};
async function openUser(name){
  const serial=++requestNumber;
  try{
    const {sound}=await library({op:'load',name});
    if(serial===requestNumber)applyPreset(revive(sound));
  }catch(e){libraryError(e)}
}
async function importPreset(file){
  if(!file)return;
  const serial=++requestNumber;
  try{
    checkPreset(file.size>0&&file.size<=1048576);
    const data=JSON.parse(await file.text());
    const old=data.format==='okick';
    const p=old?legacySound(data):revive((await library({op:'import',data})).sound);
    if(serial!==requestNumber)return;
    applyPreset(p);
    if(old)message(db(4*data.params.noiseVolume**2)>6?'Imported · Noise limited to +6 dB':'Preset imported');
  }catch(e){libraryError(e)}
}
$('#presetFile').onchange=e=>{const file=e.target.files[0];e.target.value='';importPreset(file)};
$('#openPreset').onclick=()=>$('#presetFile').click();
$('#quickSave').onclick=$('#savePreset').onclick=openSave;
$('#closeLibrary').onclick=$('#cancelPreset').onclick=()=>dismissMenu(true);
$('#factoryTab').onclick=()=>showLibrary(false);
$('#userTab').onclick=()=>showLibrary(true);
$('#preset').onclick=()=>libraryPanel.hidden?showLibrary(current().preset===-1):dismissMenu();
function stepPreset(dir){
  const p=current(),index=userNames.indexOf(p.name);
  if(p.preset===-1&&index>=0)return openUser(userNames[(index+dir+userNames.length)%userNames.length]);
  const start=factoryOrder.indexOf(p.preset);
  loadPreset(factoryOrder[(start<0?(dir>0?0:factoryOrder.length-1):start+dir+factoryOrder.length)%factoryOrder.length]);
}
$('#next').onclick=()=>stepPreset(1);$('#previous').onclick=()=>stepPreset(-1);
$('.pick').addEventListener('keydown',e=>{
  if(e.key==='Escape'){e.preventDefault();e.stopPropagation();dismissMenu(true);return}
  if(e.target===entry){e.stopPropagation();return}
  if(e.key==='ArrowDown'||e.key==='ArrowUp'){
    e.stopPropagation();e.preventDefault();
    if(libraryPanel.hidden)showLibrary(current().preset===-1);
    const buttons=[...libraryList.querySelectorAll('button')];
    const i=buttons.indexOf(e.target);
    if(i===-1)(buttons.find(b=>b.ariaPressed==='true')||buttons[0])?.focus();
    else buttons[clamp(i+(e.key==='ArrowUp'?-1:1),0,buttons.length-1)]?.focus();
  }
});
document.addEventListener('focusin',e=>{
  if(!libraryPanel.hidden&&!e.target.closest('.pick,#quickSave'))dismissMenu();
});

// Delay hints until the pointer rests. Hide immediately on an edit or a move.
const hints={
  start:'Starting frequency of the pitch sweep.',
  end:'Base pitch at the end of the sweep. Root note follows this value.',
  sweep:'Time to reach End. Unlocked points move with Sweep.',
  curve:'vSweep controls the two-point sweep. With more points, Curve bends the selected segment.',
  tail:'Extra time at the final pitch after Sweep.',
  decay:'Final fade of the sine. Enter milliseconds or a percentage of Sweep + Tail.',
  shape:'Decay shape. 0 is linear and 1 is exponential. The duration stays fixed.',
  synth:'Level of the sine before Drive. Turn fully down to mute.',
  noise:'Noise level before Drive, shared with the Noise tab.',
  noiseLevel:'Noise level in dB. The lower Noise knob follows this value.',
  noiseMs:'Independent noise decay time. Main Env uses the main fade instead.',
  noiseHz:'Noise filter cutoff or band centre in Hz.',
  noiseRes:'Emphasis around the noise filter frequency.',
  drive:'Soft saturation of Synth, Noise and Click together. Zero bypasses Drive.'
};
const tips={
  pitch:'Edit pitch over time. Shift-drag a segment to bend it.',
  amp:'Edit the sine level and the final decay shape. Shift-click a segment to straighten it.',
  shapeControl:hints.shape+' Shift-drag for fine adjustment.',
  noise:'Choose a noise type, adjust its envelope and set the filter.',
  noiseType:'Change the noise spectrum. Duration, volume and filter stay in place.',
  os:'Oversampling reduces aliasing when Drive is active. Higher factors use more CPU.',
  showwave:'Show or hide the waveform without changing the sound.',
  rootNote:'Set the fundamental by octave and note. This also changes End in Hz.',
  quickSave:'Save this slot with its curves, noise settings and embedded click sample.',
  copy:'Copy the active sound, including the click, to the other A/B slot.',
  undo:'Undo the last change in this slot (Ctrl+Z).',
  redo:'Redo the last change in this slot (Ctrl+Y).'
};
for(const [id,text] of Object.entries(tips))if($('#'+id))$('#'+id).dataset.tip=text;
const bubble=$('#tip');
let tipTimer,tipTarget;
function clearTip(){
  clearTimeout(tipTimer);tipTarget=null;bubble.hidden=true;
}
function hoverTip(e){
  const el=e.target.closest('[data-tip],[data-knob],[data-edit],[data-lock],[title]');
  if(el===tipTarget)return;
  clearTip();
  if(!el||e.buttons||e.pointerType==='touch'||drag||edit||!libraryPanel.hidden)return;
  const text=el.dataset.tip||hints[el.dataset.knob]||
    (el.hasAttribute('data-lock')?'Lock this point to its exact time in ms, or let it follow Sweep.':'')||
    (el.dataset.edit?(hints[el.dataset.edit]||el.title||'Edit this value')+' Click to type. Shift-click for full precision.':'')||
    el.title;
  if(!text)return;
  // Suppress duplicate native hints while preserving the original accessible label.
  if(el.title){
    if(!el.hasAttribute('aria-label')&&!el.textContent.trim())el.setAttribute('aria-label',el.title);
    if(!el.dataset.tip)el.dataset.tip=text;
    el.removeAttribute('title');
  }
  tipTarget=el;
  tipTimer=setTimeout(()=>{
    if(!el.isConnected||!el.matches(':hover')||drag||edit||!libraryPanel.hidden)return;
    bubble.textContent=text;bubble.hidden=false;
    const r=el.getBoundingClientRect(),box=device.getBoundingClientRect();
    const x=(r.left+r.width/2-box.left)/scale-bubble.offsetWidth/2;
    const above=(r.top-box.top)/scale-bubble.offsetHeight-10;
    bubble.style.left=clamp(x,12,device.offsetWidth-bubble.offsetWidth-12)+'px';
    bubble.style.top=(above>10?above:(r.bottom-box.top)/scale+10)+'px';
  },630);
}
device.addEventListener('pointerover',hoverTip);
device.addEventListener('pointerleave',clearTip);
for(const event of ['pointerdown','keydown','wheel','blur'])window.addEventListener(event,clearTip,true);
