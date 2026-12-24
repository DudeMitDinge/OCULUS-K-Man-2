// Middle C is displayed as C3. This tunes the fixed
// audio endpoint and never changes the reference key for MIDI keytracking.
const noteNames = ['C','C#','D','D#','E','F','F#','G','G#','A','A#','B'];
const notePitch = m => 440 * 2 ** ((m-69)/12);
const octaveOf = m => Math.floor(m/12)-2;
const classOf = m => (m%12+12)%12;
const noteLabel = m => fmt(octaveOf(m),0)+' '+noteNames[classOf(m)];
const validNote = m => Number.isInteger(m)&&notePitch(m)>=1&&notePitch(m)<=20000;
const picker=$('#notePicker'), rootButton=$('#rootNote'), noteInput=$('#noteEntry');
let menuOctave=0,candidate=null;

function drawTuning(){
  const hz=read('end'),m=69+12*Math.log2(hz/440),nearest=Math.round(m);
  const cents=Math.round(100*(m-nearest));
  $('#rootValue').textContent=noteLabel(nearest);
  $('#detune').hidden=cents===0;
  $('#detune').textContent=cents?(cents>0?'+':'')+fmt(cents,0)+' ct':'';
  rootButton.title='Tune End · '+fmt(hz)+' Hz';
}

function typedNote(s){
  const text=s.trim().replace(/\s/g,'').replace('−','-').replace('♯','#').replace('♭','b');
  const first=text.match(/^(-?\d+)([a-gA-G][#b]?)$/);
  const last=text.match(/^([a-gA-G][#b]?)(-?\d+)?$/);
  if(!first&&!last)return null;
  const name=first?first[2]:last[1],oct=Number(first?first[1]:last[2]??menuOctave);
  const m=12*(oct+2)+noteNames.indexOf(name[0].toUpperCase())+(name[1]==='#'?1:name[1]==='b'?-1:0);
  return validNote(m)?m:null;
}

function renderNotes(){
  const ok=validNote(candidate);
  noteInput.setAttribute('aria-invalid',String(!ok));
  $('#noteHz').textContent=ok?fmt(notePitch(candidate))+' Hz':'—';
  const base=clamp(menuOctave,-3,7);
  const start=menuOctave>=-2&&menuOctave<=2?-2:base-2;
  $('#octaves').innerHTML=Array.from({length:5},(_,i)=>{
    const oct=start+i;
    return '<button data-octave="'+oct+'" aria-label="Octave '+oct+'" aria-pressed="'+(menuOctave===oct)+'">'+fmt(oct,0)+'</button>';
  }).join('');
  $('#noteKeys').innerHTML=noteNames.map((name,i)=>{
    const m=12*(menuOctave+2)+i, hz=fmt(notePitch(m));
    return '<button data-note="'+m+'" aria-pressed="'+(m===candidate)+'" '+(validNote(m)?'':'disabled')+
      ' title="'+noteLabel(m)+' · '+hz+' Hz">'+name+'<small>'+hz+' Hz</small></button>';
  }).join('');
}

function closeTuning(focus=false){
  picker.hidden=true;
  rootButton.setAttribute('aria-expanded','false');
  if(focus)rootButton.focus({preventScroll:true});
}

function tuneTo(m){
  if(!validNote(m)){noteInput.select();return}
  closeTuning(true);
  // Reselecting a perfectly tuned imported Float32 note must preserve its bits.
  if(Math.fround(notePitch(m))===Math.fround(read('end')))return;
  commit(()=>!apply('end',notePitch(m)));
}

rootButton.onclick=()=>{
  if(!picker.hidden)return closeTuning(true);
  candidate=Math.round(69+12*Math.log2(read('end')/440));
  menuOctave=octaveOf(candidate);
  noteInput.value=noteLabel(candidate);
  renderNotes();
  rootButton.setAttribute('aria-expanded','true');
  picker.hidden=false;
  if(!device.classList.contains('compact')){noteInput.focus({preventScroll:true});noteInput.select()}
};
$('#closeNotes').onclick=()=>closeTuning(true);
$('#octaves').onclick=e=>{
  const button=e.target.closest('[data-octave]');
  if(!button)return;
  menuOctave=Number(button.dataset.octave);
  candidate=(menuOctave+2)*12+classOf(candidate??0);
  noteInput.value=noteLabel(candidate);
  renderNotes();
  $('#octaves [aria-pressed=true]').focus({preventScroll:true});
};
$('#noteKeys').onclick=e=>{
  const button=e.target.closest('[data-note]');
  if(button)tuneTo(Number(button.dataset.note));
};
noteInput.oninput=()=>{
  candidate=typedNote(noteInput.value);
  if(candidate!==null)menuOctave=octaveOf(candidate);
  renderNotes();
};
picker.addEventListener('keydown',e=>{
  e.stopPropagation();
  if(e.key==='Escape'){e.preventDefault();closeTuning(true)}
  else if(e.key==='Enter'&&e.target===noteInput){e.preventDefault();tuneTo(candidate)}
});
document.addEventListener('pointerdown',e=>{
  if(!picker.hidden&&!e.target.closest('.tuning'))closeTuning();
},true);
document.addEventListener('focusin',e=>{
  if(!picker.hidden&&!e.target.closest('.tuning'))closeTuning();
});
