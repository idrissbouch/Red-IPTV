#include <algorithm>
#include <memory>

#include "app/app.h"
#include "app/screens.h"
#include "core/log.h"
#include "core/util.h"

namespace app {
namespace {

const char* aspectName(core::AspectMode mode) {
    switch (mode) {
        case core::AspectMode::Fit: return "Fit (keep aspect)";
        case core::AspectMode::Fill: return "Fill screen";
        case core::AspectMode::Stretch: return "Stretch";
        case core::AspectMode::Zoom: return "Zoom 108%";
    }
    return "Fit";
}

const uint32_t kAccents[] = {0xFFE00A1E, 0xFF00A0FF, 0xFF00D08A, 0xFFFFB000, 0xFFB050FF,
                             0xFFF0F0F0};

std::string onOff(bool value) { return value ? "On" : "Off"; }

}  // namespace

SettingsScreen::SettingsScreen(App& app) : Screen(app) {}

std::string SettingsScreen::subtitle() const {
    const core::XtreamProfile* profile = app_.settings().activeXtream();
    return profile != nullptr ? "Active portal: " + profile->name : "No active portal";
}

void SettingsScreen::onEnter() { rebuild(); }

void SettingsScreen::rebuild() {
    core::Settings& s = app_.settings();
    entries_.clear();

    entries_.push_back({Row::Portal, "PORTALS", "", "", true});
    const core::XtreamProfile* active = s.activeXtream();
    entries_.push_back({Row::Portal, "Active portal",
                        active != nullptr ? active->name + "  (" + active->server + ")"
                                          : "None — add one below",
                        "Left/Right switches portal, X edits it", false});
    entries_.push_back({Row::AddPortal, "Add Xtream portal", "", "Server URL, username, password",
                        false});
    entries_.push_back({Row::TestPortal, "Test connection", "", "Authenticates and shows the account status", false});
    entries_.push_back({Row::RemovePortal, "Remove active portal", "", "", false});
    entries_.push_back({Row::Playlist, "Add M3U playlist",
                        std::to_string(s.playlists.size()) + " saved",
                        "Any http(s) or USB .m3u/.m3u8 URL", false});

    entries_.push_back({Row::UsbRoot, "STORAGE", "", "", true});
    entries_.push_back({Row::UsbRoot, "Default USB path", s.usbRoot, "Where the USB browser opens", false});

    entries_.push_back({Row::Renderer, "CAST RECEIVER", "", "", true});
    entries_.push_back({Row::Renderer, "DLNA receiver", onOff(s.rendererEnabled),
                        "Lets phones and PCs cast to the console", false});
    entries_.push_back({Row::RendererName, "Device name", s.rendererName, "", false});
    entries_.push_back({Row::RendererPort, "Port", std::to_string(s.rendererPort), "", false});

    entries_.push_back({Row::Aspect, "PLAYBACK", "", "", true});
    entries_.push_back({Row::Aspect, "Aspect ratio", aspectName(s.aspectMode), "", false});
    entries_.push_back({Row::Volume, "Volume", std::to_string(s.volumePercent) + "%", "", false});
    entries_.push_back({Row::SeekStep, "Seek step", std::to_string(s.seekStepSeconds) + " s", "", false});
    entries_.push_back({Row::Subtitles, "Subtitles", onOff(s.subtitlesEnabled), "", false});
    entries_.push_back({Row::Resume, "Resume where I left off", onOff(s.resumePlayback), "", false});
    entries_.push_back({Row::Autoplay, "Autoplay next item", onOff(s.autoplayNext), "", false});

    entries_.push_back({Row::TrueBlack, "DISPLAY", "", "", true});
    entries_.push_back({Row::TrueBlack, "AMOLED true black", onOff(s.trueBlack), "", false});
    char accent[16];
    snprintf(accent, sizeof(accent), "#%06X", s.accentColor & 0xFFFFFF);
    entries_.push_back({Row::Accent, "Accent color", accent, "", false});
    entries_.push_back({Row::FontScale, "Text size", std::to_string(s.fontScalePercent) + "%",
                        "Applied after restarting the app", false});
    entries_.push_back({Row::Clock, "Show clock", onOff(s.showClock), "", false});
    entries_.push_back({Row::Fps, "Show FPS", onOff(s.showFps), "", false});

    entries_.push_back({Row::ClearFavorites, "DATA", "", "", true});
    entries_.push_back({Row::ClearFavorites, "Clear favorites",
                        std::to_string(s.favorites.size()) + " saved", "", false});
    entries_.push_back({Row::ClearHistory, "Clear watch history",
                        std::to_string(s.history.size()) + " entries", "", false});
    entries_.push_back({Row::ViewLog, "View log", "", "Last lines from the app log", false});
    entries_.push_back({Row::About, "About Red-IPTV", "IDrissx", "", false});

    selected_ = std::max(0, std::min(selected_, static_cast<int>(entries_.size()) - 1));
    if (entries_[static_cast<size_t>(selected_)].header) ++selected_;
}

void SettingsScreen::editPortal(int index) {
    core::Settings& s = app_.settings();
    const bool creating = index < 0 || index >= static_cast<int>(s.profiles.size());
    auto profile = std::make_shared<core::XtreamProfile>();
    if (!creating) *profile = s.profiles[static_cast<size_t>(index)];

    // Chained keyboards: server -> username -> password -> name.
    app_.keyboard().open("Portal URL (http://host:port)", profile->server, false,
                         [this, profile, index, creating](const std::string& server) {
        profile->server = core::trim(server);
        if (profile->server.empty()) return;
        app_.keyboard().open("Username", profile->username, false,
                             [this, profile, index, creating](const std::string& username) {
            profile->username = core::trim(username);
            app_.keyboard().open("Password", std::string(), true,
                                 [this, profile, index, creating](const std::string& password) {
                if (!password.empty()) profile->password = password;
                app_.keyboard().open("Display name", profile->name.empty() ? "My portal" : profile->name,
                                     false,
                                     [this, profile, index, creating](const std::string& name) {
                    profile->name = core::trim(name).empty() ? "Portal" : core::trim(name);
                    core::Settings& settings = app_.settings();
                    if (creating) {
                        settings.profiles.push_back(*profile);
                        settings.activeProfile = static_cast<int>(settings.profiles.size()) - 1;
                    } else {
                        settings.profiles[static_cast<size_t>(index)] = *profile;
                        settings.activeProfile = index;
                    }
                    settings.markDirty();
                    settings.save();
                    app_.refreshXtreamProfile();
                    app_.toast("Portal saved");
                    rebuild();
                });
            });
        });
    });
}

void SettingsScreen::activate(Row row) {
    core::Settings& s = app_.settings();

    switch (row) {
        case Row::Portal:
            editPortal(s.activeProfile);
            break;
        case Row::AddPortal:
            editPortal(-1);
            break;
        case Row::RemovePortal: {
            if (s.activeProfile < 0 || s.activeProfile >= static_cast<int>(s.profiles.size())) {
                app_.toast("No portal selected");
                break;
            }
            const std::string name = s.profiles[static_cast<size_t>(s.activeProfile)].name;
            app_.dialog().open("Remove \"" + name + "\"?", {"Cancel", "Remove"}, [this](int choice) {
                if (choice != 1) return;
                core::Settings& settings = app_.settings();
                settings.profiles.erase(settings.profiles.begin() + settings.activeProfile);
                settings.activeProfile = settings.profiles.empty() ? -1 : 0;
                settings.markDirty();
                settings.save();
                app_.refreshXtreamProfile();
                rebuild();
            });
            break;
        }
        case Row::TestPortal: {
            if (!app_.xtreamConfigured()) {
                app_.toast("Add a portal first");
                break;
            }
            app_.refreshXtreamProfile();
            auto info = std::make_shared<iptv::AccountInfo>();
            app_.toast("Contacting the portal...");
            app_.tasks().post([this, info] { *info = app_.xtream().authenticate(); },
                              [this, info] {
                                  if (!info->authenticated) {
                                      app_.dialog().openMessage(
                                          "Portal test failed",
                                          info->message.empty()
                                              ? "The portal did not authorise these credentials."
                                              : info->message);
                                      return;
                                  }
                                  std::string body = "User: " + info->username + "\n";
                                  body += "Status: " + info->status + "\n";
                                  if (!info->expiryDate.empty()) body += "Expires: " + info->expiryDate + "\n";
                                  if (!info->maxConnections.empty()) {
                                      body += "Connections: " + info->activeConnections + " / " +
                                              info->maxConnections + "\n";
                                  }
                                  if (info->trial) body += "Trial account";
                                  app_.dialog().openMessage("Portal connected", body);
                              });
            break;
        }
        case Row::Playlist:
            app_.keyboard().open("Playlist URL (.m3u / .m3u8)", std::string(), false,
                                 [this](const std::string& url) {
                                     const std::string trimmed = core::trim(url);
                                     if (trimmed.empty()) return;
                                     core::PlaylistProfile playlist;
                                     playlist.name = core::fileName(trimmed);
                                     playlist.url = trimmed;
                                     app_.settings().playlists.push_back(playlist);
                                     app_.settings().markDirty();
                                     app_.settings().save();
                                     app_.toast("Playlist saved");
                                     rebuild();
                                 });
            break;
        case Row::UsbRoot:
            app_.keyboard().open("Default USB path", s.usbRoot, false, [this](const std::string& path) {
                app_.settings().usbRoot = core::trim(path);
                app_.settings().markDirty();
                rebuild();
            });
            break;
        case Row::RendererName:
            app_.keyboard().open("Cast device name", s.rendererName, false,
                                 [this](const std::string& name) {
                                     app_.settings().rendererName =
                                         core::trim(name).empty() ? "Red-IPTV (PS4)" : core::trim(name);
                                     app_.settings().markDirty();
                                     app_.applyRendererSettings();
                                     rebuild();
                                 });
            break;
        case Row::Renderer:
            s.rendererEnabled = !s.rendererEnabled;
            s.markDirty();
            app_.applyRendererSettings();
            rebuild();
            break;
        case Row::Subtitles: s.subtitlesEnabled = !s.subtitlesEnabled; s.markDirty(); rebuild(); break;
        case Row::Resume: s.resumePlayback = !s.resumePlayback; s.markDirty(); rebuild(); break;
        case Row::Autoplay: s.autoplayNext = !s.autoplayNext; s.markDirty(); rebuild(); break;
        case Row::TrueBlack:
            s.trueBlack = !s.trueBlack;
            s.markDirty();
            app_.applyTheme();
            rebuild();
            break;
        case Row::Clock: s.showClock = !s.showClock; s.markDirty(); rebuild(); break;
        case Row::Fps: s.showFps = !s.showFps; s.markDirty(); rebuild(); break;
        case Row::ClearFavorites:
            app_.dialog().open("Clear all favorites?", {"Cancel", "Clear"}, [this](int choice) {
                if (choice != 1) return;
                app_.settings().favorites.clear();
                app_.settings().markDirty();
                app_.settings().save();
                rebuild();
            });
            break;
        case Row::ClearHistory:
            app_.dialog().open("Clear watch history?", {"Cancel", "Clear"}, [this](int choice) {
                if (choice != 1) return;
                app_.settings().history.clear();
                app_.settings().markDirty();
                app_.settings().save();
                rebuild();
            });
            break;
        case Row::ViewLog: {
            const std::vector<std::string> lines = core::logTail(14);
            std::string body;
            for (const std::string& line : lines) body += line + "\n";
            app_.dialog().openMessage("Log", body.empty() ? "The log is empty." : body);
            break;
        }
        case Row::About:
            app_.push(ScreenPtr(new AboutScreen(app_)));
            break;
        default:
            adjust(row, 1);
            break;
    }
}

void SettingsScreen::adjust(Row row, int delta) {
    core::Settings& s = app_.settings();

    switch (row) {
        case Row::Portal: {
            if (s.profiles.empty()) return;
            const int count = static_cast<int>(s.profiles.size());
            s.activeProfile = (s.activeProfile + delta + count) % count;
            s.markDirty();
            app_.refreshXtreamProfile();
            break;
        }
        case Row::RendererPort:
            s.rendererPort = std::max(1024, std::min(s.rendererPort + delta * 1, 65535));
            s.markDirty();
            app_.applyRendererSettings();
            break;
        case Row::Aspect: {
            const int mode = (static_cast<int>(s.aspectMode) + delta + 4) % 4;
            s.aspectMode = static_cast<core::AspectMode>(mode);
            s.markDirty();
            break;
        }
        case Row::Volume:
            s.volumePercent = std::max(0, std::min(s.volumePercent + delta * 5, 100));
            s.markDirty();
            app_.player().setVolume(s.volumePercent);
            break;
        case Row::SeekStep: {
            static const int steps[] = {5, 10, 15, 30, 60};
            int index = 1;
            for (int i = 0; i < 5; ++i) {
                if (steps[i] == s.seekStepSeconds) index = i;
            }
            index = std::max(0, std::min(index + delta, 4));
            s.seekStepSeconds = steps[index];
            s.markDirty();
            break;
        }
        case Row::Accent: {
            const int count = static_cast<int>(sizeof(kAccents) / sizeof(kAccents[0]));
            int index = 0;
            for (int i = 0; i < count; ++i) {
                if (kAccents[i] == s.accentColor) index = i;
            }
            index = (index + delta + count) % count;
            s.accentColor = kAccents[index];
            s.markDirty();
            app_.applyTheme();
            break;
        }
        case Row::FontScale:
            s.fontScalePercent = std::max(80, std::min(s.fontScalePercent + delta * 10, 150));
            s.markDirty();
            break;
        case Row::Renderer:
        case Row::Subtitles:
        case Row::Resume:
        case Row::Autoplay:
        case Row::TrueBlack:
        case Row::Clock:
        case Row::Fps:
            activate(row);
            return;
        default:
            return;
    }
    rebuild();
}

bool SettingsScreen::handleAction(ui::Action action) {
    const int count = static_cast<int>(entries_.size());
    const auto step = [this, count](int delta) {
        int index = selected_;
        do {
            index = (index + delta + count) % count;
        } while (entries_[static_cast<size_t>(index)].header);
        selected_ = index;
    };

    switch (action) {
        case ui::Action::Up: step(-1); return true;
        case ui::Action::Down: step(1); return true;
        case ui::Action::PageUp: for (int i = 0; i < 5; ++i) step(-1); return true;
        case ui::Action::PageDown: for (int i = 0; i < 5; ++i) step(1); return true;
        case ui::Action::Left: adjust(entries_[static_cast<size_t>(selected_)].row, -1); return true;
        case ui::Action::Right: adjust(entries_[static_cast<size_t>(selected_)].row, 1); return true;
        case ui::Action::Confirm: activate(entries_[static_cast<size_t>(selected_)].row); return true;
        case ui::Action::Back:
            app_.settings().save();
            return false;
        default:
            return false;
    }
}

void SettingsScreen::render(const ui::UiContext& ctx, const SDL_Rect& body) {
    const ui::Theme& theme = *ctx.theme;
    const int rowHeight = 52;
    const int visibleRows = body.h / rowHeight;

    if (selected_ < scroll_) scroll_ = selected_;
    if (selected_ >= scroll_ + visibleRows) scroll_ = selected_ - visibleRows + 1;
    scroll_ = std::max(0, std::min(scroll_, std::max(0, static_cast<int>(entries_.size()) - visibleRows)));

    for (int row = 0; row < visibleRows; ++row) {
        const int index = scroll_ + row;
        if (index >= static_cast<int>(entries_.size())) break;
        const Entry& entry = entries_[static_cast<size_t>(index)];
        const SDL_Rect rect{body.x, body.y + row * rowHeight, body.w, rowHeight - 4};

        if (entry.header) {
            ctx.fonts->small.draw(entry.label, rect.x + 4, rect.y + 14, theme.accent);
            const SDL_Rect line{rect.x + ctx.fonts->small.measure(entry.label) + 16, rect.y + 24,
                                rect.w - ctx.fonts->small.measure(entry.label) - 20, 1};
            ui::fillRect(ctx.renderer, line, theme.outline);
            continue;
        }

        const bool focused = index == selected_;
        if (focused) {
            ui::fillRoundedRect(ctx.renderer, rect, 10, theme.surfaceAlt);
            const SDL_Rect marker{rect.x, rect.y + 8, 4, rect.h - 16};
            ui::fillRoundedRect(ctx.renderer, marker, 2, theme.accent);
        }

        ctx.fonts->body.draw(entry.label, rect.x + 20, rect.y + 10,
                             focused ? theme.text : theme.textDim, ui::Align::Left, rect.w / 2);
        if (!entry.value.empty()) {
            ctx.fonts->body.draw(entry.value, rect.x + rect.w - 20, rect.y + 10,
                                 focused ? theme.accent : theme.textDim, ui::Align::Right,
                                 rect.w / 2 - 40);
        }
        if (focused && !entry.hint.empty()) {
            ctx.fonts->small.draw(entry.hint, rect.x + 20, rect.y + 10 + ctx.fonts->body.lineHeight() - 6,
                                  theme.textFaint, ui::Align::Left, rect.w - 60);
        }
    }
}

std::vector<std::pair<std::string, std::string>> SettingsScreen::hints() const {
    return {{"cross", "Change"}, {"dpad-lr", "Adjust"}};
}

// ------------------------------------------------------------------ about

bool AboutScreen::handleAction(ui::Action action) {
    if (action == ui::Action::Menu) {
        app_.toast("Red-IPTV · built with the OpenOrbis PS4 Toolchain");
        return true;
    }
    return false;
}

void AboutScreen::render(const ui::UiContext& ctx, const SDL_Rect& body) {
    const ui::Theme& theme = *ctx.theme;

    const SDL_Rect card{body.x, body.y, body.w, 168};
    ui::fillRoundedRect(ctx.renderer, card, 16, theme.surface);
    const SDL_Rect logo{card.x + 36, card.y + 44, 80, 80};
    ui::fillRoundedRect(ctx.renderer, logo, 40, theme.background);
    ui::strokeRect(ctx.renderer, logo, theme.accent);
    const SDL_Rect play{logo.x + 30, logo.y + 24, 26, 32};
    ui::drawIcon(ctx.renderer, ui::Icon::Play, play, theme.accent);

    ctx.fonts->title.draw("Red-IPTV", card.x + 148, card.y + 34, theme.text);
    ctx.fonts->heading.draw("All-in-one media hub for jailbroken PS4", card.x + 150,
                            card.y + 38 + ctx.fonts->title.lineHeight(), theme.textDim);
    ctx.fonts->body.draw("Developer: IDrissx", card.x + 150,
                         card.y + 42 + ctx.fonts->title.lineHeight() +
                             ctx.fonts->heading.lineHeight(),
                         theme.accent);

    int y = card.y + card.h + 22;
    const std::vector<std::pair<std::string, std::string>> facts = {
        {"Version", "1.00"},
        {"Toolchain", "OpenOrbis PS4 Toolchain (clang 18 / LLD)"},
        {"Playback", "libSceAvPlayer — HLS, TS, MP4, MKV, local files"},
        {"IPTV", "Xtream Codes API: live, VOD, series, EPG"},
        {"DLNA", "UPnP MediaServer browser + MediaRenderer cast target"},
        {"Storage", "USB / internal media browser"},
        {"UI", "SDL2 + FreeType, AMOLED-black theme"},
        {"Config", core::Settings::dataDirectory()},
    };
    for (const auto& fact : facts) {
        ctx.fonts->body.draw(fact.first, body.x + 4, y, theme.textFaint, ui::Align::Left, 220);
        ctx.fonts->body.draw(fact.second, body.x + 240, y, theme.text, ui::Align::Left, body.w - 260);
        y += ctx.fonts->body.lineHeight() + 6;
    }

    y += 12;
    ctx.fonts->heading.draw("Controls", body.x + 4, y, theme.text);
    y += ctx.fonts->heading.lineHeight() + 6;
    const std::vector<std::pair<ui::PadButton, std::string>> controls = {
        {ui::PadButton::Cross, "Select / play / pause"},
        {ui::PadButton::Circle, "Back / stop"},
        {ui::PadButton::Square, "Favourite / delete"},
        {ui::PadButton::Triangle, "Guide, plot, aspect ratio"},
        {ui::PadButton::Dpad, "Navigate"},
        {ui::PadButton::DpadLeftRight, "Seek while playing"},
        {ui::PadButton::DpadUpDown, "Volume while playing"},
        {ui::PadButton::L1, "Page up / previous season"},
        {ui::PadButton::R1, "Page down / next item"},
        {ui::PadButton::L2, "Jump back"},
        {ui::PadButton::R2, "Jump forward"},
        {ui::PadButton::Options, "Context menu / search / refresh"},
        {ui::PadButton::Touchpad, "Toggle the on-screen display"},
    };
    const int columnWidth = body.w / 2;
    for (size_t i = 0; i < controls.size(); ++i) {
        const int column = static_cast<int>(i) % 2;
        const int row = static_cast<int>(i) / 2;
        const int rowY = y + row * 34;
        const int badgeX = body.x + 4 + column * columnWidth;
        const int width = ui::drawPadBadge(ctx, controls[i].first, badgeX, rowY, 26);
        ctx.fonts->small.draw(controls[i].second, badgeX + width + 12, rowY + 4, theme.textDim,
                              ui::Align::Left, columnWidth - width - 30);
    }
    y += static_cast<int>((controls.size() + 1) / 2) * 34 + 12;

    const std::string credit =
        "Thanks to the OpenOrbis team for the toolchain and to the homebrew community for the "
        "documentation that made native playback possible. Streaming behaviour follows the "
        "approach used by the PsVue-Mod video player.";
    for (const std::string& line : ctx.fonts->small.wrap(credit, body.w - 20)) {
        ctx.fonts->small.draw(line, body.x + 4, y, theme.textFaint);
        y += ctx.fonts->small.lineHeight();
    }
}

std::vector<std::pair<std::string, std::string>> AboutScreen::hints() const {
    return {{"circle", "Back"}};
}

}  // namespace app
