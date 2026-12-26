// SPDX-License-Identifier: AGPL-3.0-only
#include "EditorHost.h"
#include "Ids.h"
#include <atomic>
#include <charconv>
#if defined(__APPLE__)
#include <nlohmann/json.hpp>
#endif
#include <stdexcept>

namespace kman2::vst {
class Controller final : public EditorHost {
public:
    IPlugView* PLUGIN_API createView(FIDString name) override {
        return name && std::string_view(name)==ViewType::kEditor ? newView(this) : nullptr;
    }
    tresult PLUGIN_API initialize(FUnknown* context) override {
        const auto result = EditController::initialize(context);
        if (result != kResultOk) return result;
        for (ParamID id = 0; id < count; ++id) {
            const auto& c = controls[id];
            if (id == oversampling || id == noiseFilter || id == noiseType) {
                auto* menu = new StringListParameter(c.title, id);
                if (id == noiseType) {
                    for (auto text : {STR16("Classic"),STR16("White"),STR16("Pink"),STR16("Brown"),STR16("Blue")})
                        menu->appendString(text);
                } else if (id == oversampling) {
                    for (auto text : {STR16("1x"),STR16("2x"),STR16("4x"),STR16("8x")}) menu->appendString(text);
                } else {
                    for (auto text : {STR16("Off"),STR16("Low-pass"),STR16("High-pass"),STR16("Band-pass")})
                        menu->appendString(text);
                }
                menu->getInfo().defaultNormalizedValue = c.norm();
                menu->setNormalized(c.norm());
                parameters.addParameter(menu);
            } else {
                auto* param = new RangeParameter(c.title, id, c.unit, c.lo, c.hi, c.initial, c.steps);
                param->setPrecision(c.decimals);
                parameters.addParameter(param);
            }
        }
        return kResultOk;
    }

    tresult PLUGIN_API setComponentState(IBStream* state) override {
        Values v{};
        Bank restored;
        if (!restore(state, v, restored)) return kResultFalse;
        bank_ = std::move(restored);
        for (ParamID id = 0; id < count; ++id) setParamNormalized(id, v[id]);
        ++revision_;
        return kResultOk;
    }

    tresult PLUGIN_API setParamNormalized(ParamID id, ParamValue n) override {
        if (id >= count || !std::isfinite(n)) return kInvalidArgument;
        const auto old = getParamNormalized(id);
        auto result = EditController::setParamNormalized(id,n);
        if (result==kResultOk && old!=n && static_cast<double>(static_cast<float>(old))!=n)
            ++revision_;
        return result;
    }

    tresult PLUGIN_API notify(IMessage* message) override {
        if (!message || !message->getMessageID()) return kInvalidArgument;
        if (std::string_view(message->getMessageID())!=statusMessage) return EditController::notify(message);
        double sr{};
        int64 note{};
        if (message->getAttributes()->getFloat("rate",sr)==kResultOk && sr>=32000 && sr<=384000 &&
            rate_.exchange(sr)!=sr) ++revision_;
        if (message->getAttributes()->getInt("note",note)==kResultOk && note>=-1 && note<=127 &&
            note_.exchange(static_cast<int>(note))!=note &&
            (getParamNormalized(tracking)>.5 || getParamNormalized(noiseFollow)>.5)) ++revision_;
        return kResultOk;
    }

    void query() override { if (getPeer()) sendMessageID(queryMessage); }
    double rate() const override { return rate_.load(); }
    uint64_t revision() const override { return revision_.load(); }
    void preview() override {
        if (sendMessageID(previewMessage)!=kResultOk)
            throw std::runtime_error("Preview requires an active audio processor.");
    }

    void edit(std::string_view document, bool live) override {
        Bank incoming = Bank::parse(document);
        const auto next = incoming.active().program.linked();
        const auto before = values();
        int64 mask = 0;
        for (ParamID id = 0; id < count; ++id) {
            if (next[id]!=before[id] && static_cast<double>(static_cast<float>(next[id]))!=before[id])
                mask |= int64{1}<<id;
        }
        auto msg = owned(allocateMessage());
        if (!msg || !getPeer()) throw std::runtime_error("Missing VST3 connection.");
        msg->setMessageID(editMessage);
        auto* attrs = msg->getAttributes();
        if (attrs->setBinary("bank",document.data(),static_cast<uint32>(document.size()))!=kResultOk ||
            attrs->setInt("changes",mask)!=kResultOk || sendMessage(msg)!=kResultOk)
            throw std::runtime_error("Processor rejected the patch.");
        bank_=std::move(incoming);
        for (ParamID id=0;id<count;++id) {
            if (!(mask & (int64{1}<<id))) continue;
            if (!editing_[id]) { beginEdit(id); editing_[id]=true; }
            EditController::setParamNormalized(id,next[id]);
            performEdit(id,next[id]);
        }
        if (!live) { finishGesture(); setDirty(true); }
    }
    void finishGesture() override {
        for (ParamID id=0;id<count;++id)
            if (editing_[id]) { editing_[id]=false; endEdit(id); }
    }

    AudioData render() override {
        const auto v = values();
        const auto p = bank_.active().program.resolve(v);
        return renderHit(bank_.active(),v,rate(),note(p));
    }
    std::string snapshot(bool includeBank, bool noiseView) override {
        const auto v = values();
        const auto p = bank_.active().program.resolve(v);
        const auto sr=rate();
        const auto samples=renderHit(bank_.active(),v,sr,note(p));
        float peak=0.f;
        for (auto sample:samples) peak=std::max(peak,std::abs(sample));
        const size_t stride=std::max<size_t>(1,(samples.size()+16383)/16384);
        AudioData scope;
        scope.reserve(samples.size()/stride+1);
        for(size_t i=0;i<samples.size();i+=stride) scope.push_back(samples[i]);
#if defined(__APPLE__)
        // Floating-point to_chars requires macOS 13.3. Keep a round-trip
        // decimal independent of the host locale on macOS 12 as well.
        const auto hz=nlohmann::json(p.endHz(note(p))).dump();
#else
        char hz[64]{};
        std::to_chars(hz,hz+sizeof(hz)-1,p.endHz(note(p)));
#endif
        std::string result="{\"rate\":"+std::to_string(sr)+",\"frames\":"+std::to_string(samples.size())+
            ",\"stride\":"+std::to_string(stride)+",\"peak\":"+std::to_string(peak)+
            ",\"playedEnd\":"+hz+
            ",\"wave\":\""+encodeSamples(scope)+"\"";
        if (noiseView) {
            const auto layer=renderHit(bank_.active(),v,sr,note(p),true);
            scope.clear();
            for(size_t i=0;i<layer.size();i+=stride) scope.push_back(layer[i]);
            result+=",\"noiseWave\":\""+encodeSamples(scope)+"\",\"shape\":"+std::to_string(p.shape)+
                ",\"noteDelta\":"+std::to_string(note(p)-p.rootNote);
        }
        if (includeBank) {
            Bank display=bank_;
            display.active().program.patch=p;
            result+=",\"bank\":"+display.dump();
        }
        return result+"}";
    }
private:
    int note(const Patch& p) const noexcept {
        const int n=note_.load();
        return n<0?p.rootNote:n;
    }
    Values values() {
        Values v{};
        for (ParamID id=0;id<count;++id) v[id]=getParamNormalized(id);
        return v;
    }
    Bank bank_;
    std::array<bool,count> editing_{};
    std::atomic<double> rate_{clockHz};
    std::atomic<int> note_{-1};
    std::atomic<uint64_t> revision_{1};
};

FUnknown* createController(void*) { return static_cast<IEditController*>(new Controller); }
} // namespace kman2::vst
