#include "audio.hpp"
#include "renderer.hpp"
#include "settings.hpp"
#include "visualizer.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <array>
#include <memory>
#include <mutex>

namespace {

using namespace symphony;

constexpr int kWidth = 1024;
constexpr int kHeight = 600;
constexpr uint64_t kFrameNs = SDL_NS_PER_SECOND / 60;
constexpr uint64_t kStaleMs = 200;

class Microphone {
public:
    bool init() { return analyzer_.init(kSampleRate); }

    static void SDLCALL receive(void* context, SDL_AudioStream* stream, int, int)
    {
        static_cast<Microphone*>(context)->read(stream);
    }

    AudioFeatures snapshot()
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        return latest_;
    }

private:
    void read(SDL_AudioStream* stream)
    {
        constexpr auto hop_bytes = static_cast<int>(kAudioHop * sizeof(int16_t));
        auto* bytes = reinterpret_cast<unsigned char*>(pcm_.data());
        while (true) {
            const int size = SDL_GetAudioStreamData(stream, bytes + filled_, hop_bytes - filled_);
            if (size < 0) {
                if (!read_failed_) {
                    SDL_LogError(SDL_LOG_CATEGORY_AUDIO, "Microphone read failed: %s", SDL_GetError());
                }
                read_failed_ = true;
                filled_ = 0;
                analyzer_.discard_overlap();
                SDL_ClearAudioStream(stream);
                return;
            }
            filled_ += size;
            if (filled_ < hop_bytes) {
                return;
            }
            read_failed_ = false;
            filled_ = 0;

            AudioFeatures features;
            if (analyzer_.process(pcm_.data(), SDL_GetTicksNS() / 1000, features)) {
                const std::lock_guard<std::mutex> lock(mutex_);
                latest_ = features;
            }
        }
    }

    // The SDL capture callback owns the PCM and analyzer. The window thread
    // only reads the last complete feature snapshot.
    Analyzer analyzer_;
    std::array<int16_t, kAudioHop> pcm_{};
    int filled_ = 0;
    bool read_failed_ = false;
    std::mutex mutex_;
    AudioFeatures latest_;
};

int fail(const char* action)
{
    SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s: %s", action, SDL_GetError());
    return 1;
}

int run()
{
    SDL_Window* window_handle = nullptr;
    SDL_Renderer* renderer_handle = nullptr;
    if (!SDL_CreateWindowAndRenderer("Symphony", kWidth, kHeight, SDL_WINDOW_RESIZABLE,
                                     &window_handle, &renderer_handle)) {
        return fail("Could not open the Symphony window");
    }
    const std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)>
        window(window_handle, SDL_DestroyWindow);
    const std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)>
        renderer(renderer_handle, SDL_DestroyRenderer);
    const std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> texture(
        SDL_CreateTexture(renderer.get(), SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING,
                          kWidth, kHeight),
        SDL_DestroyTexture);
    if (!texture || !SDL_SetRenderLogicalPresentation(renderer.get(), kWidth, kHeight,
                                                       SDL_LOGICAL_PRESENTATION_LETTERBOX)) {
        return fail("Could not set up the visualizer canvas");
    }

    Microphone microphone;
    if (!microphone.init()) {
        SDL_LogError(SDL_LOG_CATEGORY_AUDIO, "Could not initialize audio analysis");
        return 1;
    }
    const SDL_AudioSpec format{SDL_AUDIO_S16, 1, kSampleRate};
    const std::unique_ptr<SDL_AudioStream, decltype(&SDL_DestroyAudioStream)> stream(
        SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_RECORDING, &format,
                                  Microphone::receive, &microphone),
        SDL_DestroyAudioStream);
    if (!stream || !SDL_ResumeAudioStreamDevice(stream.get())) {
        return fail("Could not start the default microphone. Check system input and microphone permissions");
    }
    SDL_Log("Listening on the default microphone via %s. Left/Right change modes, F11 toggles full screen, Esc quits.",
            SDL_GetCurrentAudioDriver());

    VisualizerEngine visualizer;
    Controls controls;
    bool dragging = false;
    uint64_t previous_frame = SDL_GetTicksNS();
    bool receiving = false;
    while (true) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT) {
                return 0;
            }
            if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
                controls.cancel();
                dragging = false;
            }
            if ((event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || event.type == SDL_EVENT_MOUSE_BUTTON_UP)
                && event.button.button == SDL_BUTTON_LEFT) {
                SDL_ConvertEventToRenderCoordinates(renderer.get(), &event);
                const int x = static_cast<int>(event.button.x);
                const int y = static_cast<int>(event.button.y);
                if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                    dragging = x >= 0 && x < kWidth && y >= 0 && y < kHeight;
                    if (dragging) controls.update(true, x, y);
                } else if (dragging) {
                    controls.update(true, x, y);
                    visualizer.navigate(controls.update(false));
                    dragging = false;
                }
            } else if (event.type == SDL_EVENT_MOUSE_MOTION && dragging) {
                SDL_ConvertEventToRenderCoordinates(renderer.get(), &event);
                controls.update(true, static_cast<int>(event.motion.x), static_cast<int>(event.motion.y));
            }
            if (event.type != SDL_EVENT_KEY_DOWN || event.key.repeat) {
                continue;
            }
            switch (event.key.key) {
            case SDLK_ESCAPE:
                return 0;
            case SDLK_LEFT:
                visualizer.navigate(-1);
                break;
            case SDLK_RIGHT:
                visualizer.navigate(1);
                break;
            case SDLK_F11:
                if (!SDL_SetWindowFullscreen(window.get(),
                                             !(SDL_GetWindowFlags(window.get()) & SDL_WINDOW_FULLSCREEN))) {
                    SDL_LogWarn(SDL_LOG_CATEGORY_VIDEO, "Could not toggle full screen: %s", SDL_GetError());
                }
                break;
            }
        }

        auto audio = microphone.snapshot();
        const uint64_t frame = SDL_GetTicksNS();
        if (audio.sequence != 0 && !receiving) {
            SDL_Log("Receiving microphone samples.");
            receiving = true;
        }
        if (frame / 1000 - audio.timestamp_us > kStaleMs * 1000) {
            const auto beat = audio.beat_sequence;
            audio = AudioFeatures{};
            audio.beat_sequence = beat;
        }

        void* pixels = nullptr;
        int pitch = 0;
        if (!SDL_LockTexture(texture.get(), nullptr, &pixels, &pitch)) {
            return fail("Could not access the visualizer canvas");
        }
        Canvas canvas(static_cast<uint16_t*>(pixels), kWidth, kHeight, pitch / sizeof(uint16_t));
        visualizer.render(canvas, audio, (frame - previous_frame) / 1'000'000'000.0f,
                          controls.settings().sensitivity());
        controls.settings().draw(canvas);
        SDL_UnlockTexture(texture.get());
        if (!SDL_RenderClear(renderer.get()) ||
            !SDL_RenderTexture(renderer.get(), texture.get(), nullptr, nullptr) ||
            !SDL_RenderPresent(renderer.get())) {
            return fail("Could not display the visualizer frame");
        }
        previous_frame = frame;

        const uint64_t elapsed = SDL_GetTicksNS() - frame;
        if (elapsed < kFrameNs) {
            SDL_DelayNS(kFrameNs - elapsed);
        }
    }
}

} // namespace

int main(int, char**)
{
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
        return fail("Could not initialize desktop video and audio");
    }
    const int result = run();
    SDL_Quit();
    return result;
}
