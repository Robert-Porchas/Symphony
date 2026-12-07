#include "synthetic.hpp"

#include <algorithm>
#include <cmath>

namespace symphony {

SyntheticSource::SyntheticSource(int sample_rate, Scenario scenario)
    : sample_rate_(std::clamp(sample_rate, 8000, 96000)),
      sample_period_(1.0f / sample_rate_),
      scenario_(scenario),
      beat_samples_(sample_rate_ / 2),
      kick_decay_(std::exp(-sample_period_ / 0.09f)),
      hat_decay_(std::exp(-sample_period_ / 0.035f)) {
    constexpr float tau = 6.28318530718f;
    for (std::size_t i = 0; i < kWaveSize; ++i) {
        wave_[i] = std::sin(tau * static_cast<float>(i) / kWaveSize);
    }
    wave_.back() = wave_.front();
    set_scenario(scenario);
}

void SyntheticSource::set_scenario(Scenario scenario) {
    scenario_ = scenario;
    sample_ = 0;
    random_ = 0x5bd1e995U;
    phase_.fill(0.0f);
    beat_position_ = 0;
    beat_ = 0;
    kick_envelope_ = 0.0f;
    hat_envelope_ = 0.0f;
}

void SyntheticSource::set_tone(float hertz, float amplitude) {
    tone_hz_ = std::clamp(hertz, 1.0f, sample_rate_ * 0.49f);
    tone_amplitude_ = std::clamp(amplitude, 0.0f, 1.0f);
}

float SyntheticSource::sine(float phase) const {
    const float position = phase * kWaveSize;
    const auto index = static_cast<std::size_t>(position);
    return wave_[index] + (wave_[index + 1] - wave_[index]) * (position - index);
}

float SyntheticSource::oscillator(std::size_t voice, float hertz) {
    const float value = sine(phase_[voice]);
    phase_[voice] += hertz * sample_period_;
    if (phase_[voice] >= 1.0f) {
        phase_[voice] -= 1.0f;
    }
    return value;
}

float SyntheticSource::noise() {
    random_ ^= random_ << 13;
    random_ ^= random_ >> 17;
    random_ ^= random_ << 5;
    return (static_cast<int>(random_ >> 16) - 32768) * (1.0f / 32768.0f);
}

float SyntheticSource::next() {
    switch (scenario_) {
    case Scenario::Silence:
        return 0.0f;
    case Scenario::Tone:
        return tone_amplitude_ * oscillator(0, tone_hz_);
    case Scenario::CombinedTones:
        return 0.23f * oscillator(0, 125.0f) + 0.14f * oscillator(1, 1000.0f) +
               0.09f * oscillator(2, std::min(5000.0f, sample_rate_ * 0.4f));
    case Scenario::Sweep: {
        const auto period = 4U * sample_rate_;
        const float progress = static_cast<float>(sample_ % period) / period;
        const float sweep = sample_rate_ * 0.36f - 55.0f;
        return 0.25f * oscillator(0, 55.0f + sweep * progress * progress);
    }
    case Scenario::BackgroundNoise:
        return 0.004f * noise();
    case Scenario::AmplitudeStep:
        return (sample_ < static_cast<unsigned>(sample_rate_) ? 0.004f : 0.40f) * oscillator(0, 1000.0f);
    case Scenario::SustainedLoud:
        return 0.94f * oscillator(0, 1000.0f);
    case Scenario::BassPulses:
    case Scenario::Percussion:
    case Scenario::Demo:
        break;
    }

    if (beat_position_ == 0) {
        kick_envelope_ = 1.0f;
    }
    if (beat_position_ == 0 || beat_position_ == beat_samples_ / 2) {
        hat_envelope_ = 1.0f;
    }
    kick_envelope_ *= kick_decay_;
    hat_envelope_ *= hat_decay_;
    const float kick = kick_envelope_ * oscillator(0, 52.0f + 105.0f * kick_envelope_);
    float output = 0.0f;
    if (scenario_ == Scenario::BassPulses) {
        output = 0.62f * kick;
    } else {
        const float hat = hat_envelope_ * noise();
        if (scenario_ == Scenario::Percussion) {
            output = 0.36f * kick + 0.44f * hat;
        } else {
            constexpr std::array<float, 8> pitches{196.0f, 220.0f, 174.61f, 164.81f,
                                                    196.0f, 261.63f, 220.0f, 174.61f};
            const float note = pitches[(beat_ / 2) % pitches.size()];
            const float chord = 0.07f * oscillator(1, note) + 0.05f * oscillator(2, note * 1.5f) +
                                0.04f * oscillator(3, note * 4.0f);
            output = 0.44f * kick + 0.25f * hat + chord;
        }
    }
    if (++beat_position_ == beat_samples_) {
        beat_position_ = 0;
        ++beat_;
    }
    return output;
}

void SyntheticSource::fill(std::int16_t* pcm, std::size_t count) {
    for (std::size_t i = 0; i < count; ++i) {
        const float amplitude = std::clamp(next(), -1.0f, 1.0f);
        pcm[i] = static_cast<std::int16_t>(amplitude * 32767.0f);
        ++sample_;
    }
}

}  // namespace symphony
