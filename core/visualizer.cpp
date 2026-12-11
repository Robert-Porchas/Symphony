#include "visualizer.hpp"
#include "visual_detail.hpp"

namespace symphony {

using namespace visual;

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
    if (audio.beat_sequence != last_beat_) {
        last_beat_ = audio.beat_sequence;
        if (!audio.silence) {
            beat_.trigger(0.55F + 0.45F * level(audio.onset));
        }
    }
    time_ += dt;
    const Frame frame{canvas, audio, dt, beat_.advance(dt), time_, quality_};
    std::visit([&](auto& mode) { mode.draw(frame); }, mode_);
}

void VisualizerEngine::Kaleidoscope::draw(const Frame& frame) {
    auto& canvas = frame.canvas;
    const View view(canvas);
    const float bass = level(frame.audio.bass);
    const float mid = level(frame.audio.mid);
    const float treble = level(frame.audio.treble);
    advance(rotation, 0.025F + 0.012F * bass, frame.dt);
    advance(drift, 0.135F + 0.018F * mid, frame.dt);

    constexpr Color umber = rgb(15, 6, 18);
    constexpr Color plum = rgb(38, 13, 33);
    constexpr Color rose = rgb(227, 70, 133);
    constexpr Color ember = rgb(250, 167, 88);
    constexpr Color ivory = rgb(255, 226, 161);
    canvas.background(umber, plum, umber);
    const bool detailed = frame.quality == VisualQuality::Normal;
    const int sectors = detailed ? 8 : 6;
    const float sector_angle = 1.0F / sectors;
    const float reach = 202.0F + 27.0F * bass + 9.0F * sin_turn(drift) + 9.0F * frame.pulse;
    const float spread = 0.25F + 0.14F * mid + 0.07F * cos_turn(drift);
    const Color inner = mix(rose, ember, 0.5F + 0.5F * cos_turn(drift));
    const Color outer = mix(ember, rose, 0.38F + 0.24F * sin_turn(drift));

    for (int j = 0; j < sectors; ++j) {
        const float t = rotation + j * sector_angle;
        const Point root = view.polar(t, reach * 0.14F);
        const Point tip = view.polar(t, reach);
        const Point shoulder = view.polar(t, reach * (0.55F + 0.12F * mid));
        const Point hinge = view.polar(t, reach * 0.78F);
        canvas.line(root, tip, mix(plum, inner, 0.65F));
        for (int side : {-1, 1}) {
            const float arm = side * sector_angle * spread;
            const Point wing = view.polar(t + arm, reach * 0.59F);
            const Point feather = view.polar(t + arm * 0.68F, reach * 0.88F);
            const Point jewel = view.polar(t + arm * 1.23F, reach * 0.36F);

            canvas.triangle(root, shoulder, wing, mix(plum, inner, 0.27F));
            canvas.triangle(shoulder, feather, hinge, mix(plum, outer, 0.21F));
            canvas.line(root, wing, inner);
            canvas.line(wing, hinge, inner);
            canvas.line(shoulder, feather, outer);
            canvas.line(feather, tip, outer);
            canvas.line(jewel, wing, mix(plum, ivory, 0.54F));
            canvas.line(root, jewel, mix(plum, inner, 0.76F));

            const int beads = detailed ? 5 : 3;
            for (int i = 0; i < beads; ++i) {
                const float f = (i + 1.0F) / (beads + 1.0F);
                const float angle = t + arm * (0.58F + 0.31F * f + 0.29F * treble);
                const float radius = reach * (0.69F + f * (0.38F + 0.12F * treble));
                const Color color = mix(outer, ivory, 0.22F + treble * 0.56F);
                canvas.line(view.polar(angle, radius), view.polar(angle, radius + 2.0F + 4.0F * treble), color);
            }
        }
    }

    const int layers = detailed ? 5 : 3;
    for (int i = 0; i < layers; ++i) {
        const float f = static_cast<float>(i) / (layers - 1);
        const float radius = reach * (0.19F + 0.52F * f);
        contour(canvas, sectors * 2, mix(plum, inner, 0.80F - 0.51F * f), [&](float t) {
            const float offset = radius * (0.78F + (0.22F + 0.20F * mid) * cos_turn(t * sectors));
            return view.polar(t + rotation + 0.5F * sector_angle, offset);
        });
    }
}

void VisualizerEngine::Aurora::draw(const Frame& frame) {
    auto& canvas = frame.canvas;
    const View view(canvas);
    const float bass = level(frame.audio.bass);
    const float mid = level(frame.audio.mid);
    const float treble = level(frame.audio.treble);
    advance(drift, 0.075F + 0.022F * bass + 0.028F * frame.pulse, frame.dt);
    advance(shimmer, 0.125F + 0.035F * treble, frame.dt);

    constexpr Color sky = rgb(4, 8, 25);
    constexpr Color night = rgb(3, 13, 24);
    constexpr Color depth = rgb(5, 30, 40);
    constexpr Color jade = rgb(72, 236, 174);
    constexpr Color ice = rgb(101, 177, 255);
    constexpr Color orchid = rgb(142, 91, 223);
    canvas.background(sky, depth, night);
    const bool detailed = frame.quality == VisualQuality::Normal;
    stars(canvas, view, shimmer, sky, ice, detailed ? 100 : 55);

    const int ribbons = detailed ? 3 : 2;
    const int segments = detailed ? 64 : 38;
    constexpr std::array<float, 6> edge{{0.0F, 0.12F, 0.28F, 0.47F, 0.72F, 1.0F}};
    constexpr std::array<float, 5> shine{{0.72F, 0.45F, 0.27F, 0.15F, 0.075F}};

    struct Vertex {
        int x;
        int crest;
        int trail;
    };
    for (int i = 0; i < ribbons; ++i) {
        const float layer = static_cast<float>(i) / (ribbons - 1);
        const float phase = drift + i * 0.23F;
        const Color tint = mix(orchid, jade, layer);
        const auto vertex = [&](float t) {
            const float sway = (44.0F + 42.0F * bass) * sin_turn(t * 1.13F + phase);
            const float fold = (15.0F + 27.0F * mid) * sin_turn(t * 2.43F - phase + 0.12F * i);
            const float detail = (1.5F + 7.5F * treble) * sin_turn(t * 6.4F + shimmer);
            const float curtain = 0.48F + 0.52F * sin_turn(t * 0.5F);
            const float trail = curtain * (41.0F + 18.0F * cos_turn(t * 2.1F + phase) + 22.0F * mid);
            return Vertex{static_cast<int>(t * canvas.width() + 0.5F),
                          view.y(-104.0F + layer * 178.0F + sway + fold + detail),
                          view.length(trail)};
        };
        Vertex previous = vertex(0.0F);
        for (int step = 1; step <= segments; ++step) {
            const float t = static_cast<float>(step) / segments;
            const Vertex next = vertex(t);
            const float shimmer_light = 0.5F + 0.5F * cos_turn(t * 1.9F + shimmer + layer * 0.33F);
            const Color hue = mix(tint, ice, 0.18F + 0.58F * shimmer_light);
            const Color backdrop = mix(night, depth, 0.76F);
            for (std::size_t shade = 0; shade < shine.size(); ++shade) {
                const Point a{previous.x, previous.crest + static_cast<int>(previous.trail * edge[shade])};
                const Point b{next.x, next.crest + static_cast<int>(next.trail * edge[shade])};
                const Point c{next.x, next.crest + static_cast<int>(next.trail * edge[shade + 1])};
                const Point d{previous.x, previous.crest + static_cast<int>(previous.trail * edge[shade + 1])};
                const float intensity = shine[shade] * (0.55F + 0.25F * shimmer_light +
                                                        0.13F * treble + 0.11F * frame.pulse);
                const Color color = mix(backdrop, hue, intensity);
                canvas.triangle(a, b, c, color);
                canvas.triangle(a, c, d, color);
            }
            canvas.line({previous.x, previous.crest}, {next.x, next.crest},
                        mix(hue, rgb(196, 250, 255), 0.12F + 0.22F * frame.pulse));
            if (detailed) {
                canvas.line({previous.x, previous.crest - previous.trail / 4},
                            {next.x, next.crest - next.trail / 4}, mix(depth, hue, 0.21F));
            }
            previous = next;
        }
    }
}

void VisualizerEngine::Morphing::draw(const Frame& frame) {
    auto& canvas = frame.canvas;
    const View view(canvas);
    const float bass = level(frame.audio.bass);
    const float mid = level(frame.audio.mid);
    const float treble = level(frame.audio.treble);
    advance(rotation, 0.026F + 0.018F * mid, frame.dt);
    advance(morph, 0.086F + 0.019F * bass, frame.dt);

    constexpr Color midnight = rgb(10, 5, 19);
    constexpr Color wine = rgb(31, 11, 35);
    constexpr Color lilac = rgb(165, 117, 250);
    constexpr Color coral = rgb(254, 91, 137);
    constexpr Color aqua = rgb(96, 218, 235);
    canvas.background(midnight, wine, midnight);
    const bool detailed = frame.quality == VisualQuality::Normal;
    const int shells = detailed ? 16 : 10;
    const int points = detailed ? 96 : 60;
    const float blend = 0.5F + 0.5F * cos_turn(morph);
    const float reach = 222.0F + 35.0F * bass + 8.0F * sin_turn(2.0F * morph);

    for (int i = shells - 1; i >= 0; --i) {
        const float layer = static_cast<float>(i) / (shells - 1);
        const float phase = rotation + layer * (0.14F + 0.09F * mid);
        const float scale = 0.14F + 0.84F * layer;
        const Color shade = mix(lilac, layer > 0.64F ? aqua : coral, 0.46F + 0.37F * blend);
        const float light = 0.62F + 0.18F * cos_turn(morph + 1.45F * layer) +
                            0.11F * frame.pulse + 0.09F * treble;
        const Color trace = mix(wine, shade, light);
        contour(canvas, points, trace, [&](float t) {
            const float three = cos_turn(3.0F * t + morph + layer * 0.15F);
            const float five = cos_turn(5.0F * t - morph + layer * 0.44F);
            const float wave = three + (five - three) * blend;
            const float detail = (1.5F + 9.5F * treble) * sin_turn(11.0F * t + morph);
            const float radius = reach * scale * (0.94F + (0.14F + 0.10F * mid) * wave) + detail * scale;
            return view.point(radius * cos_turn(t + phase) * 1.27F + layer * 62.0F - 28.0F,
                              radius * sin_turn(t + phase) * 0.79F + 9.0F * sin_turn(morph + layer));
        });
    }
}

}  // namespace symphony
