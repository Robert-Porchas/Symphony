#include "visualizer.hpp"

#include <algorithm>

namespace symphony {

const std::array<VisualizerEngine::ModeDefinition, VisualizerEngine::mode_count()>
    VisualizerEngine::definitions_{{
        {"Spectrum Bars", [](Modes& mode) { mode.emplace<Spectrum>(Spectrum{}); }},
        {"Geometric Kaleidoscope", [](Modes& mode) { mode.emplace<Kaleidoscope>(Kaleidoscope{}); }},
        {"Radial Spectrum", [](Modes& mode) { mode.emplace<Radial>(Radial{}); }},
        {"Flowing Aurora", [](Modes& mode) { mode.emplace<Aurora>(Aurora{}); }},
        {"Morphing Shapes", [](Modes& mode) { mode.emplace<Morphing>(Morphing{}); }},
    }};

const char* VisualizerEngine::mode_name(int index) {
    return index >= 0 && index < mode_count() ? definitions_[index].name : nullptr;
}

bool VisualizerEngine::activate(int index) {
    if (index < 0 || index >= mode_count()) {
        return false;
    }
    if (index != active_mode()) {
        definitions_[index].reset(mode_);
        time_ = 0.0;
    }
    return true;
}

int VisualizerEngine::navigate(int direction) {
    const int index = (active_mode() + direction % mode_count() + mode_count()) % mode_count();
    activate(index);
    return index;
}

void VisualizerEngine::render(Canvas& canvas, const AudioFeatures& audio, float dt) {
    dt = std::clamp(dt, 0.0F, 0.25F);
    float strike = 0.0F;
    if (audio.beat_sequence != last_beat_) {
        last_beat_ = audio.beat_sequence;
        if (!audio.silence) {
            // A newer hop may already have replaced the onset snapshot.
            // Keep some sustained energy in the traveling wave in that case.
            strike = 0.36F + 0.64F * visual::level(std::max(audio.onset, audio.energy));
            beat_.trigger(0.55F + 0.45F * visual::level(audio.onset));
        }
    }
    time_ += dt;
    const Frame frame{canvas, audio, dt, beat_.advance(dt), strike, time_, quality_};
    std::visit([&](auto& mode) { mode.draw(frame); }, mode_);
}

}  // namespace symphony
