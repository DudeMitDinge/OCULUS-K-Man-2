// The browser preview uses the same gain table as the plug-in. The VST3
// sends its own pre-drive layer from the C++ voice for the Noise display.
const noiseGains=[@NOISE_GAINS@];
const noiseDesign=@NOISE_DESIGN@;
function noiseSource(type){
  if(!type){
    let a=-75946208,b=-75946196;
    return ()=>{
      const r=.8*(a/2147483648)+.2*(b/2147483648);
      a=Math.imul(a,3); b=Math.imul(b,3);
      return r;
    };
  }
  let s=noiseDesign[0];
  const [count,gain,stages]=noiseDesign[1][type-1];
  const history=stages.map(stage=>stage[2]);
  return ()=>{
    s^=s<<13;s^=s>>>17;s^=s<<5;
    let x=s/2147483648;
    for(let i=0;i<count;++i){
      const y=x+history[i];
      history[i]=stages[i][0]*y-stages[i][1]*x;
      x=y;
    }
    return x*gain;
  };
}
function noiseProcessor(p){
  if(!p.noiseFilter)return x=>x;
  const hz=p.noiseHz,r=p.noiseRes,band=p.noiseFilter===3,low=p.noiseFilter===1;
  const w=2*Math.PI/rate*hz,c=Math.cos(w);
  const q=band?.2+16*r*r:Math.min((1+16*r)/Math.SQRT2,1+8*r);
  const alpha=Math.sin(w)/(2*q),a=1+alpha;
  const i=clamp(Math.floor(127*Math.cbrt((hz-10)/9990)),0,126);
  const freq=j=>10+9990*(j/127)**3;
  const t=clamp(Math.log(hz/freq(i))/Math.log(freq(i+1)/freq(i)),0,1);
  function gainAt(k){
    const l=noiseGains[i][k],h=noiseGains[i+1][k];
    return Math.exp(Math.log(l)+t*(Math.log(h)-Math.log(l)));
  }
  const b0=band?alpha*(gainAt(1)+q*gainAt(2))/a:
    (low?1-c:1+c)*.5*(low?gainAt(0)/(1+1.6*r):1)/a;
  const b1=band?0:low?2*b0:-2*b0,b2=band?-b0:b0,a1=-2*c/a,a2=(1-alpha)/a;
  let x1=0,x2=0,y1=0,y2=0;
  return x=>{
    const v=b0*x+b1*x1+b2*x2-a1*y1-a2*y2;
    x2=x1;x1=x;y2=y1;y1=v;return v;
  };
}

function noiseChange(key,value){
  if(current()[key]!==value)commit(()=>{current()[key]=value});
}
const noiseNames=['Classic','White','Pink','Brown','Blue'];
const typeButton=$('#noiseType'),typeList=$('#noiseChoices');
const spectra=[[15,12,8,12,6],[12,12,12,12,12],[15,13,11,9,7],[17,13,9,5,2],[7,9,11,13,15]];
const typeOptions=noiseNames.map((name,i)=>{
  const option=document.createElement('button');
  option.setAttribute('role','option');option.dataset.noiseType=i;option.tabIndex=-1;
  const bars=spectra[i].map((h,j)=>'<rect x="'+(1+j*5)+'" y="'+(18-h)+'" width="3" height="'+h+'" rx="1"/>').join('');
  option.innerHTML='<svg aria-hidden="true" viewBox="0 0 24 18" fill="currentColor">'+bars+'</svg>'+name;
  option.onclick=()=>{closeTypes(true);noiseChange('noiseType',i)};
  typeList.appendChild(option);
  return option;
});
function closeTypes(restoreFocus=false){
  typeList.hidden=true;typeButton.setAttribute('aria-expanded','false');
  if(restoreFocus)typeButton.focus({preventScroll:true});
}
function openTypes(){
  typeList.hidden=false;typeButton.setAttribute('aria-expanded','true');
  typeOptions[current().noiseType].focus({preventScroll:true});
}
typeButton.onclick=()=>typeList.hidden?openTypes():closeTypes();
$('#noisePicker').onkeydown=e=>{
  // Keep the editor's Space preview and undo shortcuts after making a choice.
  if(e.key==='Tab'||(typeList.hidden&&!['ArrowDown','ArrowUp','Home','End'].includes(e.key)))return;
  e.stopPropagation();
  if(e.key==='Escape'){e.preventDefault();closeTypes(true);return}
  if(!['ArrowDown','ArrowUp','Home','End'].includes(e.key))return;
  e.preventDefault();
  if(typeList.hidden)return openTypes();
  const last=typeOptions.length-1,delta=e.key==='ArrowDown'?1:-1;
  const index=e.key==='Home'?0:e.key==='End'?last:clamp(typeOptions.indexOf(e.target)+delta,0,last);
  typeOptions[index].focus({preventScroll:true});
};
document.addEventListener('pointerdown',e=>{if(!typeList.hidden&&!e.target.closest('#noisePicker'))closeTypes()});
$('#noisePicker').addEventListener('focusout',e=>{if(!e.currentTarget.contains(e.relatedTarget))closeTypes()});
window.addEventListener('blur',()=>closeTypes());
$('#noiseFree').onclick=()=>noiseChange('noiseMain',false);
$('#noiseMain').onclick=()=>noiseChange('noiseMain',true);
$('#noiseFollow').onclick=()=>noiseChange('noiseFollow',!current().noiseFollow);
$$('#noiseFilters button').forEach((el,i)=>el.onclick=()=>noiseChange('noiseFilter',i));

function drawNoiseControls(){
  const p=current(),bypass=p.noiseFilter===0;
  typeButton.textContent=noiseNames[p.noiseType];
  typeButton.setAttribute('aria-label','Noise type, '+noiseNames[p.noiseType]);
  typeOptions.forEach((option,i)=>option.setAttribute('aria-selected',String(i===p.noiseType)));
  active('#noiseFree',!p.noiseMain);active('#noiseMain',p.noiseMain);
  active('#noiseFollow',p.noiseFollow);
  $('#noiseFollow').disabled=bypass;
  $('#followHz').textContent=!bypass&&p.noiseFollow?
    briefNumber(clamp(p.noiseHz*2**((audio.noteDelta||0)/12),10,20000))+' Hz':'';
  $$('#noiseFilters button').forEach((el,i)=>el.setAttribute('aria-pressed',String(i===p.noiseFilter)));
  for(const key of ['noiseMs','noiseHz','noiseRes']){
    const disabled=key==='noiseMs'?p.noiseMain:bypass;
    const knob=$('[data-knob="'+key+'"]');
    knob.closest('.dial-group').inert=disabled;
    knob.setAttribute('aria-disabled',String(disabled));
    $('[data-edit="'+key+'"]').disabled=disabled;
  }
}
function noiseDuration(p){
  return Math.max(toneLength(p),p.noiseMain?0:p.noiseMs*1.1);
}
function drawNoiseGraph(){
  const p=current(),main=p.noiseMain,total=toneLength(p),len=noiseDuration(p);
  const x=t=>X0+XW*(logTime?Math.log1p(t/10)/Math.log1p(len/10):t/len);
  const y=level=>Y0+YH*(6-clamp(level,-96,6))/102;
  const mid=(Y0+Y1)/2;
  const line=(a,b,c,d,stroke,dash='')=>'<path d="M'+a+' '+b+'L'+c+' '+d+'" stroke="'+stroke+'" stroke-dasharray="'+dash+'"/>';
  const label=(a,b,s,align='middle')=>'<text x="'+a+'" y="'+b+'" text-anchor="'+align+'">'+s+'</text>';
  let grid=label(X0-14,16,'dB','end')+label(X1+10,Y1+25,'ms','end');
  for(const t of ticks(len,x)){
    grid+=line(x(t),Y0,x(t),Y1,'#67443127')+label(x(t),Y1+25,t);
  }
  for(const db of [0,-12,-24,-36,-48,-60,-72,-84,-96]){
    grid+=line(X0,y(db),X1,y(db),'#67443127')+label(X0-14,y(db)+5,fmt(db,0),'end');
  }
  const samples=audio.noiseWave;
  let wave='';
  if(showWave&&samples?.length){
    const sampleRate=audio.scopeRate||rate;
    const limit=Math.min(samples.length,Math.floor(sampleRate*len/1000));
    // Keep positive and negative peaks when several samples share one pixel.
    const bins=Array.from({length:Math.ceil(XW)+1},()=>[0,0]);
    let peak=.0001;
    for(let i=0;i<limit;++i){
      const v=samples[i],j=Math.round(x(i/sampleRate*1000)-X0);
      if(v<bins[j][0])bins[j][0]=v;
      if(v>bins[j][1])bins[j][1]=v;
      peak=Math.max(peak,Math.abs(v));
    }
    const mag=YH*.39/peak;
    let d='';
    bins.forEach(([a,b],i)=>{if(a!==b)d+='M'+(X0+i)+' '+(mid-b*mag).toFixed(2)+'V'+(mid-a*mag).toFixed(2)});
    wave='<path d="'+d+'" stroke="#51486e98" stroke-width="1.25"/>'+line(X0,mid,X1,mid,'#51486e60');
  }
  const fade=audio.fadeMs,begin=Math.max(0,total-fade);
  const level=t=>{
    if(!main)return p.noise-db(Math.E)*6.2975*t*44.1/(p.noiseMs*48);
    const u=clamp((t-begin)/fade,0,1);
    return p.noise+db(fadeGain(p.shape,u));
  };
  let path='M'+X0+' '+y(p.noise);
  for(let i=1;i<=XW;++i){
    const t=logTime?10*Math.expm1(i/XW*Math.log1p(len/10)):i*len/XW;
    path+='L'+(X0+i)+' '+y(level(t)).toFixed(2);
  }
  const time=main?begin:p.noiseMs,tx=x(time),ty=y(level(time));
  const handle=(a,b,key)=>'<g data-noise="'+key+'"><circle cx="'+a+'" cy="'+b+'" r="17" fill="transparent"/>'+
    '<circle cx="'+a+'" cy="'+b+'" r="9" stroke="#fff9ef" stroke-width="3" fill="var(--trace)"/>'+
    '<circle cx="'+a+'" cy="'+b+'" r="3" fill="white"/></g>';
  const marker=main?line(tx,Y0,tx,Y1,'var(--trace)','5 4'):
    '<g data-noise="noiseMs">'+line(tx,Y0,tx,Y1,'var(--trace)','5 4')+
    '<path d="M'+tx+' '+Y0+'V'+Y1+'" stroke="transparent" stroke-width="20"/></g>'+handle(tx,ty,'noiseMs');
  chart.setAttribute('aria-label','Noise volume envelope and filtered noise waveform');
  chart.innerHTML='<defs><linearGradient id="noiseFill" x1="0" y1="0" x2="0" y2="1"><stop stop-color="#8469bb" stop-opacity=".25"/><stop offset="1" stop-color="#8469bb" stop-opacity=".02"/></linearGradient></defs>'+
    grid+wave+'<path d="'+path+'V'+Y1+'H'+X0+'Z" fill="url(#noiseFill)"/>'+
    '<path d="'+path+'" stroke="#fff9ef" stroke-width="6" fill="none"/>'+
    '<path d="'+path+'" stroke="var(--trace)" stroke-width="3.3" fill="none"/>'+
    marker+handle(X0,y(p.noise),'noiseLevel');
  const flag=$('#flag');
  flag.className='flag';
  flag.innerHTML=main?'<span>Main Env</span><button data-field="decay">'+briefNumber(fade)+' ms</button>':
    '<span>Duration</span><button data-field="noiseMs">'+fmt(p.noiseMs)+' ms</button>';
  const margin=(flag.offsetWidth/2+6)*925/chart.clientWidth;
  const center=clamp(tx,margin,925-margin);
  flag.classList.toggle('below',ty<Y0+70);
  flag.style.left=(100*center/925)+'%';flag.style.top=(100*ty/424)+'%';
  flag.style.setProperty('--tail','calc(50% + '+(tx-center)*chart.clientWidth/925+'px)');
}
