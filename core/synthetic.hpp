#pragma once

#include "audio.hpp"

namespace symphony {

class SyntheticSource {
public:
    enum class Scenario {
        Demo,
        Silence,
        Tone,
        CombinedTones,
        Sweep,
        BassPulses,
        Percussion,
        BackgroundNoise,
        AmplitudeStep,
        SustainedLoud,
    };

    explicit SyntheticSource(int sample_rate = kSampleRate, Scenario scenario = Scenario::Demo);
    void set_scenario(Scenario scenario);
    void set_tone(float hertz, float amplitude);
    void fill(std::int16_t* pcm, std::size_t count);

private:
    float next();
    float sine(float phase) const;
    float oscillator(std::size_t voice, float hertz);
    float noise();

    static constexpr std::size_t kWaveSize = 512;
    std::array<float, kWaveSize + 1> wave_{};
    std::array<float, 4> phase_{};
    int sample_rate_;
    float sample_period_;
    std::uint64_t sample_{};
    std::uint32_t random_{};
    Scenario scenario_;
    float tone_hz_{1000.0f};
    float tone_amplitude_{0.25f};
    unsigned beat_samples_{};
    unsigned beat_position_{};
    unsigned beat_{};
    float kick_envelope_{};
    float hat_envelope_{};
    float kick_decay_;
    float hat_decay_;
};

}  // namespace symphony
