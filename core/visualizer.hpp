#pragma once

#include "audio.hpp"
#include "renderer.hpp"

#include <array>
#include <variant>

namespace symphony {

enum class VisualQuality { Reduced, Normal };

class VisualizerEngine {
public:
    explicit VisualizerEngine(VisualQuality quality = VisualQuality::Normal) : quality_(quality) {}

    static constexpr int mode_count() { return std::variant_size_v<Modes>; }
    static const char* mode_name(int index);
    int active_mode() const { return static_cast<int>(mode_.index()); }
    bool activate(int index);
    int navigate(int direction);
    void render(Canvas& canvas, const AudioFeatures& audio, float dt);

private:
    struct Frame {
        Canvas& canvas;
        const AudioFeatures& audio;
        float dt;
        float pulse;
        VisualQuality quality;
    };

    struct Spectrum {
        std::array<float, kAudioBands> heights{};
        std::array<float, kAudioBands> peaks{};
        float phase = 0.0F;
        void draw(const Frame& frame);
    };

    struct Radial {
        float rotation = 0.0F;
        float drift = 0.0F;
        void draw(const Frame& frame);
    };

    struct Kaleidoscope {
        float rotation = 0.0F;
        float drift = 0.0F;
        void draw(const Frame& frame);
    };

    struct Aurora {
        float drift = 0.0F;
        float shimmer = 0.0F;
        void draw(const Frame& frame);
    };

    struct Morphing {
        float rotation = 0.0F;
        float morph = 0.0F;
        void draw(const Frame& frame);
    };

    using Modes = std::variant<Spectrum, Kaleidoscope, Radial, Aurora, Morphing>;
    struct ModeDefinition {
        const char* name;
        void (*reset)(Modes&);
    };
    static const std::array<ModeDefinition, std::variant_size_v<Modes>> definitions_;

    Modes mode_{Spectrum{}};
    VisualQuality quality_;
    uint32_t last_beat_ = 0;
    float pulse_ = 0.0F;
};

}  // namespace symphony
