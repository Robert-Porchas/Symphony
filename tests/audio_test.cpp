#include "audio.hpp"
#include "synthetic.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {

using namespace symphony;
using Scenario = SyntheticSource::Scenario;

void check(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "audio_test: %s\n", message);
        std::exit(EXIT_FAILURE);
    }
}

struct Fixture {
    explicit Fixture(Scenario scenario, int rate = kSampleRate)
        : source(rate, scenario), rate(rate) {
        check(analyzer.init(rate), "analyzer initialization");
    }

    void step() {
        const auto previous_beat = features.beat_sequence;
        const float previous_strength = features.beat_strength;
        source.fill(pcm.data(), pcm.size());
        ++hops;
        const auto timestamp = hops * kAudioHop * 1000000ULL / rate;
        const bool published = analyzer.process(pcm.data(), timestamp, features);
        check(published == (hops > 1), "publish only on complete overlapping windows");
        if (published) {
            check(features.sequence == hops - 1, "monotonic publication sequence");
            check(features.timestamp_us == timestamp, "PCM hop timestamp propagated");
            if (features.beat_sequence == previous_beat) {
                check(features.beat_strength == previous_strength, "strength stays latched between beats");
            } else {
                check(features.beat_sequence == previous_beat + 1 &&
                      std::isfinite(features.beat_strength) && features.beat_strength >= 0.0f,
                      "one new beat publishes a finite nonnegative strength");
            }
        }
    }

    void run(unsigned count) {
        for (unsigned i = 0; i < count; ++i) {
            step();
        }
    }

    int strongest_band() const {
        return static_cast<int>(std::max_element(features.bands.begin(), features.bands.end()) -
                                features.bands.begin());
    }

    Analyzer analyzer;
    SyntheticSource source;
    AudioFeatures features;
    std::array<std::int16_t, kAudioHop> pcm{};
    std::uint64_t hops{};
    int rate;
};

int expected_band(float hertz, int rate) {
    return static_cast<int>(kAudioBands * std::log(hertz / 45.0f) /
                            std::log(std::min(12500.0f, rate * 0.5f) / 45.0f));
}

void test_silence_and_dc() {
    Fixture fixture(Scenario::Silence);
    fixture.run(80);
    check(fixture.features.silence && fixture.features.energy == 0.0f &&
          fixture.features.beat_sequence == 0, "digital silence should have no reactive energy");

    fixture.pcm.fill(1400);
    const auto end_time = fixture.features.timestamp_us + 16000;
    check(fixture.analyzer.process(fixture.pcm.data(), end_time, fixture.features), "first DC hop");
    check(fixture.analyzer.process(fixture.pcm.data(), end_time + 16000, fixture.features), "second DC hop");
    check(fixture.features.silence && fixture.features.rms == 0.0f &&
          fixture.features.peak == 0.0f, "DC removal before RMS, peak, and spectral analysis");
}

void test_tone_and_sample_rate() {
    for (int rate : {16000, kSampleRate}) {
        Fixture fixture(Scenario::Tone, rate);
        fixture.source.set_tone(1000.0f, 0.25f);
        fixture.run(40);
        const auto& f = fixture.features;
        check(std::abs(fixture.strongest_band() - expected_band(1000.0f, rate)) <= 1,
              "1 kHz FFT peak placed in its logarithmic band at either sample rate");
        check(std::abs(f.rms - 0.25f / std::sqrt(2.0f)) < 0.001f, "sine RMS relative to full scale");
        check(std::abs(f.peak - 0.25f) < 0.001f, "sine peak relative to full scale");
        check(!f.silence && f.mid > 0.60f && f.bass < 0.01f && f.treble < 0.01f,
              "single midrange tone isolated by spectral range");
        check(f.beat_sequence == 1, "sustained tone has just the initial onset");
    }
}

void test_capture_discontinuity() {
    Fixture fixture(Scenario::Tone);
    fixture.run(20);
    const auto sequence = fixture.features.sequence;
    const auto beats = fixture.features.beat_sequence;
    fixture.analyzer.discard_overlap();
    fixture.source.fill(fixture.pcm.data(), fixture.pcm.size());
    const auto resumed_at = fixture.features.timestamp_us + 300000;
    check(!fixture.analyzer.process(fixture.pcm.data(), resumed_at, fixture.features),
          "a discontinuity discards the saved half-window");
    fixture.source.fill(fixture.pcm.data(), fixture.pcm.size());
    check(fixture.analyzer.process(fixture.pcm.data(), resumed_at + 16000, fixture.features),
          "new contiguous window after capture resumes");
    check(fixture.features.sequence == sequence + 1 && fixture.features.beat_sequence == beats,
          "publication and beat sequences survive an overlap discard");
}

void test_combined_tones_and_sweep() {
    Fixture combined(Scenario::CombinedTones);
    combined.run(75);
    const auto& f = combined.features;
    check(f.bass > f.mid && f.mid > f.treble && f.treble > 0.40f,
          "combined ranges track their relative energy");
    for (float hertz : {125.0f, 1000.0f, 5000.0f}) {
        const int band = expected_band(hertz, kSampleRate);
        const auto begin = f.bands.begin() + band - 1;
        check(*std::max_element(begin, begin + 3) > 0.52f, "all three tones visible in spectrum");
    }

    Fixture sweep(Scenario::Sweep);
    sweep.run(35);
    const int first = sweep.strongest_band();
    sweep.run(175);
    check(sweep.strongest_band() > first + 12, "increasing frequency sweep advances through spectrum");
}

void test_background_noise_and_quiet_tone() {
    Fixture fixture(Scenario::BackgroundNoise);
    fixture.run(180);
    const auto beat_count = fixture.features.beat_sequence;
    fixture.run(180);
    check(fixture.features.rms > 0.001f && fixture.features.silence && fixture.features.energy < 0.01f,
          "adaptive floor suppresses steady background noise");
    check(fixture.features.beat_sequence == beat_count, "steady noise should not cause continual onsets");

    Fixture quiet(Scenario::Tone);
    quiet.source.set_tone(1000.0f, 0.004f);
    quiet.run(300);
    check(!quiet.features.silence && quiet.features.mid > 0.13f,
          "sustained quiet tonal input should remain visible");
}

void test_transients() {
    for (auto scenario : {Scenario::BassPulses, Scenario::Percussion}) {
        Fixture fixture(scenario);
        float strongest_onset = 0.0f;
        unsigned last_event = 0;
        for (unsigned i = 0; i < 250; ++i) {
            const auto previous = fixture.features.beat_sequence;
            fixture.step();
            strongest_onset = std::max(strongest_onset, fixture.features.onset);
            if (fixture.features.beat_sequence != previous) {
                check(last_event == 0 || i - last_event >= 9, "onset refractory interval");
                last_event = i;
            }
        }
        check(fixture.features.beat_sequence >= 7 && fixture.features.beat_sequence <= 17,
              "periodic synthetic transients produce bounded onset counts");
        check(strongest_onset > 0.20f, "transient yields a visible onset");
    }
}

void test_beat_strength() {
    for (int rate : {16000, kSampleRate}) {
        Fixture fixture(Scenario::Silence, rate);
        fixture.run(80);
        check(fixture.features.beat_sequence == 0 && fixture.features.beat_strength == 0.0f,
              "silence starts without a latched beat");
        fixture.source.set_scenario(Scenario::BackgroundNoise);
        fixture.run(180);
        check(fixture.features.beat_sequence == 0 && fixture.features.beat_strength == 0.0f,
              "background noise does not produce a beat");

        fixture.source.set_scenario(Scenario::Tone);
        fixture.source.set_tone(1000.0f, 0.08f);
        fixture.step();
        const float tone_strength = fixture.features.beat_strength;
        check(fixture.features.beat_sequence == 1 && tone_strength > 0.0f,
              "short tone registers an isolated beat with positive strength");
        fixture.source.set_scenario(Scenario::Silence);
        fixture.run(80);
        check(fixture.features.silence && fixture.features.beat_sequence == 1 &&
              fixture.features.beat_strength == tone_strength, "beat strength survives a quiet interval");

        fixture.source.set_scenario(Scenario::Percussion);
        fixture.step();
        const float hit_strength = fixture.features.beat_strength;
        check(fixture.features.beat_sequence == 2 && hit_strength > 1.0f && hit_strength > tone_strength,
              "strong isolated hit replaces the previous strength without clipping");
        fixture.source.set_scenario(Scenario::Silence);
        fixture.run(80);
        check(fixture.features.silence && fixture.features.onset < 0.01f &&
              fixture.features.beat_sequence == 2 && fixture.features.beat_strength == hit_strength,
              "isolated hit stays latched after onset decays");
    }
}

void test_attack_release_and_loud_input() {
    Fixture stepped(Scenario::AmplitudeStep);
    stepped.run(61);
    const float quiet = stepped.features.mid;
    stepped.run(6);
    const float after_attack = stepped.features.mid;
    check(after_attack > quiet + 0.30f, "reactive attack within 96 ms");
    stepped.source.set_scenario(Scenario::Silence);
    stepped.run(6);
    check(stepped.features.mid > 0.60f * after_attack, "release smoother than attack");
    stepped.run(100);
    check(stepped.features.silence && stepped.features.mid < 0.01f, "activity fades back to idle");

    for (int rate : {16000, kSampleRate}) {
        Fixture loud(Scenario::SustainedLoud, rate);
        loud.run(300);
        const auto& f = loud.features;
        check(f.rms > 0.60f && f.peak > 0.90f && f.energy > 0.50f && !f.silence,
              "loud sustained signal keeps bounded visible response");
        check(std::all_of(f.bands.begin(), f.bands.end(),
                          [](float band) { return band >= 0.0f && band <= 1.0f; }),
              "normalized bands remain finite and within unit bounds");
        check(f.beat_sequence == 1, "sustained loud tone has just the initial onset");

        loud.source.set_scenario(Scenario::Silence);
        loud.step();
        if (f.beat_sequence > 1) {
            check(f.beat_strength == 0.0f, "falling edge contributes no beat strength");
        }
    }
}

void test_chunk_independence() {
    SyntheticSource whole;
    SyntheticSource split;
    std::array<std::int16_t, 1024> first{};
    decltype(first) second{};
    whole.fill(first.data(), first.size());
    split.fill(second.data(), 400);
    split.fill(second.data() + 400, second.size() - 400);
    check(first == second, "synthetic PCM stays deterministic across read sizes");
}

}  // namespace

int main() {
    test_silence_and_dc();
    test_tone_and_sample_rate();
    test_capture_discontinuity();
    test_combined_tones_and_sweep();
    test_background_noise_and_quiet_tone();
    test_transients();
    test_beat_strength();
    test_attack_release_and_loud_input();
    test_chunk_independence();
    std::puts("audio_test passed");
}
