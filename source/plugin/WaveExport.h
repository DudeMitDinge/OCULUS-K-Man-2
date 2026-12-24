// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "EditorHost.h"
#include "dsp/WaveFile.h"
#include <atomic>
#include <windows.h>
#include <commdlg.h>
#include <shlobj.h>
#include <wrl.h>
#include <stdexcept>

namespace kman2::vst {
namespace fs = std::filesystem;
inline fs::path dataFolder() {
    wchar_t folder[32768]{};
    const DWORD size=GetEnvironmentVariableW(L"LOCALAPPDATA",folder,32768);
    if (!size || size>=32768) throw std::runtime_error("No local profile");
    return fs::path(folder)/L"OCULUS"/L"K-Man 2";
}
class WaveSource final : public IDropSource {
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (id!=IID_IUnknown && id!=IID_IDropSource) return E_NOINTERFACE;
        *out = static_cast<IDropSource*>(this);
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override {
        const auto n=--refs;
        if (!n) delete this;
        return n;
    }
    HRESULT STDMETHODCALLTYPE QueryContinueDrag(BOOL escape, DWORD keys) override {
        return escape ? DRAGDROP_S_CANCEL : (keys & MK_LBUTTON ? S_OK : DRAGDROP_S_DROP);
    }
    HRESULT STDMETHODCALLTYPE GiveFeedback(DWORD) override { return DRAGDROP_S_USEDEFAULTCURSORS; }
private:
    std::atomic<ULONG> refs{1};
};
inline Microsoft::WRL::ComPtr<IDataObject> waveObject(const fs::path& file,
                                                     std::span<const float> audio,int rate) {
    wave(file,audio,rate);
    Microsoft::WRL::ComPtr<IShellItem> item;
    Microsoft::WRL::ComPtr<IDataObject> object;
    if (FAILED(SHCreateItemFromParsingName(file.c_str(),nullptr,IID_PPV_ARGS(&item))) ||
        FAILED(item->BindToHandler(nullptr,BHID_DataObject,IID_PPV_ARGS(&object))))
        throw std::runtime_error("WAV drag object");
    return object;
}
inline void exportWave(EditorHost& host, HWND window, bool drag) {
    // Snapshot the hit before the shell starts a nested modal message loop.
    const auto rate=static_cast<int>(std::lround(host.rate()));
    const auto audio=host.render();
    if (!drag) {
        wchar_t file[32768]=L"OCULUS K-Man 2.wav";
        OPENFILENAMEW dialog{};
        dialog.lStructSize=sizeof(dialog);
        dialog.hwndOwner=window;
        dialog.lpstrFilter=L"Wave audio (*.wav)\0*.wav\0";
        dialog.lpstrFile=file;
        dialog.nMaxFile=32768;
        dialog.lpstrDefExt=L"wav";
        dialog.Flags=OFN_OVERWRITEPROMPT|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST;
        if (GetSaveFileNameW(&dialog)) wave(file,audio,rate);
        else if (CommDlgExtendedError()) throw std::runtime_error("Save dialog failed");
        return;
    }
    // A DAW can retain this path by reference, so keep successful exports.
    const auto dir=dataFolder()/L"Exports";
    fs::create_directories(dir);
    GUID id{};
    wchar_t tag[40]{};
    if (FAILED(CoCreateGuid(&id))||!StringFromGUID2(id,tag,40)) throw std::runtime_error("Export name");
    const auto file=dir/(L"K-Man 2 "+std::wstring(tag+1,36)+L".wav");
    auto object=waveObject(file,audio,rate);
    Microsoft::WRL::ComPtr<IDropSource> source;
    source.Attach(new WaveSource());
    if (GetCapture()==window||IsChild(window,GetCapture())) ReleaseCapture();
    DWORD action{};
    auto result=DoDragDrop(object.Get(),source.Get(),DROPEFFECT_COPY,&action);
    if (result!=DRAGDROP_S_DROP || !action) {
        std::error_code ignored;
        fs::remove(file,ignored);
        if (FAILED(result)) throw std::runtime_error("Drag failed");
    }
}
} // namespace kman2::vst
