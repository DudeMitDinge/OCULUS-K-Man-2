// SPDX-License-Identifier: AGPL-3.0-only
#include "PresetFiles.h"
#include "EditorState.h"
#include <nlohmann/json.hpp>
#include <fstream>
#if defined(__APPLE__)
#include <unistd.h>
#include <strings.h>
#include <stdio.h>
#else
#include <windows.h>
#endif
#include <algorithm>
#include <stdexcept>

namespace kman2::vst {
using Json = nlohmann::json;
// Use precisely the same curve and embedded sample codec as the VST3 state.
Sound readSound(const Json&);
Json writeSound(const Sound&);

namespace {
namespace fs = std::filesystem;
constexpr size_t limit = 1024*1024;
void check(bool good) {
    if (!good) throw std::runtime_error("Invalid preset");
}
Json parse(std::string_view data) {
    check(!data.empty() && data.size()<=limit);
    return Json::parse(data,[](int depth,Json::parse_event_t,Json&){check(depth<12);return true;});
}
std::string utf8(const fs::path& path) {
    const auto bytes=path.u8string();
    return {reinterpret_cast<const char*>(bytes.data()),bytes.size()};
}
bool validName(const std::wstring& name) {
    if (name.empty() || name.size()>80 || name.front()==L' ' || name.back()==L' ' || name.back()==L'.' ||
        name.find_first_of(L"<>:\"/\\|?*")!=std::wstring::npos ||
        std::any_of(name.begin(),name.end(),[](wchar_t c){return c<32;})) return false;
    auto stem=name.substr(0,name.find(L'.'));
    while(!stem.empty() && stem.back()==L' ') stem.pop_back();
    for(auto& c:stem) if(c>=L'a'&&c<=L'z') c-=32;
    if(stem.empty() || stem==L"CON" || stem==L"PRN" || stem==L"AUX" || stem==L"NUL" ||
       stem==L"CONIN$" || stem==L"CONOUT$") return false;
    return !(stem.size()==4 && (stem.starts_with(L"COM")||stem.starts_with(L"LPT")) &&
             std::wstring_view(L"0123456789\u00b9\u00b2\u00b3").find(stem[3])!=std::wstring_view::npos);
}
fs::path location(const fs::path& dir, const std::string& name) {
    const auto stem=fs::path(std::u8string(name.begin(),name.end())).wstring();
    check(validName(stem));
    return dir/(stem+L".okick2");
}
bool regular(const fs::path& file) {
#if defined(__APPLE__)
    return fs::is_regular_file(fs::symlink_status(file));
#else
    const auto flags=GetFileAttributesW(file.c_str());
    return flags!=INVALID_FILE_ATTRIBUTES && !(flags&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT));
#endif
}
bool isPreset(const fs::path& file) {
#if defined(__APPLE__)
    return strcasecmp(file.extension().c_str(),".okick2")==0;
#else
    return _wcsicmp(file.extension().c_str(),L".okick2")==0;
#endif
}
Json normalized(const Json& sound, const std::string& name) {
    auto s=readSound(sound);
    check(!name.empty() && name.size()<=512);
    s.preset=-1;
    s.name=name;
    s.modified=false;
    const auto& p=s.program.patch;
    check(p.noise.timeMs>=1 && p.noise.timeMs<=1000 && p.noise.frequencyHz>=10);
    return writeSound(s);
}
Json readFile(const fs::path& file) {
    check(regular(file));
    const auto size=fs::file_size(file);
    check(size>0 && size<=limit);
    std::ifstream input(file,std::ios::binary);
    std::string data(static_cast<size_t>(size),'\0');
    check(bool(input.read(data.data(),static_cast<std::streamsize>(size))));
    return parse(data);
}
Json handle(const fs::path& dir,const Json& q) {
    const auto op=q.at("op").get<std::string>();
    if(op=="list") {
        std::vector<std::string> names;
        if(fs::exists(dir))for(const auto& item:fs::directory_iterator(dir)) {
            const auto& p=item.path();
            if(isPreset(p) && regular(p) && validName(p.stem().wstring()))
                names.push_back(utf8(p.stem()));
        }
        return {{"names",names}};
    }
    if(op=="load" || op=="import") {
        const auto doc=op=="load" ? readFile(location(dir,q.at("name").get<std::string>())) : q.at("data");
        check(doc.at("format")=="okick2" && doc.at("version")==1);
        const auto name=(op=="load"?q:doc).at("name").get<std::string>();
        return {{"sound",normalized(doc.at("sound"),name)}};
    }
    check(op=="save");
    const auto name=q.at("name").get<std::string>();
    const auto path=location(dir,name);
    const auto sound=normalized(q.at("sound"),name);
    const auto text=Json{{"format","okick2"},{"version",1},{"name",name},{"sound",sound}}.dump();
    check(text.size()<=limit);
    const bool replace=q.value("replace",false);
    fs::create_directories(dir);
    if(fs::exists(path)) {
        check(regular(path));
        if(!replace)return {{"exists",true}};
    }
    // Same-directory temporary file, with an explicit overwrite confirmation.
#if defined(__APPLE__)
    auto temporary=(dir/".km2-XXXXXX").string();
    int fd=mkstemp(temporary.data());
    check(fd>=0);
    size_t pos=0;
    while(pos<text.size()){
        auto n=::write(fd,text.data()+pos,text.size()-pos);
        if(n<=0) break;
        pos+=static_cast<size_t>(n);
    }
    if(::close(fd)!=0 || pos!=text.size() ||
       renamex_np(temporary.c_str(),path.c_str(),replace?0:RENAME_EXCL)!=0) {
        ::unlink(temporary.c_str());
        throw std::runtime_error("Preset write failed");
    }
#else
    wchar_t temporary[MAX_PATH]{};
    check(GetTempFileNameW(dir.c_str(),L"km2",0,temporary)!=0);
    try {
        std::ofstream out(temporary,std::ios::binary|std::ios::trunc);
        out.write(text.data(),static_cast<std::streamsize>(text.size()));
        out.close();
        check(bool(out));
        check(MoveFileExW(temporary,path.c_str(),MOVEFILE_WRITE_THROUGH|(replace?MOVEFILE_REPLACE_EXISTING:0))!=0);
    } catch(...) {
        DeleteFileW(temporary);
        throw;
    }
#endif
    return {{"saved",name}};
}
}
std::wstring presetRequest(const std::filesystem::path& dir,std::string_view request) try {
    const auto result=Json{{"library",handle(dir,parse(request))}}.dump(-1,' ',true);
    return {result.begin(),result.end()};
} catch(...) {
    return L"{\"library\":{\"error\":\"Check the preset file, name or folder permissions.\"}}";
}
} // namespace kman2::vst
