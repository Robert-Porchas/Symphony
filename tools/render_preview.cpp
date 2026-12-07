#include "audio.hpp"
#include "synthetic.hpp"
#include "visualizer.hpp"

#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {

constexpr int kWidth = 1024;
constexpr int kHeight = 600;
constexpr int kFrameRate = 30;
constexpr int kFrames = 150;

bool write_ppm(const std::filesystem::path& path, const std::vector<uint16_t>& pixels)
{
    std::ofstream file(path, std::ios::binary);
    file << "P6\n" << kWidth << ' ' << kHeight << "\n255\n";
    std::array<char, 3 * kWidth> row{};
    for (int y = 0; y < kHeight; ++y) {
        for (int x = 0; x < kWidth; ++x) {
            const auto pixel = pixels[y * kWidth + x];
            row[3 * x] = static_cast<char>(((pixel >> 11) & 31) * 255 / 31);
            row[3 * x + 1] = static_cast<char>(((pixel >> 5) & 63) * 255 / 63);
            row[3 * x + 2] = static_cast<char>((pixel & 31) * 255 / 31);
        }
        file.write(row.data(), row.size());
    }
    file.close();
    return static_cast<bool>(file);
}

} // namespace

int main(int argc, char** argv)
{
    using namespace symphony;
    using Clock = std::chrono::steady_clock;

    if (argc != 2) {
        std::cerr << "Usage: render_preview OUTPUT_DIRECTORY\n";
        return 1;
    }

    std::filesystem::path output(argv[1]);
    std::error_code error;
    std::filesystem::create_directories(output, error);
    if (error) {
        std::cerr << "Could not create " << output << ": " << error.message() << '\n';
        return 1;
    }

    std::vector<uint16_t> pixels(kWidth * kHeight);
    Canvas canvas(pixels.data(), kWidth, kHeight);
    VisualizerEngine engine;
    for (int mode = 0; mode < engine.mode_count(); ++mode) {
        engine = VisualizerEngine{};
        engine.activate(mode);
        SyntheticSource source;
        Analyzer analyzer;
        if (!analyzer.init()) {
            std::cerr << "Could not initialize host audio analysis\n";
            return 1;
        }

        AudioFeatures audio;
        std::array<int16_t, kAudioHop> pcm{};
        uint64_t samples = 0;
        Clock::duration draw_time{};
        for (int frame = 1; frame <= kFrames; ++frame) {
            const auto frame_samples = static_cast<uint64_t>(frame) * kSampleRate / kFrameRate;
            while (samples + kAudioHop <= frame_samples) {
                source.fill(pcm.data(), pcm.size());
                samples += kAudioHop;
                analyzer.process(pcm.data(), samples * 1'000'000 / kSampleRate, audio);
            }
            const auto start = Clock::now();
            engine.render(canvas, audio, 1.0f / kFrameRate);
            draw_time += Clock::now() - start;
        }

        const std::string name = engine.mode_name(mode);
        const auto path = output / (std::to_string(mode + 1) + " " + name + ".ppm");
        if (!write_ppm(path, pixels)) {
            std::cerr << "Could not write " << path << '\n';
            return 1;
        }
        std::cout << name << " average host draw "
                  << std::chrono::duration<double, std::micro>(draw_time).count() / kFrames
                  << " us\n";
    }
}
