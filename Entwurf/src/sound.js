// Browser-side preview of the 44.1 kHz K-Man 2 test path. See source/dsp.
const rate = 44100, f = Math.fround, clamp = (x,lo,hi) => Math.min(hi,Math.max(lo,x));
const db = g => g > 0 ? 20 * Math.log10(g) : -Infinity;
const gain = d => d === -Infinity ? 0 : 10 ** (d / 20);
// A ruler-straight line on the current plot can be nonlinear in Hz or ms.
// Remember the axes at drawing time. Switching views never changes the sound.
function portion(a,b,u) {
  const c=a.plane?.time;
  return c ? Math.log1p((u-a.t)/(a.t+c))/Math.log1p((b.t-a.t)/(a.t+c)) : (u-a.t)/(b.t-a.t);
}
const heightOf=(plane,v)=>plane.pitch?Math.log2(v):v;
const bendDepth=(plane,k)=>Math.log1p(k)*(plane.pitch?1:.25);
const bendValue=(plane,h)=>clamp(Math.expm1(h/(plane.pitch?1:.25)),-.9999,10000);
function along(nodes,u) {
  if (u<=0) return nodes[0].v;
  if (u>=1) return nodes.at(-1).v;
  let j=0;
  while (j<nodes.length-2 && nodes[j+1].t<=u) j++;
  const a=nodes[j], b=nodes[j+1], x=portion(a,b,u);
  if(a.plane){
    if(x===0)return a.v;
    const lo=heightOf(a.plane,a.v), hi=heightOf(a.plane,b.v);
    const y=lo+(hi-lo)*x+4*x*(1-x)*bendDepth(a.plane,a.k);
    return a.plane.pitch?clamp(2**y,1,20000):clamp(y,0,gain(6));
  }
  return a.k===0 ? a.v+(b.v-a.v)*x : b.v+(a.v-b.v)*(1-x)/(1+a.k*x);
}
const node = (t,v,k=0)=>({t,v,k,lock:false});
function split(points,u) {
  const pos=points.findIndex(p=>p.t>u);
  if(pos<=0 || points.length>=32 || u-points[pos-1].t<1e-8 || points[pos].t-u<1e-8) return -1;
  const a=points[pos-1], x=portion(a,points[pos],u);
  const mid=node(u,along(points,u),a.k*(1-x)/(1+a.k*x));
  if(a.plane){
    // Restrict the same parabola to the two new intervals.
    mid.plane=a.plane;
    const depth=bendDepth(a.plane,a.k);
    mid.k=bendValue(a.plane,depth*(1-x)**2);
    a.k=bendValue(a.plane,depth*x*x);
  }else a.k*=x;
  points.splice(pos,0,mid);
  return pos;
}
const factoryData=@FACTORY@;
// Slot IDs persist in DAW state, independently of the visible factory list.
const presetNames={0:'HITECH-TIGHT',1:'KICK3 · 6 POINTS',2:'K-MAN2',4:'PSY ROLLING',7:'HITECH TIGHT',8:'PSYCORE CLICK'};
for(const [id,p] of Object.entries(factoryData))presetNames[id]=p.name.replace(/^\d\d /,'').toUpperCase();
const toneLength=p=>p.sweep+p.tail;
const fadeGain=(shape,u)=>(1-shape)*(1-u)+shape*(Math.exp(-5.7857*u)-u*Math.exp(-5.7857));
// Keep KICK3's imported rounding. New edits retain their full input precision.
const originalSpeed=f(0.15699999034404755);
const originalBend=f(36+f(1080*originalSpeed))*rate/48000;
const sweepBend=v=>v===originalSpeed?originalBend:(36+1080*v)*rate/48000;
const sweepSpeed=k=>k===originalBend?originalSpeed:clamp((k*48000/rate-36)/1080,0,1);
function patch(which=factoryOrder[0]) {
  if(which>=3){
    const data=factoryData[which];
    if(data.format==='okick'){
      const p=legacySound(data,which);
      // Factory selection only. Saved banks and explicit file imports carry their own levels.
      if(which===3)p.synth=-7; // INIT, also the native default in Controls.h.
      if(which===9)p.synth-=2; // SUB HEAVY.
      return p;
    }
    checkPreset(data.format==='okick2'&&data.version===1);
    return revive({...structuredClone(data.sound),preset:which,modified:false});
  }
  const sweep=f(124.8), n=f(0.08605372160673141);
  const pitch=[node(0,7400,originalBend),node(1,f(29.13523509488062))];
  const amp=[node(0,f(0.7136363636363636)),node(0.003948086137332907,f(0.5954545454545455)),node(0.04000469678166574,1),node(0.3920274450035327,1),node(1,0)];
  return {name:presetNames[which],preset:which, pitch,amp,sweep,tail:15,decay:f(.1859799713876967),
          synth:db(f(0.3981071705534972)),noise:db(4*n*n),noiseMs:f(10+f(740*f((24.98347006738186-10)/740))),
          noiseType:0,noiseFilter:0,noiseHz:10+9990*(48/127)**3,noiseRes:0,noiseMain:false,noiseFollow:false,
          drive:0,os:4,click:null,clickDb:-12,offset:0,modified:false,shape:0,tracking:false,reference:60,poly:false,stop:false,
          ...(which===2?{pitch:[node(0,320,.75),node(1,55)],amp:[node(0,1),node(1,1)],noise:-Infinity,sweep:90,tail:65,decay:.6}:{})};
}

function saturator(amount,factor) {
  const d=f(amount);
  const C=[.038198144521241255,.14184841446681049,.28432674923434886,.43650058144942716,.577049051804713,.6955241005123943,.790200596391607,.8644657999046814,.9239959278773665,.9752865613764005];
  const path = j => {
    const x = new Float64Array(5), y = new Float64Array(5);
    return v => {for(let i=0;i<5;i++){
      const a=C[j+i*2]*(v-y[i])+x[i]; x[i]=v; y[i]=v=a;
    } return v};
  };
  function stage(m) {
    if(m===1) return x => {
      const t=f(x);
      return f(Math.abs(t)<=1 ? t+.5*d*(t-t*t*t) : Math.sign(t)*(1+(1-d)*(Math.abs(t)-1)));
    };
    const up0=path(0),up1=path(1),down0=path(0),down1=path(1),shape=stage(m/2);
    return x=>{const a=shape(up0(x)),b=shape(up1(x));return .5*(down0(b)+down1(a))};
  }
  return stage(factor);
}

function synthesize(p) {
  const n=p.sweep*rate/1000, total=toneLength(p)*rate/1000, div=Math.floor(n)+1;
  const end=Math.floor(total), fade=clamp(Math.trunc(total*p.decay),Math.min(300,end),end);
  const noiseFall=f(Math.exp(-6.2975/(p.noiseMs*48))), step=f(1/fade), floor=Math.exp(-5.7857);
  const noiseEnd=p.noiseMain?total:Math.ceil(Math.log(floor)/Math.log(noiseFall));
  const off=p.offset*rate/1000, length=Math.ceil(Math.max(total,noiseEnd,p.click?p.click.data.length+off:0));
  const noiseWave=new Float32Array(length),filter=noiseProcessor(p);
  const wav=new Float32Array(length+(p.drive>0?3072:0)), phase=new Float64Array(Math.ceil(total)+1);
  const source=noiseSource(p.noiseType);
  const fall=f(Math.exp(-5.7857/fade));
  let g=1,exp=1,e=1,z=0,peak=0,index=0;
  const tone=gain(p.synth), noise=gain(p.noise), clk=gain(p.clickDb);
  const shape=p.drive>0?saturator(p.drive,p.os):null;
  for(let i=0;i<wav.length;i++){
    let sample=0,windowGain=g;
    if(i<total) {
      const amp=along(p.amp,i<n ? i/div : 1);
      if(i>=end-fade){
        windowGain=(1-p.shape)*g+p.shape*(exp-(1-g)*floor);
        g=f(g-step);exp=f(exp*fall);
      }
      const s=Math.sin(6.28318*z)*(windowGain*amp);
      const hz=along(p.pitch,i/n);
      z=f(z+f(hz/rate)); phase[i+1]=z;
      sample=s*tone;
    }
    if(p.noiseMain?i<total:(i<end||e>=floor)){
      const r=source();
      const layer=filter(r)*(p.noiseMain?windowGain:e)*noise;
      sample+=layer;noiseWave[i]=layer;
      e=f(e*noiseFall);
    }
    if(p.click){
      const x=i-off,j=Math.floor(x),frac=x-j;
      sample+=clk*((p.click.data[j]||0)*(1-frac)+(p.click.data[j+1]||0)*frac);
    }
    const value=shape?f(shape(f(sample))):f(sample);
    wav[i]=value; peak=Math.max(peak,Math.abs(value));
    if(Math.abs(value)>1e-8) index=i;
  }
  return {wav:wav.subarray(0,Math.max(length,index+1)),noiseWave,phase,peak,length,fadeMs:fade*1000/rate,shape:p.shape};
}

function phaseAt(audio,ms) {
  const tick=clamp(ms*rate/1000,0,audio.phase.length-1), n=Math.floor(tick);
  const a=audio.phase[n], b=audio.phase[n+1]??a;
  return (a+(b-a)*(tick-n))*6.28318*180/Math.PI%360;
}
function downloadWav(wav) {
  const data = new ArrayBuffer(58+wav.byteLength), view = new DataView(data);
  const str=(i,s)=>[...s].forEach((ch,n)=>view.setUint8(i+n,ch.charCodeAt(0)));
  const u32=(i,n)=>view.setUint32(i,n,true),u16=(i,n)=>view.setUint16(i,n,true);
  str(0,'RIFF');u32(4,data.byteLength-8);str(8,'WAVEfmt ');u32(16,18);
  u16(20,3);u16(22,1);u32(24,rate);u32(28,rate*4);u16(32,4);u16(34,32);
  str(38,'fact');u32(42,4);u32(46,wav.length);str(50,'data');u32(54,wav.byteLength);
  wav.forEach((v,i)=>view.setFloat32(58+4*i,v,true));
  const a=document.createElement('a');
  a.href=URL.createObjectURL(new Blob([data],{type:'audio/wav'}));
  a.download='OCULUS K-Man 2 - '+current().name+'.wav'; a.click();
  setTimeout(()=>URL.revokeObjectURL(a.href),2000);
}
