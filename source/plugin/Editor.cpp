// SPDX-License-Identifier: AGPL-3.0-only
#include "EditorHost.h"
#include <atomic>
#include "WaveExport.h"
#include "PresetFiles.h"
#include <commctrl.h>
#include <shlwapi.h>
#include <WebView2.h>
#include <functional>
#include <string_view>

extern "C" IMAGE_DOS_HEADER __ImageBase;
namespace kman2::vst {
namespace {
using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;
constexpr auto page=L"https://kman2.invalid/";
constexpr UINT shellAction=WM_APP+23;
constexpr UINT_PTR refreshId=7;
enum Command : WPARAM { resizeEditor, saveKick, dragKick };

struct Text {
    LPWSTR data=nullptr;
    ~Text(){CoTaskMemFree(data);}
    bool ownPage() const { return data && std::wstring_view(data)==page; }
    std::string utf8() const {
        if (!data) return {};
        const auto n=wcslen(data);
        if (n>maxDocument+4) return {};
        const auto size=WideCharToMultiByte(CP_UTF8,0,data,static_cast<int>(n),nullptr,0,nullptr,nullptr);
        if (size<=0 || size>static_cast<int>(maxDocument+4)) return {};
        std::string result(size,'\0');
        WideCharToMultiByte(CP_UTF8,0,data,static_cast<int>(n),result.data(),size,nullptr,nullptr);
        return result;
    }
};

// Owned by the VST view. All asynchronous callbacks hold only a weak reference.
class Surface final : public std::enable_shared_from_this<Surface> {
public:
    explicit Surface(EditorHost* h):host(h){}
    std::function<void()> zoom;
    bool start(HWND parent, int width, int height) {
        window=CreateWindowExW(0,L"STATIC",L"OCULUS K-Man 2",WS_CHILD|WS_VISIBLE|WS_CLIPCHILDREN|
            SS_CENTER|SS_CENTERIMAGE,0,0,width,height,parent,nullptr,GetModuleHandleW(nullptr),nullptr);
        if (!window || !SetWindowSubclass(window,dispatch,1,reinterpret_cast<DWORD_PTR>(this))) return false;
        const auto folder=dataFolder()/L"WebView";
        fs::create_directories(folder);
        const auto callback=Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [weak=weak_from_this()](HRESULT result, ICoreWebView2Environment* env)->HRESULT {
                if(auto self=weak.lock();self&&self->window) {
                    if(FAILED(result)||!env||FAILED(self->create(env))) self->failed();
                }
                return S_OK;
            });
        if(FAILED(CreateCoreWebView2EnvironmentWithOptions(nullptr,folder.c_str(),nullptr,callback.Get()))) failed();
        return true;
    }
    void stop() {
        host->finishGesture();
        zoom={};
        if(window) {
            KillTimer(window,refreshId);
            RemoveWindowSubclass(window,dispatch,1);
        }
        if(controller)controller->Close();
        web.Reset();controller.Reset();environment.Reset();
        if(window)DestroyWindow(window);
        window=nullptr;
    }
    void size(int w,int h) {
        if(window)MoveWindow(window,0,0,w,h,TRUE);
        if(controller)controller->put_Bounds(RECT{0,0,w,h});
    }
private:
    EditorHost* host;
    HWND window{};
    ComPtr<ICoreWebView2Environment> environment;
    ComPtr<ICoreWebView2Controller> controller;
    ComPtr<ICoreWebView2> web;
    uint64_t seen=0;
    unsigned ticks=0;
    bool ready=false,dirty=false,live=false,noiseView=false;

    void failed(){
        if(controller)controller->put_IsVisible(FALSE);
        if(window)SetWindowTextW(window,L"OCULUS K-Man 2   |   Unable to open the Microsoft Edge WebView2 editor.");
    }
    HRESULT create(ICoreWebView2Environment* env) {
        environment=env;
        return env->CreateCoreWebView2Controller(window,
            Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
            [weak=weak_from_this()](HRESULT result, ICoreWebView2Controller* ctrl)->HRESULT {
                if(auto self=weak.lock();self&&self->window) {
                    if(FAILED(result)||!ctrl||FAILED(self->attach(ctrl)))self->failed();
                } else if(ctrl)ctrl->Close();
                return S_OK;
            }).Get());
    }
    HRESULT serve(ICoreWebView2WebResourceRequestedEventArgs* args) {
        ComPtr<ICoreWebView2WebResourceRequest> request;
        Text url;
        if(FAILED(args->get_Request(&request)) || FAILED(request->get_Uri(&url.data)))return E_FAIL;
        ComPtr<::IStream> stream;
        if(url.ownPage()) {
            auto module=reinterpret_cast<HMODULE>(&__ImageBase);
            auto info=FindResourceW(module,MAKEINTRESOURCEW(212),MAKEINTRESOURCEW(10));
            auto data=info?LoadResource(module,info):nullptr;
            if(data)stream.Attach(SHCreateMemStream(static_cast<const BYTE*>(LockResource(data)),SizeofResource(module,info)));
        }
        ComPtr<ICoreWebView2WebResourceResponse> response;
        auto hr=environment->CreateWebResourceResponse(stream.Get(),stream?200:404,stream?L"OK":L"Not Found",
            L"Content-Type: text/html; charset=utf-8\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff",&response);
        return FAILED(hr)?hr:args->put_Response(response.Get());
    }
    HRESULT attach(ICoreWebView2Controller* ctrl) {
        controller=ctrl;
        if(FAILED(ctrl->get_CoreWebView2(&web)))return E_FAIL;
        ComPtr<ICoreWebView2Settings> settings;
        if(FAILED(web->get_Settings(&settings)))return E_FAIL;
        settings->put_AreDevToolsEnabled(FALSE);
        settings->put_IsStatusBarEnabled(FALSE);
        settings->put_AreDefaultContextMenusEnabled(FALSE);
        settings->put_IsZoomControlEnabled(FALSE);
        settings->put_IsWebMessageEnabled(TRUE);
        ComPtr<ICoreWebView2Settings3> shortcuts;
        if(SUCCEEDED(settings.As(&shortcuts)))shortcuts->put_AreBrowserAcceleratorKeysEnabled(FALSE);
        EventRegistrationToken token{};
        if(FAILED(web->AddWebResourceRequestedFilter(L"*",COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL)) ||
            FAILED(web->add_WebResourceRequested(Callback<ICoreWebView2WebResourceRequestedEventHandler>(
            [weak=weak_from_this()](ICoreWebView2*,ICoreWebView2WebResourceRequestedEventArgs* args)->HRESULT {
                auto self=weak.lock();
                return self&&self->window?self->serve(args):E_ABORT;
            }).Get(),&token)))return E_FAIL;
        if(FAILED(web->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
            [](ICoreWebView2*,ICoreWebView2NavigationStartingEventArgs* args)->HRESULT {
                Text url;args->get_Uri(&url.data);
                return url.ownPage()?S_OK:args->put_Cancel(TRUE);
            }).Get(),&token)))return E_FAIL;
        web->add_NewWindowRequested(Callback<ICoreWebView2NewWindowRequestedEventHandler>(
            [](ICoreWebView2*,ICoreWebView2NewWindowRequestedEventArgs* args)->HRESULT {
                return args->put_Handled(TRUE);
            }).Get(),&token);
        if(FAILED(web->add_WebMessageReceived(Callback<ICoreWebView2WebMessageReceivedEventHandler>(
            [weak=weak_from_this()](ICoreWebView2*,ICoreWebView2WebMessageReceivedEventArgs* args)->HRESULT {
                Text url,msg;
                if(auto self=weak.lock();self&&self->window && SUCCEEDED(args->get_Source(&url.data)) &&
                    url.ownPage() && SUCCEEDED(args->TryGetWebMessageAsString(&msg.data))) {
                    try { self->command(msg.utf8()); }
                    catch(...) { self->reject(); }
                }
                return S_OK;
            }).Get(),&token)))return E_FAIL;
        RECT rect{};
        GetClientRect(window,&rect);
        ctrl->put_Bounds(rect);
        ctrl->put_IsVisible(TRUE);
        SetTimer(window,refreshId,33,nullptr);
        return web->Navigate(page);
    }
    void reject() {
        live=false;
        host->finishGesture();
        if(web)web->PostWebMessageAsJson(L"{\"error\":\"K-Man 2 could not apply this action.\"}");
        seen=0;
    }
    void command(std::string_view command) {
        if(command=="ready") { host->query(); ready=true;seen=0;update(); }
        else if(command=="play")host->preview();
        else if(command.starts_with("lib:")) {
            const auto response=presetRequest(dataFolder()/L"Presets",command.substr(4));
            if(web)web->PostWebMessageAsJson(response.c_str());
        }
        else if(command=="noise"||command=="mix"){noiseView=command=="noise";dirty=true;}
        else if(command=="save"||command=="drag"||command=="resize")
            PostMessageW(window,shellAction,command=="resize"?resizeEditor:command=="save"?saveKick:dragKick,0);
        else if(command.starts_with("edit")||command.starts_with("live")) {
            live=command.starts_with("live");
            host->edit(command.substr(4),live);
            dirty=true;
        }
    }
    void update() {
        if(!ready||!web)return;
        if(++ticks%16==0)host->query();
        const auto revision=host->revision();
        const bool full=!live&&seen!=revision;
        if(!full&&!dirty)return;
        const auto text=host->snapshot(full,noiseView);
        const int n=MultiByteToWideChar(CP_UTF8,0,text.c_str(),-1,nullptr,0);
        std::wstring data(n,L'\0');
        if(n>0&&MultiByteToWideChar(CP_UTF8,0,text.c_str(),-1,data.data(),n) &&
            SUCCEEDED(web->PostWebMessageAsJson(data.c_str()))) {
            if(full)seen=revision;
            dirty=false;
        }
    }
    static LRESULT CALLBACK dispatch(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR data) {
        auto self=reinterpret_cast<Surface*>(data)->shared_from_this();
        try {
            if(msg==WM_TIMER&&wp==refreshId){self->update();return 0;}
            if(msg==shellAction) {
                if(wp==resizeEditor) { if(self->zoom)self->zoom(); }
                else exportWave(*self->host,hwnd,wp==dragKick);
                return 0;
            }
            if(msg==WM_NCDESTROY) {
                RemoveWindowSubclass(hwnd,dispatch,1);
                self->window=nullptr;
            }
        } catch(...) { self->reject(); }
        return DefSubclassProc(hwnd,msg,wp,lp);
    }
};

class View final : public EditorView {
public:
    explicit View(EditorHost* h):EditorView(h) { setRect({0,0,1200,720}); }
    ~View() override { if(surface)removed(); }
    tresult PLUGIN_API isPlatformTypeSupported(FIDString type) override {
        return type&&std::string_view(type)==kPlatformTypeHWND?kResultTrue:kResultFalse;
    }
    tresult PLUGIN_API attached(void* parent,FIDString type) override {
        if(!parent||surface||isPlatformTypeSupported(type)!=kResultTrue||FAILED(OleInitialize(nullptr)))
            return kResultFalse;
        try {
            surface=std::make_shared<Surface>(static_cast<EditorHost*>(getController()));
            surface->zoom=[this] {
                if(!plugFrame)return;
                const int w=rect.getWidth()<1400?1440:1200;
                ViewRect next(0,0,w,w*3/5);
                plugFrame->resizeView(this,&next);
            };
            if(surface->start(static_cast<HWND>(parent),rect.getWidth(),rect.getHeight()))
                return EditorView::attached(parent,type);
        } catch(...) {}
        if(surface)surface->stop();
        surface.reset();
        OleUninitialize();
        return kResultFalse;
    }
    tresult PLUGIN_API removed() override {
        if(surface) {
            surface->stop();
            surface.reset();
            OleUninitialize();
        }
        return EditorView::removed();
    }
    tresult PLUGIN_API onSize(ViewRect* r) override {
        if(!r)return kInvalidArgument;
        if(surface)surface->size(r->getWidth(),r->getHeight());
        return EditorView::onSize(r);
    }
    tresult PLUGIN_API canResize() override {return kResultTrue;}
    tresult PLUGIN_API checkSizeConstraint(ViewRect* r) override {
        if(!r)return kInvalidArgument;
        const auto w=std::clamp<int>(r->getWidth(),900,3840);
        r->right=r->left+w;
        r->bottom=r->top+(w*3+2)/5;
        return kResultTrue;
    }
private:
    std::shared_ptr<Surface> surface;
};
}
IPlugView* newView(EditorHost* host) { return new View(host); }
} // namespace kman2::vst
