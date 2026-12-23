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

void VisualizerEngine::render(Canvas& canvas, const AudioFeatures& audio, float dt,
                              float sensitivity) {
    sensitivity = std::clamp(sensitivity, 0.0F, 4.0F);
    // Boost quiet features more than loud ones so peaks keep their definition.
    const auto adjust = [sensitivity](float value) {
        return sensitivity <= 1.0F ? value * sensitivity
            : value * sensitivity / (1.0F + (sensitivity - 1.0F) * value);
    };
    dt = std::clamp(dt, 0.0F, 0.25F);
    float strike = 0.0F;
    if (audio.beat_sequence != last_beat_) {
        last_beat_ = audio.beat_sequence;
        if (!audio.silence) {
            strike = audio.beat_strength;
            beat_.trigger(adjust(0.55F + 0.45F * visual::level(audio.onset)));
        }
    }
    time_ += dt;
    AudioFeatures response = audio;
    if (sensitivity != 1.0F) {
        for (auto& band : response.bands) band = adjust(band);
        response.bass = adjust(audio.bass);
        response.mid = adjust(audio.mid);
        response.treble = adjust(audio.treble);
        response.energy = adjust(audio.energy);
    }
    const Frame frame{canvas, response, dt, beat_.advance(dt), strike, sensitivity, time_, quality_};
    std::visit([&](auto& mode) { mode.draw(frame); }, mode_);
}

}  // namespace symphony
