#include "settings.hpp"
#include "visualizer.hpp"

#include <cassert>
#include <vector>

using namespace symphony;

int main() {
    Controls controls;
    const auto& settings = controls.settings();
    assert(!settings.open && settings.sensitivity() == 1.0F);
    controls.update(true, 28, 28);
    controls.cancel();
    controls.update(false);
    assert(!settings.open);
    controls.update(true, 28, 28);
    controls.update(false);
    assert(settings.open);
    controls.update(true, 100, 113);
    assert(settings.sensitivity() == 1.0F);
    controls.update(true, -40, 160);
    assert(settings.sensitivity() == 0.0F);
    controls.update(true, 700, 250);
    assert(settings.sensitivity() == 4.0F);
    assert(controls.update(false) == 0);
    controls.update(true, 600, 200);
    controls.update(false);
    assert(!settings.open);
    controls.update(true, 600, 200);
    controls.update(true, 300, 200);
    assert(controls.update(false) == 1 && settings.sensitivity() == 4.0F);

    constexpr Color background = rgb(16, 16, 32);
    std::vector<Color> pixels(320 * 188, background);
    Canvas canvas(pixels.data(), 320, 188);
    settings.draw(canvas);
    assert(pixels[28 * 320 + 28] == background);
    assert(pixels[28 * 320 + 35] == mix(background, rgb(232, 238, 255), 0.35F));
    controls.update(true, 28, 28);
    controls.update(false);
    settings.draw(canvas);
    assert(pixels[113 * 320 + 292] == rgb(75, 230, 220));

    AudioFeatures music;
    music.silence = false;
    music.bands.fill(0.26F);
    music.bass = music.mid = music.treble = music.energy = 0.35F;
    music.beat_sequence = 1;
    music.beat_strength = 0.45F;
    for (int mode = 0; mode < VisualizerEngine::mode_count(); ++mode) {
        const auto render = [&](const AudioFeatures& input, float gain) {
            VisualizerEngine engine;
            assert(engine.activate(mode));
            for (int i = 0; i < 12; ++i) engine.render(canvas, input, 1.0F / 30, gain);
            return pixels;
        };
        assert(render(music, 0) == render({}, 1));
        assert(render(music, 0.5F) != render(music, 1));
        assert(render(music, 1) != render(music, 4));
    }
}
