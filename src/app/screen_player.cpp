#include <algorithm>

#include "app/app.h"
#include "app/screens.h"
#include "core/log.h"
#include "core/util.h"

namespace app {
namespace {

constexpr uint64_t kProgressSaveIntervalMs = 10000;

const char* stateLabel(media::PlayerState state) {
    switch (state) {
        case media::PlayerState::Idle: return "Stopped";
        case media::PlayerState::Opening: return "Opening";
        case media::PlayerState::Buffering: return "Buffering";
        case media::PlayerState::Playing: return "Playing";
        case media::PlayerState::Paused: return "Paused";
        case media::PlayerState::Ended: return "Finished";
        case media::PlayerState::Error: return "Error";
    }
    return "";
}

}  // namespace

PlayerScreen::PlayerScreen(App& app) : Screen(app) {}

void PlayerScreen::onEnter() { showOsd(); }

void PlayerScreen::onExit() {
    saveProgress();
    app_.player().close();
}

void PlayerScreen::showOsd() {
    osdUntil_ = core::monotonicMs() +
                static_cast<uint64_t>(std::max(2, app_.settings().osdTimeoutSeconds)) * 1000;
}

void PlayerScreen::saveProgress() {
    const PlayRequest& item = app_.nowPlaying();
    media::Player& player = app_.player();
    if (item.id.empty() || item.live || player.positionMs() <= 0) return;

    core::HistoryEntry entry;
    entry.id = item.id;
    entry.title = item.title;
    entry.url = item.url;
    entry.source = item.source;
    entry.positionMs = player.positionMs();
    entry.durationMs = player.durationMs();
    entry.timestamp = static_cast<int64_t>(time(nullptr));
    app_.settings().recordHistory(entry);
    lastSaveMs_ = core::monotonicMs();
}

void PlayerScreen::update() {
    media::Player& player = app_.player();

    if (core::monotonicMs() - lastSaveMs_ > kProgressSaveIntervalMs) saveProgress();

    if (player.state() == media::PlayerState::Ended) {
        if (app_.settings().autoplayNext && app_.playNextInQueue()) {
            showOsd();
            return;
        }
        app_.pop();
        return;
    }
    if (player.state() == media::PlayerState::Error) {
        const std::string error = player.error();
        app_.pop();
        app_.dialog().openMessage("Playback error",
                                  error.empty() ? "The stream stopped unexpectedly." : error);
    }
}

bool PlayerScreen::handleAction(ui::Action action) {
    media::Player& player = app_.player();
    const core::Settings& settings = app_.settings();
    showOsd();

    switch (action) {
        case ui::Action::Confirm:
            player.togglePause();
            return true;
        case ui::Action::Left:
            player.seekRelative(-settings.seekStepSeconds);
            return true;
        case ui::Action::Right:
            player.seekRelative(settings.seekStepSeconds);
            return true;
        case ui::Action::JumpBack:
            player.seekRelative(-90);
            return true;
        case ui::Action::JumpForward:
            player.seekRelative(90);
            return true;
        case ui::Action::Up:
            app_.settings().volumePercent = std::min(100, settings.volumePercent + 5);
            app_.settings().markDirty();
            player.setVolume(app_.settings().volumePercent);
            return true;
        case ui::Action::Down:
            app_.settings().volumePercent = std::max(0, settings.volumePercent - 5);
            app_.settings().markDirty();
            player.setVolume(app_.settings().volumePercent);
            return true;
        case ui::Action::PageDown:
            if (!app_.playNextInQueue()) app_.toast("Nothing queued after this");
            return true;
        case ui::Action::Favorite: {
            const PlayRequest& item = app_.nowPlaying();
            if (item.id.empty()) return true;
            core::FavoriteEntry entry;
            entry.id = item.id;
            entry.title = item.title;
            entry.url = item.url;
            entry.logo = item.logo;
            entry.source = item.source;
            app_.settings().toggleFavorite(entry);
            app_.toast(app_.settings().isFavorite(entry.id) ? "Added to favorites"
                                                            : "Removed from favorites");
            return true;
        }
        case ui::Action::Context: {
            const int mode = (static_cast<int>(app_.settings().aspectMode) + 1) % 4;
            app_.settings().aspectMode = static_cast<core::AspectMode>(mode);
            app_.settings().markDirty();
            app_.toast("Aspect: " + std::to_string(mode));
            return true;
        }
        case ui::Action::Menu:
            app_.dialog().open(app_.nowPlaying().title,
                               {"Resume", "Restart from beginning", "Stop playback"},
                               [this](int choice) {
                                   if (choice == 1) app_.player().seekTo(0);
                                   if (choice == 2) app_.pop();
                               });
            return true;
        default:
            return false;
    }
}

void PlayerScreen::render(const ui::UiContext& ctx, const SDL_Rect& body) {
    const ui::Theme& theme = *ctx.theme;
    media::Player& player = app_.player();
    const PlayRequest& item = app_.nowPlaying();

    ui::fillRect(ctx.renderer, body, ui::rgba(0, 0, 0));
    player.render(body, app_.settings().aspectMode);

    if (player.state() == media::PlayerState::Opening ||
        player.state() == media::PlayerState::Buffering) {
        ui::drawSpinner(ctx, body, player.state() == media::PlayerState::Opening
                                       ? "Opening " + item.title
                                       : "Buffering...");
    }

    // Subtitles sit above the OSD so they stay readable.
    if (app_.settings().subtitlesEnabled && !player.subtitle().empty()) {
        int y = body.y + body.h - 150;
        const std::vector<std::string> lines = ctx.fonts->heading.wrap(player.subtitle(), body.w - 200);
        for (const std::string& line : lines) {
            ctx.fonts->heading.draw(line, body.x + body.w / 2, y, theme.text, ui::Align::Center);
            y += ctx.fonts->heading.lineHeight();
        }
    }

    const bool paused = player.state() == media::PlayerState::Paused;
    if (core::monotonicMs() > osdUntil_ && !paused) return;

    const int osdHeight = 168;
    const SDL_Rect osd{0, ctx.height - osdHeight, ctx.width, osdHeight};
    ui::fillVerticalGradient(ctx.renderer, osd, ui::rgba(0, 0, 0, 0), ui::rgba(0, 0, 0, 235));

    const int left = 48;
    ctx.fonts->heading.draw(item.title, left, osd.y + 26, theme.text, ui::Align::Left,
                            ctx.width - 300);
    std::string meta = stateLabel(player.state());
    if (!item.subtitle.empty()) meta += "  ·  " + item.subtitle;
    if (player.videoWidth() > 0) {
        meta += "  ·  " + std::to_string(player.videoWidth()) + "x" +
                std::to_string(player.videoHeight());
    }
    meta += "  ·  vol " + std::to_string(app_.settings().volumePercent) + "%";
    ctx.fonts->small.draw(meta, left, osd.y + 30 + ctx.fonts->heading.lineHeight(), theme.textDim,
                          ui::Align::Left, ctx.width - 300);

    if (item.live || player.durationMs() <= 0) {
        const SDL_Rect badge{ctx.width - 148, osd.y + 28, 100, 30};
        ui::fillRoundedRect(ctx.renderer, badge, 15, theme.accent);
        ctx.fonts->small.draw("LIVE", badge.x + badge.w / 2, badge.y + 5, theme.text,
                              ui::Align::Center);
    } else {
        const float progress = static_cast<float>(player.positionMs()) /
                               static_cast<float>(std::max<int64_t>(1, player.durationMs()));
        const SDL_Rect bar{left, osd.y + osdHeight - 52, ctx.width - left * 2, 8};
        ui::drawProgressBar(ctx.renderer, bar, progress, theme.surfaceAlt, theme.accent);
        ctx.fonts->small.draw(core::formatDuration(player.positionMs() / 1000), bar.x,
                              bar.y + 14, theme.textDim);
        ctx.fonts->small.draw(core::formatDuration(player.durationMs() / 1000), bar.x + bar.w,
                              bar.y + 14, theme.textDim, ui::Align::Right);
    }

    const SDL_Rect icon{ctx.width - 220, osd.y + 28, 26, 28};
    ui::drawIcon(ctx.renderer, paused ? ui::Icon::Pause : ui::Icon::Play, icon, theme.accent);

    ui::drawButtonHints(ctx, SDL_Rect{left, osd.y + osdHeight - 26, ctx.width - left * 2, 24},
                        {{"cross", paused ? "Resume" : "Pause"},
                         {"dpad-lr", "Seek"},
                         {"dpad-ud", "Volume"},
                         {"square", "Favorite"},
                         {"triangle", "Aspect"},
                         {"l2,r2", "Jump"},
                         {"r1", "Next"},
                         {"circle", "Stop"}});
}

}  // namespace app
