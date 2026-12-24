// SPDX-License-Identifier: AGPL-3.0-only
#include "dsp/Engine.h"
#include <algorithm>
#include "dsp/WaveFile.h"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace kman2;

int main(int argc, char** argv) try {
    if (argc < 2) {
        std::cerr << "kman2_render OUT.wav [--reference] [--rate HZ] [--drive 0..1] [--os 1|2|4|8] "
                     "[--hits 1..64] [--point75 HZ] [--no-noise]\n";
        return 2;
    }
    int rate = 44100, hits = 1;
    bool referenceLevel = false;
    auto p = Patch::kick3();
    for (int i = 2; i < argc; ++i) {
        const std::string option = argv[i];
        if (option == "--reference") referenceLevel = true;
        else if (option == "--no-noise") p.mix.noiseDb = silenceDb;
        else if (++i >= argc) throw std::invalid_argument("missing value");
        else if (option == "--rate") rate = std::stoi(argv[i]);
        else if (option == "--drive") p.mix.drive = std::stod(argv[i]);
        else if (option == "--os") p.mix.oversampling = std::stoi(argv[i]);
        else if (option == "--hits") hits = std::stoi(argv[i]);
        else if (option == "--point75") {
            if (!p.pitch.insert(75.0, p.sweepMs)) throw std::invalid_argument("duplicate point");
            p.pitch.nodes[1].value = std::stod(argv[i]);
        } else throw std::invalid_argument(option);
    }
    Engine engine(rate);
    if (!engine.setPatch(p) || hits < 1 || hits > 64) throw std::invalid_argument("invalid settings");
    const int stride = static_cast<int>(std::round(rate * 0.3)); // 200 BPM
    const int length = hits == 1 ? ((rate + 255) / 256) * 256 : hits * stride;
    std::vector<float> output(length);
    for (int i = 0; i < hits; ++i) {
        engine.trigger(48, referenceLevel ? 91.0f / 127.0f : 1.0f);
        engine.process(std::span(output).subspan(i * stride, hits == 1 ? length : stride));
    }
    if (!engine.idle()) throw std::runtime_error("incomplete tail");
    wave(argv[1], output, rate);
    const auto probe = Body::inspect(p, 48, 75.0);
    std::cout << rate << " Hz | " << length << " frames | 75 ms: " << probe.hz
              << " Hz, " << probe.phaseDegrees << " degrees\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
