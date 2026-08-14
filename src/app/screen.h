#pragma once

#include <memory>
#include <string>
#include <vector>

#include "ui/widgets.h"

namespace app {

class App;

// Base class for every full-screen view. Screens live on the App's stack and
// only the top screen receives input.
class Screen {
public:
    explicit Screen(App& app) : app_(app) {}
    virtual ~Screen() = default;

    // Title shown in the header bar.
    virtual std::string title() const = 0;
    // Optional secondary line, e.g. the current portal or folder path.
    virtual std::string subtitle() const { return {}; }
    // Called when the screen becomes the top of the stack.
    virtual void onEnter() {}
    virtual void onExit() {}
    // Per-frame logic (background results are delivered via the task runner).
    virtual void update() {}
    // Returns true when the action was handled; unhandled Back pops the screen.
    virtual bool handleAction(ui::Action action) = 0;
    virtual void render(const ui::UiContext& ctx, const SDL_Rect& body) = 0;
    virtual std::vector<std::pair<std::string, std::string>> hints() const { return {}; }
    // Screens that draw their own chrome (the player) hide the header/footer.
    virtual bool fullscreen() const { return false; }

protected:
    App& app_;
};

using ScreenPtr = std::unique_ptr<Screen>;

}  // namespace app
