// SPDX-License-Identifier: AGPL-3.0-only
#include "EditorState.h"
#include "dsp/Engine.h"
#include <nlohmann/json.hpp>
#include <stdexcept>
#if defined(__APPLE__)
#include "Codec.h"
#else
#include <windows.h>
#include <wincrypt.h>
#endif

namespace kman2::vst {
namespace {
using Json = nlohmann::json;
constexpr int32 previousEditorTag = 0x324D4B02, followEditorTag = 0x324D4B03;
constexpr int32 colorEditorTag = 0x324D4B04, editorTag = 0x324D4B05;
void require(bool ok) {
    if (!ok) throw std::invalid_argument("Invalid K-Man 2 document");
}
bool same(double a, double b) noexcept {
    return a == b || a == static_cast<double>(static_cast<float>(b)) || std::abs(a-b) < 1e-14;
}
double dbValue(const Json& value) {
    if (value.is_null()) return silenceDb;
    const auto db = value.get<double>();
    require(db >= -96 && db <= 6);
    return db <= -96 ? silenceDb : db;
}
void readCurve(Curve& c, const Json& nodes, double sweep, bool pitch) {
    require(nodes.is_array() && nodes.size() >= 2 && nodes.size() <= Curve::capacity);
    c.count = nodes.size();
    for (size_t i = 0; i < c.count; ++i) {
        const auto& item = nodes.at(i);
        auto& n = c.nodes[i];
        n = {item.at("t").get<double>(), item.at("v").get<double>(),
             item.at("k").get<double>(), item.at("lock").get<bool>()};
        if (n.locked) n.time *= sweep;
        if (item.contains("plane")) {
            const auto& plane = item.at("plane");
            require(plane.at("pitch").get<bool>() == pitch);
            n.space = pitch ? Point::Space::pitch : Point::Space::gain;
            n.logTime = plane.at("time").get<double>();
        }
    }
}
Json writeCurve(const Curve& c, double sweep) {
    Json items = Json::array();
    for (size_t i = 0; i < c.count; ++i) {
        const auto& n = c.nodes[i];
        Json entry{{"t", n.fraction(sweep)}, {"v", n.value}, {"k", n.bend}, {"lock", n.locked}};
        if (n.space != Point::Space::original)
            entry["plane"] = {{"pitch", n.space == Point::Space::pitch}, {"time", n.logTime}};
        items.push_back(std::move(entry));
    }
    return items;
}
std::shared_ptr<const AudioData> readClick(const std::string& base64) {
#if defined(__APPLE__)
    require(!base64.empty() && base64.size() <= 470400);
    auto data = decodeClick(base64);
    require(data && !data->empty() && data->size() <= 88200);
#else
    DWORD bytes = 0;
    require(!base64.empty() && base64.size() <= 470400 &&
            CryptStringToBinaryA(base64.data(), static_cast<DWORD>(base64.size()), CRYPT_STRING_BASE64,
                                 nullptr, &bytes, nullptr, nullptr));
    require(bytes && bytes % sizeof(float) == 0 && bytes <= 88200 * sizeof(float));
    auto data = std::make_shared<AudioData>(bytes / sizeof(float));
    require(CryptStringToBinaryA(base64.data(), static_cast<DWORD>(base64.size()), CRYPT_STRING_BASE64,
                                 reinterpret_cast<BYTE*>(data->data()), &bytes, nullptr, nullptr));
#endif
    for (float sample : *data) require(std::isfinite(sample) && std::abs(sample) <= 64.f);
    return data;
}
} // namespace

Sound readSound(const Json& j) {
    Sound sound;
    sound.preset = j.at("preset").get<int>();
    require(sound.preset >= -1 && sound.preset <= 10);
    sound.name = j.value("name",std::string{});
    require(sound.name.size() <= 512 && (sound.preset >= 0 || !sound.name.empty()));
    sound.modified = j.at("modified").get<bool>();
    auto& p = sound.program.patch;
    p.sweepMs = j.at("sweep").get<double>();
    p.tailMs = j.at("tail").get<double>();
    p.decay = j.at("decay").get<double>();
    p.shape = j.value("shape",0.0);
    p.keytracking = j.value("tracking",false);
    p.rootNote = j.value("reference",60);
    p.polyphony = j.value("poly",false);
    p.midiStop = j.value("stop",false);
    p.mix.drive = j.at("drive").get<double>();
    p.mix.oversampling = j.at("os").get<int>();
    p.mix.synthDb = dbValue(j.at("synth"));
    p.mix.noiseDb = dbValue(j.at("noise"));
    p.mix.clickDb = dbValue(j.at("clickDb"));
    p.noise.timeMs = j.at("noiseMs").get<double>();
    const int type=j.value("noiseType",0);
    require(type>=0 && type<=4);
    p.noise.type=static_cast<NoiseType>(type);
    const int filter=j.value("noiseFilter",0);
    require(filter>=0 && filter<=3);
    p.noise.filter=static_cast<Filter>(filter);
    p.noise.frequencyHz=j.value("noiseHz",kick3Patch.noise.frequencyHz);
    p.noise.resonance=j.value("noiseRes",0.0);
    p.noise.mainEnvelope=j.value("noiseMain",false);
    p.noise.follow=j.value("noiseFollow",false);
    readCurve(p.pitch, j.at("pitch"), p.sweepMs, true);
    readCurve(p.amp, j.at("amp"), p.sweepMs, false);
    sound.offset = j.at("offset").get<double>();
    require(p.valid() && p.sweepMs <= 1000 && p.tailMs <= 1000 && sound.offset >= -100 && sound.offset <= 300);
    if (!j.at("click").is_null()) {
        const auto& c = j.at("click");
        sound.filename = c.at("name").get<std::string>();
        require(sound.filename.size() <= 1024);
        sound.click = readClick(c.at("pcm").get<std::string>());
    }
    return sound;
}
Json writeSound(const Sound& s) {
    const auto& p = s.program.patch;
    Json j{{"preset", s.preset}, {"name",s.name}, {"shape",p.shape}, {"tracking",p.keytracking},
           {"reference",p.rootNote}, {"poly",p.polyphony}, {"stop",p.midiStop}, {"modified", s.modified}, {"sweep", p.sweepMs},
           {"tail", p.tailMs}, {"decay", p.decay}, {"drive", p.mix.drive},
           {"synth", p.mix.synthDb}, {"noise", p.mix.noiseDb}, {"clickDb", p.mix.clickDb},
           {"noiseMs", p.noise.timeMs}, {"noiseType", static_cast<int>(p.noise.type)}, {"os", p.mix.oversampling}, {"offset", s.offset},
           {"noiseFilter",static_cast<int>(p.noise.filter)}, {"noiseHz",p.noise.frequencyHz},
           {"noiseRes",p.noise.resonance}, {"noiseMain",p.noise.mainEnvelope}, {"noiseFollow",p.noise.follow},
           {"pitch", writeCurve(p.pitch, p.sweepMs)}, {"amp", writeCurve(p.amp, p.sweepMs)}, {"click", nullptr}};
    if (s.click) j["click"] = {{"name", s.filename}, {"pcm", encodeSamples(*s.click)}};
    return j;
}

std::string encodeSamples(std::span<const float> data) {
#if defined(__APPLE__)
    return encodePCM(data);
#else
    DWORD size = 0;
    const auto* bytes = reinterpret_cast<const BYTE*>(data.data());
    const auto length = static_cast<DWORD>(data.size_bytes());
    constexpr DWORD flags = CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF;
    require(CryptBinaryToStringA(bytes, length, flags, nullptr, &size));
    std::string result(size, '\0');
    require(CryptBinaryToStringA(bytes, length, flags, result.data(), &size));
    result.resize(size);
    return result;
#endif
}

Values Program::linked() const noexcept {
    Values v{};
    for (ParamID id = 0; id < count; ++id) v[id] = kick3Controls[id].norm();
    const auto put = [&](Id id, double value) {
        const auto& c = controls[id];
        const double n = std::clamp((value - c.lo) / (c.hi - c.lo), 0.0, 1.0);
        v[id] = std::abs(n-c.norm()) < 1.e-13 ? c.norm() : n;
    };
    put(startHz, patch.pitch.nodes[0].value);
    put(endHz, patch.pitch.nodes[patch.pitch.count-1].value);
    // Keep the original normalized values for the calibrated Float32 patch.
    // The first unrelated edit in a saved project must leave Sweep and Synth alone.
    if (patch.sweepMs != kick3Patch.sweepMs) put(sweepMs, patch.sweepMs);
    put(tailMs, patch.tailMs);
    put(decay, patch.decay*100);
    put(shape,patch.shape);
    put(tracking,patch.keytracking);
    put(root,patch.rootNote);
    put(poly,patch.polyphony);
    put(stop,patch.midiStop);
    if (patch.mix.synthDb != kick3Patch.mix.synthDb) put(synthDb, patch.mix.synthDb);
    put(noiseDb, patch.mix.noiseDb);
    put(noiseMs, patch.noise.timeMs);
    put(noiseFilter,static_cast<int>(patch.noise.filter));
    put(cutoffHz,patch.noise.frequencyHz);
    put(resonance,patch.noise.resonance);
    put(mainEnv,patch.noise.mainEnvelope);
    put(noiseFollow,patch.noise.follow);
    put(noiseType,static_cast<int>(patch.noise.type));
    put(drive, patch.mix.drive);
    put(oversampling, std::log2(patch.mix.oversampling));
    const auto& first = patch.pitch.nodes[0];
    if (patch.pitch.count == 2 && first.space == Point::Space::original &&
        first.bend != kick3Patch.pitch.nodes[0].bend)
        put(curve, (first.bend * 48000.0 / clockHz - 36.0) / 1080.0);
    return v;
}

Patch Program::resolve(const Values& v) const noexcept {
    auto out = decode(v);
    const auto link = linked();
    const auto keep = [&](Id id) { return same(v[id], link[id]); };
    const auto start = out.pitch.nodes[0].value, end = out.pitch.nodes[1].value;
    const auto bend = out.pitch.nodes[0].bend;
    out.pitch = patch.pitch;
    out.amp = patch.amp;
    out.click = patch.click;
    out.mix.clickDb = patch.mix.clickDb;
    if (!keep(startHz)) out.pitch.nodes[0].value = start;
    if (!keep(endHz)) out.pitch.nodes[out.pitch.count-1].value = end;
    if (!keep(curve) && out.pitch.count == 2) {
        auto& first = out.pitch.nodes[0];
        first.bend = bend;
        first.space = Point::Space::original;
        first.logTime = 0;
    }
    if (keep(sweepMs) || !out.pitch.valid(out.sweepMs,1,20000) || !out.amp.valid(out.sweepMs,0,4))
        out.sweepMs = patch.sweepMs;
    if (keep(tailMs)) out.tailMs = patch.tailMs;
    if (keep(decay)) out.decay = patch.decay;
    if (keep(shape)) out.shape = patch.shape;
    if (keep(synthDb)) out.mix.synthDb = patch.mix.synthDb;
    if (keep(noiseDb)) out.mix.noiseDb = patch.mix.noiseDb;
    if (keep(noiseMs)) out.noise.timeMs = patch.noise.timeMs;
    if (keep(cutoffHz)) out.noise.frequencyHz = patch.noise.frequencyHz;
    if (keep(resonance)) out.noise.resonance = patch.noise.resonance;
    if (keep(drive)) out.mix.drive = patch.mix.drive;
    return out;
}

std::shared_ptr<const AudioData> Sound::prepare(double rate) const {
    if (!click || (rate == clockHz && offset == 0)) return click;
    ClickOptions opt;
    opt.offsetMs = offset;
    return std::make_shared<AudioData>(prepareClick(*click, clockHz, rate, opt));
}

std::string Bank::dump() const {
    return Json{{"slot", slot},{"voices", Json::array({writeSound(sounds[0]),writeSound(sounds[1])})}}.dump();
}
Bank Bank::parse(std::string_view text) {
    require(!text.empty() && text.size() <= maxDocument);
    const auto j = Json::parse(text, [](int depth, Json::parse_event_t, Json&) {
        require(depth < 12);
        return true;
    });
    Bank bank;
    bank.slot = j.at("slot").get<int>();
    const auto& voices = j.at("voices");
    require((bank.slot==0 || bank.slot==1) && voices.is_array() && voices.size()==2);
    for (int i=0; i<2; ++i) bank.sounds[i] = readSound(voices.at(i));
    return bank;
}

bool restore(IBStream* stream, Values& v, Bank& bank) noexcept try {
    if (!stream) return false;
    IBStreamer reader(stream, kLittleEndian);
    int32 tag{};
    if (!reader.readInt32(tag) || (tag!=stateTag && tag!=previousEditorTag && tag!=followEditorTag && tag!=colorEditorTag && tag!=editorTag)) return false;
    const ParamID savedCount = tag>=colorEditorTag ? count : tag==followEditorTag ? noiseType : noiseFollow;
    for (ParamID i=0;i<count;++i) {
        v[i]=controls[i].norm();
        if (i>=savedCount) continue;
        if (!reader.readDouble(v[i]) || !(v[i]>=0 && v[i]<=1)) return false;
    }
    if (tag==stateTag) {
        bank={};
        for (auto& sound : bank.sounds) {
            sound.preset=0;
            sound.name.clear();
            sound.program.patch=kick3Patch;
            sound.program.patch.mix.clickDb=-12;
        }
        bank.active().program.patch=decode(v);
        return true;
    }
    int32 size{};
    if (!reader.readInt32(size) || size <= 0 || size > static_cast<int32>(maxDocument)) return false;
    std::string data(static_cast<size_t>(size), '\0');
    if (reader.readRaw(data.data(),size) != size) return false;
    bank = Bank::parse(data);
    // Until 0.4 these five parameters belonged to the host, shared by A/B.
    if (tag!=editorTag) {
        const auto old=decode(v);
        for (auto& s:bank.sounds) {
            auto& p=s.program.patch;
            p.shape=old.shape;
            p.keytracking=old.keytracking;
            p.rootNote=old.rootNote;
            p.midiStop=old.midiStop;
            p.polyphony=old.polyphony;
        }
    }
    // Older projects had one global filter and Main Env for both slots.
    if (tag==previousEditorTag) {
        const auto old=decode(v).noise;
        for (auto& s:bank.sounds) {
            const auto time=s.program.patch.noise.timeMs;
            s.program.patch.noise=old;
            s.program.patch.noise.timeMs=time;
        }
    }
    return true;
} catch (...) { return false; }

bool save(IBStream* stream, const Values& v, const Bank& bank) noexcept try {
    if (!stream) return false;
    const auto doc = bank.dump();
    if (doc.size() > maxDocument) return false;
    IBStreamer writer(stream,kLittleEndian);
    if (!writer.writeInt32(editorTag)) return false;
    for (auto n : v) if (!writer.writeDouble(n)) return false;
    const auto size = static_cast<int32>(doc.size());
    return writer.writeInt32(size) && writer.writeRaw(const_cast<char*>(doc.data()),size)==size;
} catch (...) { return false; }

AudioData renderHit(const Sound& s, const Values& values, double rate, int note, bool noiseOnly) {
    auto p = s.program.resolve(values);
    if (noiseOnly) {
        p.mix.synthDb=silenceDb;
        p.mix.drive=0;
        p.click={};
    }
    auto click = noiseOnly?nullptr:s.prepare(rate);
    if (click) p.click = *click;
    auto engine = std::make_unique<Engine>(rate);
    require(engine->setPatch(p));
    engine->trigger(note);
    AudioData result;
    std::array<float,256> block{};
    while (!engine->idle() && result.size() < rate*6) {
        engine->process(block);
        result.insert(result.end(),block.begin(),block.end());
    }
    const auto nominal = std::max(p.click.size(), static_cast<size_t>(std::ceil((p.sweepMs+p.tailMs)*rate/1000)));
    while (result.size()>nominal && std::abs(result.back())<1.e-8f) result.pop_back();
    result.resize(std::max(result.size(),nominal),0);
    return result;
}
} // namespace kman2::vst
