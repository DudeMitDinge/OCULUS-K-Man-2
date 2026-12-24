// SPDX-License-Identifier: AGPL-3.0-only
// Only included in the embedded VST3 resource. A full edit also ends a gesture.
(()=>{
  const channel=window.chrome.webview;
  const send=msg=>channel.postMessage(msg);
  const pending=[];
  function serialize(){
    return JSON.stringify({slot,voices:voices.map(packSound)});
  }
  let loading=true,live=false,last='',timer=0,flash=0,refresh=false;
  let playedEnd;
  // Keep the last actual host waveform while editing. Only the phase ruler
  // and fade marker need synchronous updates as a point moves.
  function display(p){
    const n=p.sweep*rate/1000,total=toneLength(p)*rate/1000,end=Math.floor(total);
    const fade=clamp(Math.trunc(total*p.decay),Math.min(300,end),end);
    const pitch=p.pitch.slice();
    if(playedEnd!=null)pitch[pitch.length-1]={...pitch.at(-1),v:playedEnd};
    const phase=new Float32Array(Math.ceil(n)+1);
    for(let i=0;i<n;++i)phase[i+1]=phase[i]+f(along(pitch,i/n)/rate);
    return {...audio,phase,fadeMs:fade*1000/rate};
  }
  function flush(){
    timer=0;
    const active=!!(edit||drag),data=serialize();
    if(data!==last||(!active&&live)){
      send((active?'live':'edit')+data);
      last=data;live=active;
    }
    if(!active&&refresh){refresh=false;send('ready')}
  }
  window.kmanHost={
    display,
    library:q=>new Promise((resolve,reject)=>{
      const request='lib:'+JSON.stringify(q);
      if(request.length>1048576){reject(new Error('Preset is too large.'));return}
      pending.push({resolve,reject});
      send(request);
    }),
    noiseView:on=>send(on?'noise':'mix'),
    changed(){
      if(loading)return;
      if(edit||drag){if(!timer)timer=setTimeout(flush,30)}
      else{clearTimeout(timer);flush()}
    },
    preview(){
      send('play');
      clearTimeout(flash);$('#listen').classList.add('sounding');
      flash=setTimeout(()=>$('#listen').classList.remove('sounding'),Math.max(140,duration()));
    }
  };
  channel.addEventListener('message',({data:d})=>{
    if(d.library){
      const task=pending.shift();
      if(d.library.error)task?.reject(new Error(d.library.error));
      else task?.resolve(d.library);
      return;
    }
    if(d.error){message(d.error);return}
    if(d.bank){
      if(edit||drag){refresh=true;return}
      const first=loading;
      loading=true;
      slot=d.bank.slot;voices=d.bank.voices.map(revive);
      if(first)selected=initialSelection(current().preset);
      last=serialize();draw();loading=false;
      device.dataset.connected='true';
    }
    if(!d.wave||loading)return;
    playedEnd=d.playedEnd;
    audio=display(current());
    audio.wav=decode(d.wave);audio.peak=d.peak;audio.scopeRate=d.rate/d.stride;
    audio.noiseWave=d.noiseWave?decode(d.noiseWave):null;
    audio.noteDelta=d.noteDelta??0;audio.shape=d.shape??0;
    audio.length=d.frames*rate/d.rate;
    $('.footdata div:last-child strong').textContent=String(d.rate/1000);
    draw(false);
  });
  const button=$('#export');
  button.title='Drag the kick to your DAW or click to save a Float32 WAV';
  let origin=null,suppress=false;
  button.onpointerdown=e=>{
    if(e.button!==0)return;
    origin=e;suppress=false;button.setPointerCapture(e.pointerId);
  };
  button.onpointermove=e=>{
    if(origin&&(e.buttons&1)&&Math.hypot(e.clientX-origin.clientX,e.clientY-origin.clientY)>=4){
      suppress=true;origin=null;button.releasePointerCapture(e.pointerId);send('drag');
    }
  };
  button.onpointerup=button.onpointercancel=()=>{origin=null};
  button.onclick=e=>{if(!suppress||!e.detail)send('save');suppress=false};
  $('#expand').title='Switch editor size';
  $('#expand').onclick=()=>send('resize');
  document.addEventListener('dragover',e=>e.preventDefault());
  document.addEventListener('drop',e=>e.preventDefault());
  send('ready');
})();
