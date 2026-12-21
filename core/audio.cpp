#include "audio.hpp"

#include <algorithm>
#include <cmath>

#ifdef ESP_PLATFORM
#include "dsps_fft2r.h"
#endif

namespace symphony {
namespace {

constexpr float kTau = 6.28318530718f;
constexpr float kPcmScale = 1.0f / 32768.0f;
constexpr float kMinNoise = 0.00065f;
constexpr float kMaxLearnedNoise = 0.008f;
constexpr float kMinGainReference = 0.025f;

float easing(float hop_seconds, float time_constant) {
    return 1.0f - std::exp(-hop_seconds / time_constant);
}

float approach(float current, float target, float attack, float release) {
    return current + (target - current) * (target > current ? attack : release);
}

float compress(float magnitude, float knee) {
    return magnitude / (magnitude + knee);
}

}  // namespace

bool Analyzer::init(int sample_rate) {
    if (sample_rate < 8000 || sample_rate > 96000) {
        return false;
    }

#ifdef ESP_PLATFORM
    // ESP-DSP owns this process-wide twiddle table, initialized before capture.
    if (dsps_fft2r_init_fc32(nullptr, kAudioWindow) != ESP_OK) {
        return false;
    }
#else
    for (std::size_t bin = 0; bin < kAudioWindow / 2; ++bin) {
        const float angle = -kTau * static_cast<float>(bin) / kAudioWindow;
        twiddle_[2 * bin] = std::cos(angle);
        twiddle_[2 * bin + 1] = std::sin(angle);
    }
#endif

    float window_sum = 0.0f;
    float window_power = 0.0f;
    for (std::size_t i = 0; i < kAudioWindow; ++i) {
        const float value = 0.5f - 0.5f * std::cos(kTau * static_cast<float>(i) / (kAudioWindow - 1));
        window_[i] = value;
        window_sum += value;
        window_power += value * value;
    }
    magnitude_scale_ = 2.0f / window_sum;
    range_scale_ = std::sqrt(2.0f / (kAudioWindow * window_power));

    const float bin_hz = static_cast<float>(sample_rate) / kAudioWindow;
    const float min_hz = std::max(45.0f, bin_hz);
    const float max_hz = std::min(12500.0f, 0.5f * sample_rate);
    const float edge_ratio = std::pow(max_hz / min_hz, 1.0f / kAudioBands);
    float edge = min_hz / bin_hz;
    for (auto& band : bands_) {
        const float next = edge * edge_ratio;
        band.begin = static_cast<std::uint16_t>(std::ceil(edge));
        band.end = static_cast<std::uint16_t>(std::min<float>(std::ceil(next), kAudioWindow / 2));
        band.center_bin = std::sqrt(edge * next);
        edge = next;
    }
    bass_end_ = static_cast<std::uint16_t>(std::ceil(250.0f / bin_hz));
    mid_end_ = static_cast<std::uint16_t>(std::ceil(2500.0f / bin_hz));
    treble_end_ = bands_.back().end;

    const float hop_seconds = static_cast<float>(kAudioHop) / sample_rate;
    attack_ = easing(hop_seconds, 0.035f);
    release_ = easing(hop_seconds, 0.180f);
    noise_attack_ = easing(hop_seconds, 0.850f);
    noise_release_ = easing(hop_seconds, 0.280f);
    gain_attack_ = easing(hop_seconds, 0.150f);
    gain_release_ = easing(hop_seconds, 2.0f);
    flux_smoothing_ = easing(hop_seconds, 0.180f);
    beat_hold_hops_ = static_cast<unsigned>(std::ceil(0.145f / hop_seconds));

    features_ = {};
    previous_bands_.fill(0.0f);
    previous_bass_ = 0.0f;
    previous_energy_ = 0.0f;
    noise_floor_ = kMinNoise;
    gain_reference_ = kMinGainReference;
    flux_average_ = 0.0f;
    beat_cooldown_ = 0;
    has_half_window_ = false;
    ready_ = true;
    return true;
}

bool Analyzer::transform() {
#ifdef ESP_PLATFORM
    return dsps_fft2r_fc32(fft_.data(), kAudioWindow) == ESP_OK &&
           dsps_bit_rev_fc32(fft_.data(), kAudioWindow) == ESP_OK;
#else
    // Host/reference radix-2 DIT. Both paths provide the same natural-order bins.
    for (std::size_t i = 1, reverse = 0; i < kAudioWindow; ++i) {
        std::size_t bit = kAudioWindow >> 1;
        while ((reverse & bit) != 0) {
            reverse ^= bit;
            bit >>= 1;
        }
        reverse ^= bit;
        if (i < reverse) {
            std::swap(fft_[2 * i], fft_[2 * reverse]);
            std::swap(fft_[2 * i + 1], fft_[2 * reverse + 1]);
        }
    }
    for (std::size_t length = 2; length <= kAudioWindow; length <<= 1) {
        const std::size_t half = length / 2;
        const std::size_t stride = kAudioWindow / length;
        for (std::size_t base = 0; base < kAudioWindow; base += length) {
            for (std::size_t j = 0; j < half; ++j) {
                const std::size_t left = 2 * (base + j);
                const std::size_t right = left + 2 * half;
                const std::size_t twiddle = 2 * j * stride;
                const float re = fft_[right] * twiddle_[twiddle] - fft_[right + 1] * twiddle_[twiddle + 1];
                const float im = fft_[right] * twiddle_[twiddle + 1] + fft_[right + 1] * twiddle_[twiddle];
                fft_[right] = fft_[left] - re;
                fft_[right + 1] = fft_[left + 1] - im;
                fft_[left] += re;
                fft_[left + 1] += im;
            }
        }
    }
    return true;
#endif
}

float Analyzer::band_amplitude(const Band& band) const {
    float peak_power = 0.0f;
    for (std::size_t bin = band.begin; bin < band.end; ++bin) {
        peak_power = std::max(peak_power, power_[bin]);
    }
    if (band.begin == band.end) {
        // The lowest log bands can be narrower than a single FFT bin.
        const auto lower = static_cast<std::size_t>(band.center_bin);
        const float blend = band.center_bin - lower;
        peak_power = power_[lower] + (power_[lower + 1] - power_[lower]) * blend;
    }
    return std::sqrt(peak_power) * magnitude_scale_;
}

bool Analyzer::process(const std::int16_t* pcm, std::uint64_t timestamp_us, AudioFeatures& out) {
    if (!ready_ || pcm == nullptr) {
        return false;
    }
    if (!has_half_window_) {
        std::copy_n(pcm, kAudioHop, pcm_.begin());
        has_half_window_ = true;
        return false;
    }
    auto second_half = pcm_.begin() + kAudioHop;
    std::copy_n(pcm, kAudioHop, second_half);

    std::int32_t sum = 0;
    for (const auto sample : pcm_) {
        sum += sample;
    }
    const float dc = static_cast<float>(sum) / kAudioWindow;
    float pcm_power = 0.0f;
    float peak = 0.0f;
    for (std::size_t i = 0; i < kAudioWindow; ++i) {
        const float sample = (pcm_[i] - dc) * kPcmScale;
        pcm_power += sample * sample;
        peak = std::max(peak, std::abs(sample));
        fft_[2 * i] = sample * window_[i];
        fft_[2 * i + 1] = 0.0f;
    }
    std::copy_n(second_half, kAudioHop, pcm_.begin());
    if (!transform()) {
        return false;
    }

    for (std::size_t bin = 1; bin < power_.size(); ++bin) {
        const float re = fft_[2 * bin];
        const float im = fft_[2 * bin + 1];
        power_[bin] = re * re + im * im;
    }
    const auto sum_power = [this](std::size_t begin, std::size_t end) {
        float power = 0.0f;
        for (std::size_t bin = begin; bin < end; ++bin) {
            power += power_[bin];
        }
        return power;
    };
    const float bass = std::sqrt(sum_power(1, bass_end_)) * range_scale_;
    const float mid = std::sqrt(sum_power(bass_end_, mid_end_)) * range_scale_;
    const float treble = std::sqrt(sum_power(mid_end_, treble_end_)) * range_scale_;
    const float rms = std::sqrt(pcm_power / kAudioWindow);

    // Learn quiet broadband ambience, but protect tonal signals and sustained music.
    const auto largest_bin = std::max_element(power_.begin() + 1, power_.begin() + treble_end_);
    const float strongest_tone = std::sqrt(*largest_bin) * magnitude_scale_;
    if (rms < kMaxLearnedNoise && strongest_tone < 0.55f * rms) {
        noise_floor_ = approach(noise_floor_, std::max(rms, kMinNoise), noise_attack_, noise_release_);
    }
    if (rms < kMinNoise) {
        noise_floor_ = approach(noise_floor_, kMinNoise, noise_attack_, noise_release_);
    }

    const float gate_threshold = features_.silence ? 2.3f : 1.65f;
    features_.silence = rms < gate_threshold * noise_floor_;
    const float gate = features_.silence ? 0.0f : std::min(1.0f, (rms / noise_floor_ - 1.4f) / 2.0f);
    const float gated_energy = rms * gate;
    gain_reference_ = approach(gain_reference_, std::max(gated_energy, kMinGainReference),
                               gain_attack_, gain_release_);
    const float band_knee = 0.32f * gain_reference_;
    const float range_knee = 0.37f * gain_reference_;
    const float target_bass = compress(bass * gate, range_knee);
    const float target_mid = compress(mid * gate, range_knee);
    const float target_treble = compress(treble * gate, range_knee);
    const float target_energy = compress(gated_energy, 0.62f * gain_reference_);
    float band_flux = 0.0f;
    for (std::size_t i = 0; i < bands_.size(); ++i) {
        const float target = compress(band_amplitude(bands_[i]) * gate, band_knee);
        features_.bands[i] = approach(features_.bands[i], target, attack_, release_);
        band_flux += std::max(0.0f, target - previous_bands_[i]);
        previous_bands_[i] = target;
    }
    const float flux = band_flux / kAudioBands +
                       0.20f * std::max(0.0f, target_bass - previous_bass_) +
                       0.22f * std::max(0.0f, target_energy - previous_energy_);
    previous_bass_ = target_bass;
    previous_energy_ = target_energy;

    if (beat_cooldown_ > 0) {
        --beat_cooldown_;
    }
    const float threshold = std::max(0.025f, 3.0f * flux_average_ + 0.012f);
    if (!features_.silence && target_energy > 0.16f && flux > threshold && beat_cooldown_ == 0) {
        ++features_.beat_sequence;
        // Preserve the transient when newer hops replace the queued snapshot.
        // Keep headroom above 1 for comparing unusually strong attacks.
        // An abrupt cutoff can spread energy into previously quiet bins.
        // Suppress those falling edges only for the major color accents.
        features_.beat_strength = rms < 0.85f * features_.rms
                                      ? 0.0f : 4.0f * (flux - flux_average_);
        beat_cooldown_ = beat_hold_hops_;
    }
    flux_average_ += (flux - flux_average_) * flux_smoothing_;

    features_.bass = approach(features_.bass, target_bass, attack_, release_);
    features_.mid = approach(features_.mid, target_mid, attack_, release_);
    features_.treble = approach(features_.treble, target_treble, attack_, release_);
    features_.rms = rms;
    features_.peak = std::min(peak, 1.0f);
    features_.energy = approach(features_.energy, target_energy, attack_, release_);
    features_.onset = std::min(1.0f, 6.0f * std::max(0.0f, flux - flux_average_));
    features_.timestamp_us = timestamp_us;
    ++features_.sequence;
    out = features_;
    return true;
}

}  // namespace symphony
