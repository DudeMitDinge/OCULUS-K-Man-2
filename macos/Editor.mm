// SPDX-License-Identifier: AGPL-3.0-only
#import <WebKit/WebKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#include "Editor.h"
#include "PresetFiles.h"
#include "dsp/WaveFile.h"
#include <stdexcept>

// Both formats can be loaded by the same DAW. Cocoa class names are process-wide.
#if KMAN2_AUDIOUNIT
#define KM2Surface OculusKM2AUSurface
#define KM2Bridge OculusKM2AUBridge
#else
#define KM2Surface OculusKM2VSTSurface
#define KM2Bridge OculusKM2VSTBridge
#endif
namespace fs = std::filesystem;
using kman2::vst::EditorHost;
using kman2::vst::AudioData;

namespace {
fs::path libraryRoot() {
    NSURL* folder=[NSFileManager.defaultManager URLsForDirectory:NSApplicationSupportDirectory
                                                       inDomains:NSUserDomainMask].firstObject;
    if(!folder.fileSystemRepresentation) throw std::runtime_error("No Application Support directory");
    return fs::path(folder.fileSystemRepresentation)/"OCULUS"/"K-Man 2";
}
NSString* bridgeScript() {
    return @"window.chrome={webview:{"
            "postMessage:m=>window.webkit.messageHandlers.kman.postMessage(m),"
            "addEventListener:(type,fn)=>window.__kmReceive=data=>fn({data})}};"
            "if(!window.structuredClone)window.structuredClone=x=>JSON.parse(JSON.stringify(x));"
            "if(!Object.hasOwn)Object.hasOwn=(o,k)=>Object.prototype.hasOwnProperty.call(o,k);"
            "if(!Array.prototype.at)Array.prototype.at=function(i){return this[i<0?this.length+i:i]};";
}
}

@class KM2Surface;
@interface KM2Bridge : NSObject<WKScriptMessageHandler>
@property(nonatomic,weak) KM2Surface* target;
@end

@interface KM2Surface : NSView<WKNavigationDelegate,WKUIDelegate,NSDraggingSource> {
@public
    std::function<void()> zoom;
    std::function<void()> sync;
}
- (instancetype)initWithHost:(EditorHost*)host;
- (void)shutdown;
- (void)receive:(NSString*)message;
- (void)refresh;
@end

@implementation KM2Bridge
- (void)userContentController:(WKUserContentController*)controller didReceiveScriptMessage:(WKScriptMessage*)message {
    if(message.frameInfo.mainFrame && [message.body isKindOfClass:NSString.class])
        [_target receive:message.body];
}
@end

@implementation KM2Surface {
    Steinberg::IPtr<EditorHost> _host;
    WKWebView* _web;
    KM2Bridge* _bridge;
    NSTimer* _timer;
    id _monitor;
    NSEvent* _dragEvent;
    NSURL* _exported;
    uint64_t _seen;
    unsigned _ticks;
    bool _ready, _live, _dirty, _noise;
}
- (instancetype)initWithHost:(EditorHost*)host {
    if(!(self=[super initWithFrame:NSMakeRect(0,0,1200,720)])) return nil;
    _host=host;
    self.autoresizingMask=NSViewWidthSizable|NSViewHeightSizable;
    NSURL* url=[[NSBundle bundleForClass:KM2Surface.class] URLForResource:@"editor" withExtension:@"html"];
    NSString* html=url?[NSString stringWithContentsOfURL:url encoding:NSUTF8StringEncoding error:nil]:nil;
    if(!html) return nil;
    WKWebViewConfiguration* config=[WKWebViewConfiguration new];
    config.websiteDataStore=WKWebsiteDataStore.nonPersistentDataStore;
    _bridge=[KM2Bridge new];
    _bridge.target=self;
    [config.userContentController addScriptMessageHandler:_bridge name:@"kman"];
    [config.userContentController addUserScript:[[WKUserScript alloc] initWithSource:bridgeScript()
        injectionTime:WKUserScriptInjectionTimeAtDocumentStart forMainFrameOnly:YES]];
    _web=[[WKWebView alloc] initWithFrame:self.bounds configuration:config];
    _web.navigationDelegate=self;
    _web.UIDelegate=self;
    _web.autoresizingMask=NSViewWidthSizable|NSViewHeightSizable;
    [self addSubview:_web];
    __weak KM2Surface* weak=self;
    _timer=[NSTimer timerWithTimeInterval:1.0/30 repeats:YES block:^(NSTimer* t) {
        [weak refresh];
    }];
    [NSRunLoop.mainRunLoop addTimer:_timer forMode:NSRunLoopCommonModes];
    _monitor=[NSEvent addLocalMonitorForEventsMatchingMask:(NSEventMaskLeftMouseDown|NSEventMaskLeftMouseDragged|NSEventMaskLeftMouseUp)
        handler:^NSEvent*(NSEvent* e){
            KM2Surface* s=weak;
            if(s && e.window==s.window) {
                if(e.type==NSEventTypeLeftMouseUp) s->_dragEvent=nil;
                else if(NSPointInRect([s convertPoint:e.locationInWindow fromView:nil],s.bounds)) s->_dragEvent=e;
            }
            return e;
        }];
    [_web loadHTMLString:html baseURL:nil];
    return self;
}
- (void)shutdown {
    [_timer invalidate];
    if(_monitor) [NSEvent removeMonitor:_monitor];
    _monitor=nil;
    _bridge.target=nil;
    [_web.configuration.userContentController removeScriptMessageHandlerForName:@"kman"];
    [_web stopLoading];
    _web.navigationDelegate=nil;
    _web.UIDelegate=nil;
    if(_host) _host->finishGesture();
    _host=nullptr;
    sync={}; zoom={};
}
- (void)dealloc { [self shutdown]; }
- (void)webView:(WKWebView*)view decidePolicyForNavigationAction:(WKNavigationAction*)action
       decisionHandler:(void (^)(WKNavigationActionPolicy))handler {
    const BOOL local=action.targetFrame.mainFrame && [action.request.URL.absoluteString isEqualToString:@"about:blank"];
    handler(local ? WKNavigationActionPolicyAllow : WKNavigationActionPolicyCancel);
}
- (void)webView:(WKWebView*)webView runOpenPanelWithParameters:(WKOpenPanelParameters*)params
    initiatedByFrame:(WKFrameInfo*)frame completionHandler:(void (^)(NSArray<NSURL*>*))reply {
    if(!frame.mainFrame || !self.window) { reply(nil); return; }
    NSOpenPanel* panel=[NSOpenPanel openPanel];
    panel.allowsMultipleSelection=NO;
    panel.canChooseDirectories=NO;
    panel.canChooseFiles=YES;
    [panel beginSheetModalForWindow:self.window completionHandler:^(NSModalResponse result){
        reply(result==NSModalResponseOK ? panel.URLs : nil);
    }];
}
- (void)post:(NSString*)json {
    if(!json || !_host) return;
    [_web callAsyncJavaScript:@"window.__kmReceive(JSON.parse(payload))" arguments:@{@"payload":json}
                      inFrame:nil inContentWorld:WKContentWorld.pageWorld completionHandler:nil];
}
- (void)reject { [self post:@"{\"error\":\"K-Man 2 could not apply this action.\"}"]; }
- (void)refresh {
    if(!_host || !_ready) return;
    try {
        if(sync) sync();
        if(++_ticks%16==0) _host->query();
        const auto revision=_host->revision();
        const bool full=!_live && revision!=_seen;
        if(!full && !_dirty) return;
        auto json=_host->snapshot(full,_noise);
        [self post:[NSString stringWithUTF8String:json.c_str()]];
        if(full) _seen=revision;
        _dirty=false;
    } catch(...) { [self reject]; }
}
- (void)receive:(NSString*)message {
    if(!_host || message.length>kman2::vst::maxDocument+4) return;
    try {
        const std::string_view command(message.UTF8String);
        if(command=="ready") { _host->query(); _seen=0; _ready=true; [self refresh]; }
        else if(command=="play") _host->preview();
        else if(command=="mix" || command=="noise") { _noise=command=="noise"; _dirty=true; }
        else if(command=="save" || command=="drag") [self exportWave:command=="drag"];
        else if(command=="resize") {
            if(zoom) zoom();
            else { CGFloat w=self.frame.size.width<1400?1440:1200; [self setFrameSize:NSMakeSize(w,w*.6)]; }
        } else if(command.starts_with("lib:")) {
            auto result=kman2::vst::presetRequest(libraryRoot()/"Presets",command.substr(4));
            // presetRequest returns escaped JSON, entirely ASCII.
            std::string json(result.begin(),result.end());
            [self post:[NSString stringWithUTF8String:json.c_str()]];
        } else if(command.starts_with("edit") || command.starts_with("live")) {
            _live=command.starts_with("live");
            _host->edit(command.substr(4),_live);
            _dirty=true;
        }
    } catch(...) { _live=false; _seen=0; [self reject]; }
}
- (void)exportWave:(BOOL)drag {
    const auto rate=static_cast<int>(std::lround(_host->rate()));
    auto hit=std::make_shared<AudioData>(_host->render());
    if(!drag) {
        NSSavePanel* panel=[NSSavePanel savePanel];
        panel.nameFieldStringValue=@"OCULUS K-Man 2.wav";
        panel.allowedContentTypes=@[[UTType typeWithFilenameExtension:@"wav"]];
        [panel beginSheetModalForWindow:self.window completionHandler:^(NSModalResponse result){
            if(result!=NSModalResponseOK) return;
            try { kman2::wave(panel.URL.fileSystemRepresentation,*hit,rate); }
            catch(...) { [self reject]; }
        }];
        return;
    }
    if(!_dragEvent || _exported) return;
    auto dir=libraryRoot()/"Exports";
    fs::create_directories(dir);
    auto path=dir/(std::string("K-Man 2 ")+NSUUID.UUID.UUIDString.UTF8String+".wav");
    kman2::wave(path,*hit,rate);
    _exported=[NSURL fileURLWithPath:[NSString stringWithUTF8String:path.c_str()]];
    NSDraggingItem* item=[[NSDraggingItem alloc] initWithPasteboardWriter:_exported];
    auto point=[self convertPoint:_dragEvent.locationInWindow fromView:nil];
    [item setDraggingFrame:NSMakeRect(point.x-16,point.y-16,32,32) contents:[NSWorkspace.sharedWorkspace iconForFile:_exported.path]];
    [self beginDraggingSessionWithItems:@[item] event:_dragEvent source:self];
}
- (NSDragOperation)draggingSession:(NSDraggingSession*)session sourceOperationMaskForDraggingContext:(NSDraggingContext)context {
    return NSDragOperationCopy;
}
- (void)draggingSession:(NSDraggingSession*)session endedAtPoint:(NSPoint)point operation:(NSDragOperation)op {
    if(op==NSDragOperationNone && _exported) [NSFileManager.defaultManager removeItemAtURL:_exported error:nil];
    _exported=nil;
}
@end

namespace kman2::vst {
NSView* openSurface(EditorHost* h,std::function<void()> zoom,std::function<void()> sync) {
    auto* surface=[[KM2Surface alloc] initWithHost:h];
    if(surface) { surface->zoom=std::move(zoom); surface->sync=std::move(sync); }
    return surface;
}
void closeSurface(NSView* s) { [(KM2Surface*)s shutdown]; }
#if !KMAN2_AUDIOUNIT
class MacView final : public EditorView {
    KM2Surface* surface=nil;
public:
    explicit MacView(EditorHost* h):EditorView(h) { setRect({0,0,1200,720}); }
    ~MacView() override { if(surface) removed(); }
    tresult PLUGIN_API isPlatformTypeSupported(FIDString type) override {
        return type && std::string_view(type)==kPlatformTypeNSView?kResultTrue:kResultFalse;
    }
    tresult PLUGIN_API attached(void* parent,FIDString type) override {
        if(!parent || surface || isPlatformTypeSupported(type)!=kResultTrue) return kResultFalse;
        surface=(KM2Surface*)openSurface(static_cast<EditorHost*>(getController()),[this] {
            if(!plugFrame) return;
            const int w=rect.getWidth()<1400?1440:1200;
            ViewRect next(0,0,w,w*3/5);
            plugFrame->resizeView(this,&next);
        },{});
        if(!surface) return kResultFalse;
        surface.frame=NSMakeRect(0,0,rect.getWidth(),rect.getHeight());
        [(__bridge NSView*)parent addSubview:surface];
        return EditorView::attached(parent,type);
    }
    tresult PLUGIN_API removed() override {
        [surface shutdown];
        [surface removeFromSuperview]; surface=nil;
        return EditorView::removed();
    }
    tresult PLUGIN_API onSize(ViewRect* r) override {
        if(!r) return kInvalidArgument;
        surface.frame=NSMakeRect(0,0,r->getWidth(),r->getHeight());
        return EditorView::onSize(r);
    }
    tresult PLUGIN_API canResize() override { return kResultTrue; }
    tresult PLUGIN_API checkSizeConstraint(ViewRect* r) override {
        if(!r) return kInvalidArgument;
        const int w=std::clamp<int>(r->getWidth(),900,3840);
        r->right=r->left+w; r->bottom=r->top+(w*3+2)/5;
        return kResultTrue;
    }
};
IPlugView* newView(EditorHost* host) { return new MacView(host); }
#else
IPlugView* newView(EditorHost*) { return nullptr; }
#endif
}
