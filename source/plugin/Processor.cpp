// SPDX-License-Identifier: AGPL-3.0-only
#include "EditorState.h"
#include "Ids.h"
#include "dsp/Engine.h"
#include "public.sdk/source/vst/vstaudioeffect.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include <atomic>
#include <limits>
#include <mutex>
#include <cstring>

namespace kman2::vst {
namespace {
constexpr int32 never = std::numeric_limits<int32>::max();

struct Automation {
    IParamValueQueue* queue = nullptr;
    int32 index = 0, offset = never;
    ParamValue value = 0;
    void advance() {
        while (queue && index < queue->getPointCount()) {
            if (queue->getPoint(index++, offset, value) == kResultTrue && std::isfinite(value))
                return;
        }
        offset = never;
    }
};
}

class Processor final : public AudioEffect {
public:
    Processor() {
        setControllerClass(controllerId);
        for (ParamID id = 0; id < count; ++id) {
            audioValues_[id] = controls[id].norm();
            values_[id].store(audioValues_[id]);
        }
    }

    tresult PLUGIN_API initialize(FUnknown* context) override {
        const auto result = AudioEffect::initialize(context);
        if (result != kResultOk) return result;
        addEventInput(STR16("MIDI In"), 16);
        addAudioOutput(STR16("Stereo Out"), SpeakerArr::kStereo);
        return kResultOk;
    }
    tresult PLUGIN_API setBusArrangements(SpeakerArrangement*, int32 ins,
                                         SpeakerArrangement* outs, int32 n) override {
        return !ins && n == 1 && outs && *outs == SpeakerArr::kStereo ? kResultTrue : kResultFalse;
    }
    tresult PLUGIN_API canProcessSampleSize(int32 size) override {
        return size == kSample32 ? kResultTrue : kResultFalse;
    }
    tresult PLUGIN_API setupProcessing(ProcessSetup& s) override {
        if (s.symbolicSampleSize != kSample32 || !(s.sampleRate >= 32000 && s.sampleRate <= 384000))
            return kResultFalse;
        try {
            std::lock_guard lock(documentLock_);
            synth_.prepare(s.sampleRate);
            rate_.store(s.sampleRate);
            publish(bank_);
        }
        catch (...) { return kResultFalse; }
        return AudioEffect::setupProcessing(s);
    }
    tresult PLUGIN_API setActive(TBool active) override {
        synth_.reset();
        adopt();
        refresh();
        return AudioEffect::setActive(active);
    }
    tresult PLUGIN_API setProcessing(TBool processing) override {
        if (!processing) synth_.reset();
        return kResultOk;
    }
    uint32 PLUGIN_API getTailSamples() override {
        return static_cast<uint32>(2.3 * synth_.rate() + 4096);
    }

    tresult PLUGIN_API setState(IBStream* stream) override try {
        Values v{};
        Bank bank;
        if (!restore(stream, v, bank)) return kResultFalse;
        std::lock_guard lock(documentLock_);
        publish(bank, &v, -1);
        bank_ = std::move(bank);
        return kResultOk;
    } catch (...) { return kResultFalse; }
    tresult PLUGIN_API getState(IBStream* stream) override {
        std::lock_guard lock(documentLock_);
        Values v{};
        for (ParamID i=0;i<count;++i) v[i]=values_[i].load();
        return save(stream,v,bank_)?kResultOk:kResultFalse;
    }

    tresult PLUGIN_API notify(IMessage* message) override try {
        if (!message || !message->getMessageID()) return kInvalidArgument;
        const std::string_view id(message->getMessageID());
        if (id == previewMessage) {
            preview_.store(true);
            return kResultOk;
        }
        if (id == queryMessage) {
            auto answer = owned(allocateMessage());
            if (!answer) return kResultFalse;
            answer->setMessageID(statusMessage);
            answer->getAttributes()->setFloat("rate",rate_.load());
            answer->getAttributes()->setInt("note",lastNote_.load());
            return sendMessage(answer);
        }
        if (id != editMessage) return AudioEffect::notify(message);
        const void* bytes = nullptr;
        uint32 length{};
        int64 changed = 0;
        auto* attrs = message->getAttributes();
        if (!attrs || attrs->getBinary("bank",bytes,length)!=kResultOk || !bytes ||
            length > maxDocument || attrs->getInt("changes",changed)!=kResultOk) return kInvalidArgument;
        auto bank = Bank::parse({static_cast<const char*>(bytes),length});
        const auto v = bank.active().program.linked();
        std::lock_guard lock(documentLock_);
        publish(bank,&v,changed);
        bank_ = std::move(bank);
        return kResultOk;
    } catch (...) { return kResultFalse; }

    tresult PLUGIN_API process(ProcessData& data) override {
        if (data.numSamples < 0 || data.symbolicSampleSize != kSample32) return kResultFalse;
        bool dirty = adopt();
        std::array<Automation, count> lanes{};
        if (auto* in = data.inputParameterChanges) {
            for (int32 i = 0; i < in->getParameterCount(); ++i) {
                auto* q = in->getParameterData(i);
                if (!q || q->getParameterId() >= count) continue;
                auto& a = lanes[q->getParameterId()];
                a.queue = q;
                a.advance();
            }
        }

        float** audio = nullptr;
        if (data.numOutputs > 0 && data.outputs && data.outputs[0].numChannels == 2) {
            audio = data.outputs[0].channelBuffers32;
            data.outputs[0].silenceFlags = 0;
        }
        const bool writing = audio && audio[0] && audio[1] && data.numSamples > 0;
        Steinberg::Vst::Event event{};
        int32 eventIndex = 0;
        const auto nextEvent = [&]() -> int32 {
            auto* in = data.inputEvents;
            while (in && eventIndex < in->getEventCount()) {
                if (in->getEvent(eventIndex++, event) == kResultTrue)
                    return std::max<int32>(0, event.sampleOffset);
            }
            return never;
        };
        int32 eventOffset = nextEvent();
        int32 position = 0;
        do {
            int32 boundary = data.numSamples;
            for (ParamID id = 0; id < count; ++id) {
                auto& a = lanes[id];
                while (a.offset != never && (!writing || a.offset <= position)) {
                    audioValues_[id]=std::clamp(a.value,0.0,1.0);
                    values_[id].store(audioValues_[id], std::memory_order_relaxed);
                    dirty = true;
                    a.advance();
                }
                boundary = std::min(boundary, a.offset);
            }
            if (dirty) { refresh(); dirty = false; }
            if (!writing) return kResultOk;
            if (position == 0 && preview_.exchange(false)) {
                const int note = lastNote_.load();
                synth_.trigger(note < 0 ? synth_.patch().rootNote : note);
            }
            // Host automation at the same sample as MIDI applies to this attack.
            while (eventOffset <= position) {
                if (event.type == Steinberg::Vst::Event::kNoteOnEvent) {
                    if (event.noteOn.velocity > 0) {
                        synth_.trigger(event.noteOn.pitch);
                        if (event.noteOn.pitch >= 0 && event.noteOn.pitch <= 127)
                            lastNote_.store(event.noteOn.pitch);
                    }
                    else synth_.noteOff(event.noteOn.pitch);
                } else if (event.type == Steinberg::Vst::Event::kNoteOffEvent) {
                    synth_.noteOff(event.noteOff.pitch);
                }
                eventOffset = nextEvent();
            }
            boundary = std::min(boundary, eventOffset);
            synth_.process({audio[0] + position, static_cast<std::size_t>(boundary - position)});
            position = boundary;
        } while (position < data.numSamples);
        std::copy_n(audio[0], data.numSamples, audio[1]);
        frames_.fetch_add(static_cast<uint64_t>(data.numSamples));
        return kResultOk;
    }

private:
    struct Packet {
        Program program;
        std::shared_ptr<const AudioData> click;
        Values controls{};
        std::array<uint64_t,count> versions{};
        std::atomic<uint64_t> retireAt{UINT64_MAX};
    };
    // Producer owns all storage. A hit can keep the old click span after a
    // preset change, so release it only after its longest possible playback.
    void publish(const Bank& bank, const Values* updated=nullptr, int64 mask=0) {
        const auto& sound = bank.active();
        auto item = std::make_unique<Packet>();
        item->program = sound.program;
        item->click = sound.prepare(rate_.load());
        if (item->click) item->program.patch.click = *item->click;
        held_.push_back(std::move(item));
        auto* next=held_.back().get();
        // Per-parameter versions survive skipped intermediate drag positions.
        // A host lane untouched by the editor keeps its sample-accurate value.
        for (ParamID i=0;i<count;++i) {
            if (updated && (mask & (int64{1}<<i))) {
                ++published_[i];
                values_[i].store((*updated)[i]);
            }
            next->controls[i]=values_[i].load();
        }
        next->versions=published_;
        auto* unused = pending_.exchange(next);
        const auto now = frames_.load();
        std::erase_if(held_,[&](const auto& entry) {
            return entry.get() == unused || entry->retireAt.load() <= now;
        });
    }
    bool adopt() noexcept {
        auto* item = pending_.exchange(nullptr);
        if (!item) return false;
        for (ParamID i=0;i<count;++i)
            if (item->versions[i]!=applied_[i]) {
                audioValues_[i]=item->controls[i];
                applied_[i]=item->versions[i];
            }
        if (active_) active_->retireAt.store(frames_.load()+active_->program.patch.click.size()+1);
        active_ = item;
        return true;
    }
    void refresh() noexcept {
        synth_.setPatch(active_ ? active_->program.resolve(audioValues_) : Program{}.resolve(audioValues_));
    }
    std::mutex documentLock_;
    Bank bank_;
    std::vector<std::unique_ptr<Packet>> held_;
    std::atomic<Packet*> pending_{nullptr};
    Packet* active_ = nullptr;
    std::atomic<uint64_t> frames_{0};
    std::atomic<double> rate_{clockHz};
    std::atomic<int> lastNote_{-1};
    std::atomic<bool> preview_{false};
    Engine synth_;
    std::array<std::atomic<double>, count> values_{};
    Values audioValues_{};
    std::array<uint64_t,count> published_{}, applied_{};
};
FUnknown* createProcessor(void*) { return static_cast<IAudioProcessor*>(new Processor); }
} // namespace kman2::vst
