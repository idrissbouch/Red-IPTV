#include "app/app.h"

#include <algorithm>

#include "app/screens.h"
#include "core/log.h"
#include "core/util.h"
#include "media/codec.h"
#include "net/http.h"
#include "net/httpserver.h"
#include "ui/syskeyboard.h"

namespace app {
namespace {

constexpr const char* kRegularFont = "/app0/assets/fonts/Regular.ttf";
constexpr const char* kBoldFont = "/app0/assets/fonts/Bold.ttf";

// The console's video output is always scanned out at 1080p; the SDL port maps
// the window straight onto a videoOut buffer, so any other size is rejected.
constexpr int kFrameWidth = 1920;
constexpr int kFrameHeight = 1080;

}  // namespace

bool App::init() {
    core::logInit(core::Settings::dataDirectory() + "/red-iptv.log");
    LOGI("Red-IPTV starting");

    settings_.load();

    // Audio is initialised separately: a missing audio device must not stop the
    // UI from coming up.
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK) != 0) {
        LOGE("SDL_Init failed: %s", SDL_GetError());
        return false;
    }
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        LOGW("SDL audio unavailable: %s", SDL_GetError());
    }

    window_ = SDL_CreateWindow("Red-IPTV", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
                               kFrameWidth, kFrameHeight, 0);
    if (window_ == nullptr) {
        LOGE("SDL_CreateWindow failed: %s", SDL_GetError());
        return false;
    }

    // The PS4 SDL backend only exposes a window surface, so render through the
    // software renderer and flip with SDL_UpdateWindowSurface.
    windowSurface_ = SDL_GetWindowSurface(window_);
    if (windowSurface_ == nullptr) {
        LOGE("SDL_GetWindowSurface failed: %s", SDL_GetError());
        return false;
    }
    renderer_ = SDL_CreateSoftwareRenderer(windowSurface_);
    if (renderer_ == nullptr) {
        LOGE("SDL_CreateSoftwareRenderer failed: %s", SDL_GetError());
        return false;
    }
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);

    settings_.renderWidth = windowSurface_->w;
    settings_.renderHeight = windowSurface_->h;

    if (!fonts_.load(renderer_, kRegularFont, kBoldFont, settings_.fontScalePercent)) {
        LOGE("fonts missing — check /app0/assets/fonts");
        return false;
    }

    ctx_.renderer = renderer_;
    ctx_.fonts = &fonts_;
    ctx_.theme = &theme_;
    ctx_.images = &images_;
    ctx_.width = settings_.renderWidth;
    ctx_.height = settings_.renderHeight;
    applyTheme();

    input_.open();
    ui::syskeyboard::init();
    tasks_.start(3);
    images_.start(renderer_);

    netReady_ = net::HttpClient::instance().init();
    if (!netReady_) {
        LOGW("http client unavailable — network features are disabled");
    }
    localAddress_ = net::localIpAddress();
    LOGI("local address: %s", localAddress_.c_str());

    player_.init(renderer_);
    player_.setVolume(settings_.volumePercent);

    refreshXtreamProfile();
    applyRendererSettings();

    stack_.push_back(ScreenPtr(new HomeScreen(*this)));
    stack_.back()->onEnter();
    LOGI("init complete: %dx%d, entering main loop", ctx_.width, ctx_.height);
    running_ = true;
    lastFrameMs_ = core::monotonicMs();
    return true;
}

void App::shutdown() {
    settings_.saveIfDirty();
    stack_.clear();
    retired_.clear();

    castTarget_.stop();
    player_.shutdown();
    images_.stop();
    tasks_.stop();
    net::HttpClient::instance().shutdown();
    input_.close();
    fonts_.title.unload();
    fonts_.heading.unload();
    fonts_.body.unload();
    fonts_.small.unload();

    if (renderer_ != nullptr) SDL_DestroyRenderer(renderer_);
    windowSurface_ = nullptr;
    if (window_ != nullptr) SDL_DestroyWindow(window_);
    SDL_Quit();
    LOGI("Red-IPTV stopped");
}

void App::applyTheme() {
    theme_.applyAccent(settings_.accentColor);
    theme_.applyTrueBlack(settings_.trueBlack);
}

void App::applyRendererSettings() {
    if (settings_.deviceUuid.empty()) {
        settings_.deviceUuid = core::makeUuid();
        settings_.markDirty();
    }
    castTarget_.stop();
    if (!settings_.rendererEnabled) return;
    if (!netReady_) {
        LOGW("cast target disabled: the network stack is unavailable");
        return;
    }

    if (castTarget_.start(settings_.rendererName, settings_.deviceUuid, settings_.rendererPort)) {
        LOGI("cast target advertised at %s", castTarget_.descriptionUrl().c_str());
    } else {
        LOGW("cast target could not be started on port %d", settings_.rendererPort);
    }
}

bool App::xtreamConfigured() const { return settings_.activeXtream() != nullptr; }

void App::refreshXtreamProfile() {
    const core::XtreamProfile* profile = settings_.activeXtream();
    if (profile != nullptr) xtream_.configure(*profile);
}

Screen* App::top() { return stack_.empty() ? nullptr : stack_.back().get(); }

void App::push(ScreenPtr screen) {
    if (screen == nullptr) return;
    if (Screen* current = top()) current->onExit();
    stack_.push_back(std::move(screen));
    stack_.back()->onEnter();
}

void App::pop() {
    if (stack_.size() <= 1) return;
    stack_.back()->onExit();
    retired_.push_back(std::move(stack_.back()));
    stack_.pop_back();
    if (Screen* current = top()) current->onEnter();
}

void App::popToRoot() {
    while (stack_.size() > 1) pop();
}

void App::toast(const std::string& message, int milliseconds) {
    toast_.show(message, milliseconds);
}

void App::play(PlayRequest request) {
    if (request.url.empty()) {
        toast("This item has no playable stream");
        return;
    }

    // Detection is a hint (a codec field or a container that implies one), so an
    // unplayable codec is reported before the black screen but never blocks the
    // stream outright.
    const media::Codec codec = request.codecHint.empty()
                                   ? media::codecFromUrl(request.url)
                                   : media::codecFromString(request.codecHint);
    if (!media::codecSupported(codec) && !request.codecAccepted) {
        PlayRequest confirmed = request;
        confirmed.codecAccepted = true;
        dialog_.open(std::string(media::codecName(codec)) + " stream", media::codecNote(codec),
                     {"Play anyway", "Cancel"}, [this, confirmed](int choice) {
                         if (choice == 0) play(confirmed);
                     });
        return;
    }

    nowPlaying_ = std::move(request);
    player_.setVolume(settings_.volumePercent);

    const bool alreadyPlaying = top() != nullptr && top()->fullscreen();
    if (!player_.open(nowPlaying_.url, nowPlaying_.title, false)) {
        dialog_.openMessage("Playback failed", player_.error().empty()
                                                   ? "The stream could not be opened."
                                                   : player_.error());
        return;
    }

    // Resume where the user left off for on-demand content.
    if (settings_.resumePlayback && !nowPlaying_.live && !nowPlaying_.id.empty()) {
        if (const core::HistoryEntry* entry = settings_.findHistory(nowPlaying_.id)) {
            if (entry->positionMs > 30000 && entry->durationMs - entry->positionMs > 60000) {
                player_.seekTo(entry->positionMs);
                toast("Resumed at " + core::formatDuration(entry->positionMs / 1000));
            }
        }
    }

    if (!alreadyPlaying) push(ScreenPtr(new PlayerScreen(*this)));
}

bool App::playNextInQueue() {
    if (nowPlaying_.queue.empty()) return false;
    const size_t next = nowPlaying_.queueIndex + 1;
    if (next >= nowPlaying_.queue.size()) return false;

    PlayRequest request = nowPlaying_.queue[next];
    request.queue = nowPlaying_.queue;
    request.queueIndex = next;
    play(std::move(request));
    return true;
}

void App::pumpEvents() {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_QUIT) {
            running_ = false;
            continue;
        }
        input_.handleEvent(event);
    }
    input_.update();

    ui::Action action = ui::Action::None;
    while (input_.poll(&action)) {
        if (keyboard_.visible()) {
            keyboard_.handleAction(action);
            continue;
        }
        if (dialog_.visible()) {
            dialog_.handleAction(action);
            continue;
        }
        Screen* screen = top();
        if (screen == nullptr) continue;
        if (screen->handleAction(action)) continue;
        if (action == ui::Action::Back) {
            if (stack_.size() > 1) {
                pop();
            } else {
                dialog_.open("Exit Red-IPTV?", {"Keep watching", "Exit to system"}, [this](int choice) {
                    if (choice == 1) running_ = false;
                });
            }
        }
    }
}

void App::pumpCast() {
    if (!castTarget_.running()) return;

    dlna::CastRequest cast;
    while (castTarget_.takeCast(&cast)) {
        ++castCount_;
        LOGI("cast: %s", cast.title.c_str());
        PlayRequest request;
        request.url = cast.url;
        request.title = cast.title.empty() ? "Cast stream" : cast.title;
        request.subtitle = "Cast from the network";
        request.logo = cast.thumbnail;
        request.source = "cast";
        request.id = "cast|" + cast.url;
        request.live = false;
        if (cast.playImmediately && settings_.rendererAutoPlay) {
            play(std::move(request));
        } else {
            nowPlaying_ = std::move(request);
            toast("Cast received: press Cross on the Cast Receiver screen");
        }
    }

    dlna::RemoteEvent event;
    while (castTarget_.takeEvent(&event)) {
        switch (event.command) {
            case dlna::RemoteCommand::Play: player_.resume(); break;
            case dlna::RemoteCommand::Pause: player_.pause(); break;
            case dlna::RemoteCommand::Stop: player_.close(); break;
            case dlna::RemoteCommand::Seek: player_.seekTo(event.argumentMs); break;
            case dlna::RemoteCommand::Next: playNextInQueue(); break;
            case dlna::RemoteCommand::Previous: player_.seekTo(0); break;
            case dlna::RemoteCommand::SetVolume:
                settings_.volumePercent = event.volumePercent;
                settings_.markDirty();
                player_.setVolume(event.volumePercent);
                break;
            case dlna::RemoteCommand::SetMute: player_.setMuted(event.mute); break;
        }
    }

    dlna::TransportState state = dlna::TransportState::NoMediaPresent;
    switch (player_.state()) {
        case media::PlayerState::Playing: state = dlna::TransportState::Playing; break;
        case media::PlayerState::Paused: state = dlna::TransportState::PausedPlayback; break;
        case media::PlayerState::Opening:
        case media::PlayerState::Buffering: state = dlna::TransportState::Transitioning; break;
        case media::PlayerState::Ended:
        case media::PlayerState::Error:
        case media::PlayerState::Idle: state = dlna::TransportState::Stopped; break;
    }
    castTarget_.setStatus(state, player_.positionMs(), player_.durationMs());
}

void App::drawChrome(Screen& screen) {
    const ui::Theme& theme = theme_;
    const int headerHeight = 92;
    const int footerHeight = 46;

    // Header: title, breadcrumb subtitle, portal/cast status and clock.
    const SDL_Rect header{0, 0, ctx_.width, headerHeight};
    ui::fillRect(renderer_, header, theme.background);
    fonts_.title.draw(screen.title(), 40, 18, theme.text, ui::Align::Left, ctx_.width - 420);
    const std::string subtitle = screen.subtitle();
    if (!subtitle.empty()) {
        fonts_.small.draw(subtitle, 42, 20 + fonts_.title.lineHeight(), theme.textDim,
                          ui::Align::Left, ctx_.width - 420);
    }
    const SDL_Rect underline{40, headerHeight - 10, 76, 4};
    ui::fillRoundedRect(renderer_, underline, 2, theme.accent);

    int statusX = ctx_.width - 40;
    if (settings_.showClock) {
        const std::string clock = core::formatClock(static_cast<int64_t>(time(nullptr)));
        fonts_.body.draw(clock, statusX, 22, theme.textDim, ui::Align::Right);
        statusX -= fonts_.body.measure(clock) + 24;
    }
    if (settings_.showFps) {
        char buffer[32];
        snprintf(buffer, sizeof(buffer), "%.0f fps", fps_);
        fonts_.small.draw(buffer, statusX, 26, theme.textFaint, ui::Align::Right);
        statusX -= fonts_.small.measure(buffer) + 20;
    }
    if (castTarget_.running()) {
        const SDL_Rect icon{statusX - 26, 24, 24, 18};
        ui::drawIcon(renderer_, ui::Icon::Cast, icon, theme.accent);
        statusX -= 40;
    }
    if (tasks_.busy()) {
        fonts_.small.draw("working...", statusX, 26, theme.textFaint, ui::Align::Right);
    }

    const SDL_Rect body{40, headerHeight, ctx_.width - 80, ctx_.height - headerHeight - footerHeight};
    screen.render(ctx_, body);

    const SDL_Rect footer{40, ctx_.height - footerHeight, ctx_.width - 80, footerHeight};
    std::vector<std::pair<std::string, std::string>> hints = screen.hints();
    if (stack_.size() > 1) hints.push_back({"circle", "Back"});
    ui::drawButtonHints(ctx_, footer, hints);
}

void App::run() {
    while (running_) {
        const uint64_t now = core::monotonicMs();
        const uint64_t delta = now - lastFrameMs_;
        lastFrameMs_ = now;
        if (delta > 0) fps_ = fps_ * 0.9f + (1000.0f / static_cast<float>(delta)) * 0.1f;

        pumpEvents();
        tasks_.drain();
        images_.pump();
        pumpCast();
        player_.update();

        if (Screen* screen = top()) screen->update();

        ui::fillRect(renderer_, SDL_Rect{0, 0, ctx_.width, ctx_.height}, theme_.background);
        SDL_SetRenderDrawColor(renderer_, theme_.background.r, theme_.background.g,
                               theme_.background.b, 255);
        SDL_RenderClear(renderer_);

        if (Screen* screen = top()) {
            if (screen->fullscreen()) {
                screen->render(ctx_, SDL_Rect{0, 0, ctx_.width, ctx_.height});
            } else {
                drawChrome(*screen);
            }
        }

        keyboard_.render(ctx_);
        dialog_.render(ctx_);
        toast_.render(ctx_);
        SDL_RenderPresent(renderer_);
        SDL_UpdateWindowSurface(window_);
        if (!firstFramePresented_) {
            firstFramePresented_ = true;
            LOGI("ui: first frame presented");
        }

        retired_.clear();
        settings_.saveIfDirty();
    }
}

}  // namespace app
