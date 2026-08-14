#pragma once

#include <SDL2/SDL.h>

#include <memory>
#include <string>
#include <vector>

#include "app/screen.h"
#include "core/settings.h"
#include "core/tasks.h"
#include "dlna/renderer.h"
#include "iptv/xtream.h"
#include "media/player.h"
#include "ui/font.h"
#include "ui/gfx.h"
#include "ui/input.h"
#include "ui/theme.h"
#include "ui/widgets.h"

namespace app {

// A single item handed to the player, together with everything needed for
// favourites, resume and the OSD.
struct PlayRequest {
    std::string url;
    std::string title;
    std::string subtitle;
    std::string logo;
    std::string source = "iptv";  // iptv | vod | series | dlna | usb | cast
    std::string id;               // stable favourite/history key
    bool live = false;
    // Codec string from the playlist/portal metadata, when it exposes one.
    std::string codecHint;
    // Set once the user confirmed a codec the console cannot decode.
    bool codecAccepted = false;
    // Optional queue used by "play next" (VOD episodes, USB folders).
    std::vector<PlayRequest> queue;
    size_t queueIndex = 0;
};

class App {
public:
    bool init();
    void shutdown();
    void run();
    void quit() { running_ = false; }

    // Services shared by the screens.
    core::Settings& settings() { return settings_; }
    core::TaskRunner& tasks() { return tasks_; }
    iptv::XtreamClient& xtream() { return xtream_; }
    media::Player& player() { return player_; }
    dlna::MediaRenderer& castTarget() { return castTarget_; }
    ui::ImageCache& images() { return images_; }
    const ui::UiContext& ctx() const { return ctx_; }
    ui::Theme& theme() { return theme_; }
    ui::Keyboard& keyboard() { return keyboard_; }
    ui::Dialog& dialog() { return dialog_; }

    // Navigation.
    void push(ScreenPtr screen);
    void pop();
    void popToRoot();
    void toast(const std::string& message, int milliseconds = 2600);

    // Playback entry point used by every browser screen.
    void play(PlayRequest request);
    const PlayRequest& nowPlaying() const { return nowPlaying_; }
    PlayRequest& mutableNowPlaying() { return nowPlaying_; }
    bool playNextInQueue();

    // Applies theme/renderer/font settings after the settings screen changes them.
    void applyTheme();
    void applyRendererSettings();
    bool xtreamConfigured() const;
    // (Re)configures the Xtream client from the active profile.
    void refreshXtreamProfile();

    std::string localAddress() const { return localAddress_; }
    int castClients() const { return castCount_; }

private:
    void pumpEvents();
    void pumpCast();
    void drawChrome(Screen& screen);
    Screen* top();

    bool running_ = false;
    bool netReady_ = false;
    bool firstFramePresented_ = false;
    SDL_Window* window_ = nullptr;
    SDL_Surface* windowSurface_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;

    core::Settings settings_;
    core::TaskRunner tasks_;
    iptv::XtreamClient xtream_;
    media::Player player_;
    dlna::MediaRenderer castTarget_;

    ui::FontSet fonts_;
    ui::Theme theme_;
    ui::ImageCache images_;
    ui::Input input_;
    ui::Toast toast_;
    ui::Dialog dialog_;
    ui::Keyboard keyboard_;
    ui::UiContext ctx_;

    std::vector<ScreenPtr> stack_;
    std::vector<ScreenPtr> retired_;  // popped screens destroyed after the frame
    PlayRequest nowPlaying_;
    std::string localAddress_;
    int castCount_ = 0;
    float fps_ = 0.0f;
    uint64_t lastFrameMs_ = 0;
};

}  // namespace app
