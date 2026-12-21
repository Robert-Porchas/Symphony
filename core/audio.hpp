#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace symphony {

inline constexpr std::size_t kAudioBands = 48;
inline constexpr std::size_t kAudioWindow = 1024;
inline constexpr std::size_t kAudioHop = kAudioWindow / 2;
inline constexpr int kSampleRate = 32000;

struct AudioFeatures {
    // Smoothed, display-normalized values in [0, 1], from low to high frequency.
    std::array<float, kAudioBands> bands{};
    float bass{};
    float mid{};
    float treble{};
    float rms{};   // DC-removed PCM RMS, relative to digital full scale.
    float peak{};  // DC-removed PCM peak, relative to digital full scale.
    float energy{};
    float onset{};
    float beat_strength{};  // Unclipped excess flux held until the next beat.
    bool silence{true};
    std::uint32_t sequence{};
    std::uint32_t beat_sequence{};  // Increases once per beat, until unsigned wrap.
    std::uint64_t timestamp_us{};  // End of the latest PCM hop.
};

class Analyzer {
public:
    bool init(int sample_rate = kSampleRate);

    // Call after a capture discontinuity so no FFT window straddles the gap.
    void discard_overlap() { has_half_window_ = false; }

    // Pass one contiguous mono hop. The first complete window needs two hops.
    bool process(const std::int16_t* pcm, std::uint64_t timestamp_us, AudioFeatures& out);

private:
    struct Band {
        std::uint16_t begin{};
        std::uint16_t end{};
        float center_bin{};
    };

    bool transform();
    float band_amplitude(const Band& band) const;

    std::array<std::int16_t, kAudioWindow> pcm_{};
    std::array<float, kAudioWindow> window_{};
    alignas(16) std::array<float, 2 * kAudioWindow> fft_{};
    std::array<float, 1 + kAudioWindow / 2> power_{};
#ifndef ESP_PLATFORM
    std::array<float, kAudioWindow> twiddle_{};
#endif
    std::array<Band, kAudioBands> bands_{};
    std::array<float, kAudioBands> previous_bands_{};
    AudioFeatures features_{};
    float magnitude_scale_{};
    float range_scale_{};
    float previous_bass_{};
    float previous_energy_{};
    float noise_floor_{};
    float gain_reference_{};
    float flux_average_{};
    float attack_{};
    float release_{};
    float noise_attack_{};
    float noise_release_{};
    float gain_attack_{};
    float gain_release_{};
    float flux_smoothing_{};
    std::uint16_t bass_end_{};
    std::uint16_t mid_end_{};
    std::uint16_t treble_end_{};
    unsigned beat_hold_hops_{};
    unsigned beat_cooldown_{};
    bool ready_{};
    bool has_half_window_{};
};

}  // namespace symphony
