#pragma once

#include "visual_detail.hpp"

namespace symphony::visual {

struct PulseSettings {
    float sensitivity;
    float contrast;       // Required multiple of recent mean beat strength.
    float adaptation;     // Weight of each new beat, including rejected ones.
    float minimum;
    float cooldown;       // Seconds between launches.
    float attack;         // Seconds ahead of the crest at each sample.
    float release;        // Seconds behind the crest.
    float crossing;       // Seconds from origin to endpoint.
    float maximum;
};

inline constexpr PulseSettings kAuroraPulse{
    1.0F, 1.75F, 0.18F, 0.62F, 0.60F, 0.14F, 0.17F, 0.95F, 1.0F};
inline constexpr PulseSettings kMorphPulse{
    1.0F, 1.85F, 0.16F, 0.65F, 0.675F, 0.08F, 0.11F, 0.80F, 1.0F};

// A mode owns one traveling crest. Only a newly observed onset can launch
// it. No events are queued while a previous crest travels or fades.
class AccentPulse {
public:
    bool advance(float dt, float strike, const PulseSettings& settings, float sensitivity = 1.0F) {
        cooldown_ = std::max(0.0F, cooldown_ - dt);
        if (strength_ > 0.0F) {
            age_ += dt;
            if (age_ >= settings.crossing + settings.release) {
                strength_ = 0.0F;
            }
        }
        gap_ = std::min(2.0F, gap_ + dt);
        if (strike <= 0.0F) {
            return false;
        }
        // Let a new phrase establish its own level after a pause.
        if (gap_ >= 2.0F) {
            mean_ = 0.0F;
        }
        gap_ = 0.0F;
        const float threshold = std::max(settings.minimum, mean_ * settings.contrast);
        mean_ += settings.adaptation * (strike - mean_);
        const float ratio = sensitivity * settings.sensitivity * strike / threshold;
        if (strength_ > 0.0F || cooldown_ > 0.0F || ratio < 1.0F) {
            return false;
        }
        cooldown_ = settings.cooldown;
        age_ = 0.0F;
        strength_ = settings.maximum * level(0.60F + 0.44F * (ratio - 1.0F));
        return true;
    }

    float sample(float distance, const PulseSettings& settings) const {
        if (strength_ == 0.0F) {
            return 0.0F;
        }
        const float offset = age_ - distance * settings.crossing;
        const float width = offset < 0.0F ? settings.attack : settings.release;
        return strength_ * smoothstep(level(1.0F - std::abs(offset) / width));
    }

private:
    float age_ = 0.0F;
    float cooldown_ = 0.0F;
    float strength_ = 0.0F;
    float gap_ = 0.0F;
    float mean_ = 0.0F;
};

}  // namespace symphony::visual
