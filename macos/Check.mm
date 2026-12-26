// SPDX-License-Identifier: AGPL-3.0-only
// Disposable macOS runner. Use the actual installed editors and public host APIs.
#import <WebKit/WebKit.h>
#import <AudioToolbox/AudioToolbox.h>
#import <AudioUnit/AUCocoaUIView.h>
#include "Session.h"
#include "dsp/WaveFile.h"
#include "pluginterfaces/gui/iplugview.h"
#include "public.sdk/source/vst/hosting/module.h"
#include <iostream>
#include <fstream>
#include <vector>

namespace {
namespace kv=kman2::vst;
using namespace Steinberg;
using namespace Steinberg::Vst;
#define REQUIRE(expr) do { if(!(expr)) throw std::runtime_error(#expr); } while(0)
void ok(OSStatus status) {
    if(status) throw std::runtime_error("OSStatus "+std::to_string(status));
}
void pump(double seconds=.06) {
    NSDate* end=[NSDate dateWithTimeIntervalSinceNow:seconds];
    while(end.timeIntervalSinceNow>0)
        [NSRunLoop.currentRunLoop runMode:NSDefaultRunLoopMode beforeDate:end];
}
WKWebView* webIn(NSView* v) {
    if([v isKindOfClass:WKWebView.class]) return (WKWebView*)v;
    for(NSView* child in v.subviews) if(auto* w=webIn(child)) return w;
    return nil;
}
NSString* js(WKWebView* web,NSString* script) {
    __block bool done=false;
    __block NSString* value=nil;
    [web evaluateJavaScript:script completionHandler:^(id obj,NSError* error){
        if(error) NSLog(@"Script failed: %@",error);
        else value=[obj description] ?: @"";
        done=true;
    }];
    for(int i=0;i<500 && !done;++i) pump(.01);
    REQUIRE(done && value);
    return value;
}
WKWebView* ready(NSView* view) {
    WKWebView* web=webIn(view);
    REQUIRE(web && view.frame.size.width==1200 && view.frame.size.height==720);
    for(int i=0;i<250;++i) {
        pump(.04);
        if(!web.loading && [js(web,@"!!document.querySelector('[data-connected=true]')") boolValue]) return web;
    }
    NSLog(@"Editor state %@",js(web,@"[location.href,document.readyState,typeof window.kmanHost,typeof current]"));
    throw std::runtime_error("editor did not receive processor state");
}
NSString* preset(WKWebView* web,int index) {
    NSString* name=js(web,[NSString stringWithFormat:
        @"loadPreset(factoryOrder[%d]); current().name",index]);
    pump(.09);
    REQUIRE(name.length>0);
    return name;
}
void library(WKWebView* web,NSString* name) {
    NSString* script=[NSString stringWithFormat:
        @"window.checked='waiting';(async()=>{const name='%@';"
         "const a=packSound(current());"
         "const s=await library({op:'save',name,sound:a,replace:true});"
         "const l=await library({op:'list'});"
         "const b=(await library({op:'load',name})).sound;"
         "const c=(await library({op:'import',data:{format:'okick2',version:1,name,sound:a}})).sound;"
         "window.checked=(s.saved===name&&l.names.includes(name)&&b.name===name&&b.click.pcm===a.click.pcm"
         "&&c.click.pcm===a.click.pcm)?'ok':'mismatch'})().catch(e=>window.checked=String(e));true",name];
    js(web,script);
    for(int i=0;i<100 && [js(web,@"window.checked") isEqualToString:@"waiting"];++i) pump(.02);
    REQUIRE([js(web,@"window.checked") isEqualToString:@"ok"]);
}
void importWave(WKWebView* web) {
    // Round-trip a Float32 file through the same writer and WebKit decoder
    // as the plug-in, without simulating a user's native file picker.
    std::vector<float> click(441);
    click[0]=.4f; click[1]=.2f; click[2]=-.12f;
    kman2::wave("A.wav",click,44100);
    NSData* wav=[NSData dataWithContentsOfFile:@"A.wav"];
    REQUIRE(wav.length==58+441*sizeof(float));
    js(web,[NSString stringWithFormat:
        @"window.waveOK=false;loadClick(new File([Uint8Array.from(atob('%@'),v=>v.charCodeAt(0))],"
         "'A.wav',{type:'audio/wav'})).then(()=>window.waveOK=true);true",
         [wav base64EncodedStringWithOptions:0]]);
    for(int i=0;i<100 && ![js(web,@"window.waveOK") boolValue];++i) pump(.03);
    REQUIRE([js(web,@"current().click?.name==='A.wav' && current().click.data.length===441 && Math.abs(current().click.data[0]-.4)<.000001") boolValue]);
}
struct Window {
    NSWindow* frame;
    Window() {
        frame=[[NSWindow alloc] initWithContentRect:NSMakeRect(0,0,1200,720)
              styleMask:NSWindowStyleMaskTitled backing:NSBackingStoreBuffered defer:NO];
        frame.releasedWhenClosed=NO;
        [frame orderFront:nil];
    }
    ~Window() { [frame orderOut:nil]; [frame close]; }
};

struct VstTarget {
    const char* name="VST3";
    kv::Session s;
    IPtr<IPlugView> view;
    MemoryStream state;
    static IPtr<FUnknown> instance(IPluginFactory* f,const FUID& cls,const TUID type) {
        FUnknown* p=nullptr;
        REQUIRE(f->createInstance(cls,type,reinterpret_cast<void**>(&p))==kResultOk && p);
        return owned(p);
    }
    explicit VstTarget(IPluginFactory* f):s(instance(f,kv::processorId,IComponent::iid),
                                      instance(f,kv::controllerId,IEditController::iid)) {
        REQUIRE(s.controller->getParameterCount()==kv::count);
    }
    void prepare(int rate,int frames) { REQUIRE(s.prepare(rate,frames)); }
    void reset() { s.reset(); }
    void save() { REQUIRE(s.component->getState(&state)==kResultOk); }
    void recall() { REQUIRE(s.recall(state)); }
    void change() {
        constexpr double n=.25;
        s.parameter(kv::drive,n,0);
        REQUIRE(s.controller->setParamNormalized(kv::drive,n)==kResultOk);
    }
    WKWebView* open(Window& w) {
        view=owned(s.controller->createView(ViewType::kEditor));
        REQUIRE(view && view->attached((__bridge void*)w.frame.contentView,kPlatformTypeNSView)==kResultOk);
        return ready(w.frame.contentView);
    }
    void close() {
        REQUIRE(view->removed()==kResultOk); view=nullptr;
    }
    void block(float* l,float* r,int n,int onset) {
        if(onset>=0) REQUIRE(s.note(true,48,91.f/127.f,onset));
        REQUIRE(s.render(l,r,n));
    }
};
struct AU {
    const char* name="AU";
    AudioUnit unit=nullptr;
    CFPropertyListRef state=nullptr;
    NSView* view=nil;
    double stamp=0;
    bool started=false;
    AU() {
        AudioComponentDescription desc{'aumu','OcK2','Ocul',0,0};
        auto component=AudioComponentFindNext(nullptr,&desc);
        REQUIRE(component);
        ok(AudioComponentInstanceNew(component,&unit));
        UInt32 size=0;
        ok(AudioUnitGetPropertyInfo(unit,kAudioUnitProperty_ParameterList,0,0,&size,nullptr));
        REQUIRE(size==sizeof(AudioUnitParameterID)*kv::count);
    }
    ~AU() {
        if(state) CFRelease(state);
        if(started) AudioUnitUninitialize(unit);
        AudioComponentInstanceDispose(unit);
    }
    void prepare(int rate,int frames) {
        if(started) ok(AudioUnitUninitialize(unit));
        AudioStreamBasicDescription fmt{double(rate),kAudioFormatLinearPCM,
            UInt32(kAudioFormatFlagsNativeFloatPacked)|kAudioFormatFlagIsNonInterleaved,4,1,4,2,32,0};
        ok(AudioUnitSetProperty(unit,kAudioUnitProperty_StreamFormat,kAudioUnitScope_Output,0,&fmt,sizeof fmt));
        UInt32 size=frames;
        ok(AudioUnitSetProperty(unit,kAudioUnitProperty_MaximumFramesPerSlice,0,0,&size,sizeof size));
        ok(AudioUnitInitialize(unit));
        started=true;
    }
    void reset() { ok(AudioUnitReset(unit,kAudioUnitScope_Global,0)); }
    void save() {
        UInt32 size=sizeof(state);
        ok(AudioUnitGetProperty(unit,kAudioUnitProperty_ClassInfo,0,0,&state,&size));
        REQUIRE(state);
    }
    void recall() { ok(AudioUnitSetProperty(unit,kAudioUnitProperty_ClassInfo,0,0,&state,sizeof state)); }
    void change() { ok(AudioUnitSetParameter(unit,kv::drive,0,0,.25f,0)); }
    WKWebView* open(Window& w) {
        AudioUnitCocoaViewInfo info{};
        UInt32 size=sizeof info;
        ok(AudioUnitGetProperty(unit,kAudioUnitProperty_CocoaUI,0,0,&info,&size));
        NSBundle* b=[NSBundle bundleWithURL:(__bridge NSURL*)info.mCocoaAUViewBundleLocation];
        Class factory=[b classNamed:(__bridge NSString*)info.mCocoaAUViewClass[0]];
        CFRelease(info.mCocoaAUViewBundleLocation);
        CFRelease(info.mCocoaAUViewClass[0]);
        REQUIRE(factory);
        id<AUCocoaUIBase> ui=[[factory alloc] init];
        view=[ui uiViewForAudioUnit:unit withSize:NSMakeSize(1200,720)];
        REQUIRE(view);
        [w.frame.contentView addSubview:view];
        return ready(view);
    }
    void close() { [view removeFromSuperview]; view=nil; }
    void block(float* l,float* r,int n,int onset) {
        if(onset>=0) ok(MusicDeviceMIDIEvent(unit,0x90,48,91,onset));
        AudioTimeStamp time{};
        time.mFlags=kAudioTimeStampSampleTimeValid; time.mSampleTime=stamp; stamp+=n;
        AudioUnitRenderActionFlags flags=0;
        struct Stereo { UInt32 count; AudioBuffer buffers[2]; } stereo{2,{{1,UInt32(n*4),l},{1,UInt32(n*4),r}}};
        ok(AudioUnitRender(unit,&flags,&time,0,n,reinterpret_cast<AudioBufferList*>(&stereo)));
    }
};

template<class T>
std::vector<float> hit(T& synth,int rate,int n,int offset,const std::string& tag,bool automate=false) {
    synth.reset();
    // Reset clears the VST3 input queues. Submit automation with the first block.
    if(automate) synth.change();
    std::vector<float> l(n),r(n);
    const int frames=rate==44100?44288:rate;
    std::vector<float> audio;
    for(int i=0;i<frames;i+=n) {
        int length=std::min(n,frames-i);
#if defined(__aarch64__)
        std::uint64_t before,after;
        __asm__ volatile ("mrs %0, fpcr" : "=r"(before));
#endif
        synth.block(l.data(),r.data(),length,i==0?offset:-1);
#if defined(__aarch64__)
        __asm__ volatile ("mrs %0, fpcr" : "=r"(after));
        REQUIRE(before==after);
#endif
        for(int j=0;j<length;++j) {
            REQUIRE(l[j]==r[j] && std::isfinite(l[j]));
            if(i+j<offset) REQUIRE(l[j]==0);
            audio.push_back(l[j]);
        }
    }
    REQUIRE(*std::max_element(audio.begin(),audio.end())>1e-4);
    std::ofstream out(std::string(synth.name)+"-"+tag+".f32",std::ios::binary);
    out.write(reinterpret_cast<const char*>(audio.data()),audio.size()*sizeof(float));
    REQUIRE(out.good());
    return audio;
}

template<class T> void run(T& synth) {
    std::cout<<synth.name<<" 22 parameters, 44.1 kHz, MIDI 48/91\n";
    synth.prepare(44100,256);
    Window window;
    @autoreleasepool {
        WKWebView* web=synth.open(window);
        REQUIRE([js(web,@"current().name") isEqualToString:@"INIT"]);
        REQUIRE([js(web,@"factoryOrder.length") intValue]==7);
        std::vector<std::vector<float>> factory;
        for(int i=0;i<7;++i) {
            NSString* name=preset(web,i);
            std::cout<<synth.name<<" "<<i+1<<" "<<name.UTF8String<<"\n";
            if(i==5) REQUIRE([name isEqualToString:@"HITECH-TIGHT"]);
            auto audio=hit(synth,44100,256,0,"factory-"+std::to_string(i+1));
            REQUIRE(std::find(factory.begin(),factory.end(),audio)==factory.end());
            factory.push_back(std::move(audio));
        }
        preset(web,5);
        auto original=hit(synth,44100,256,0,"KICK3");
        REQUIRE(original==factory[5]);
        REQUIRE(hit(synth,44100,256,0,"drive",true)!=original);
        std::cout<<synth.name<<" distinct factory hits and Drive automation passed\n";
        pump(.1);
        js(web,@"$('#b').click();loadPreset(3);commit(()=>{current().click={name:'B.wav',data:new Float32Array([.25,-.1])}});"
               "$('#a').click();loadPreset(0);true");
        importWave(web);
        pump(.15);
        library(web,[NSString stringWithFormat:@"Runner %s",synth.name]);
        std::cout<<synth.name<<" Float32 WAV round trip and preset IO passed\n";
        auto before=hit(synth,44100,64,11,"bank");
        synth.save();
        preset(web,0);
        REQUIRE(hit(synth,44100,64,11,"changed")!=before);
        synth.close();
        synth.recall();
        REQUIRE(hit(synth,44100,64,11,"recalled")==before);
    }
    @autoreleasepool {
        WKWebView* web=synth.open(window);
        REQUIRE([js(web,@"slot===0 && voices[0].click?.name==='A.wav' && voices[1].click?.name==='B.wav' && voices[0].click.data.length===441 && voices[1].click.data.length===2") boolValue]);
        preset(web,5);
        synth.close();
    }
    for(int rate:{48000,96000}) {
        synth.prepare(rate,128);
        hit(synth,rate,128,11,"KICK3-"+std::to_string(rate));
    }
    std::cout<<synth.name<<" editor x2, library, 2 slots + clicks, 48/96 kHz passed\n";
}
}
int main(int argc,char** argv) {
    @autoreleasepool {
        try {
            std::cout<<std::unitbuf;
            REQUIRE(argc==2);
            [NSApplication sharedApplication];
            [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
            [NSApp finishLaunching];
            std::string error;
            auto module=VST3::Hosting::Module::create(argv[1],error);
            if(!module) throw std::runtime_error(error);
            { VstTarget vst(module->getFactory().get()); run(vst); }
            { AU au; run(au); }
            std::cout<<"PASS\n";
        } catch(const std::exception& e) { std::cerr<<e.what()<<"\n"; return 1; }
    }
    return 0;
}
