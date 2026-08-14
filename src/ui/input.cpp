#include "ui/input.h"

#include <algorithm>

#include "core/log.h"
#include "core/util.h"

namespace ui {
namespace {

constexpr int kStickDeadzone = 14000;
constexpr uint64_t kRepeatDelayMs = 380;
constexpr uint64_t kRepeatIntervalMs = 90;

Action buttonAction(int button) {
    switch (button) {
        case kPadUp: return Action::Up;
        case kPadDown: return Action::Down;
        case kPadLeft: return Action::Left;
        case kPadRight: return Action::Right;
        case kPadCross: return Action::Confirm;
        case kPadCircle: return Action::Back;
        case kPadTriangle: return Action::Context;
        case kPadSquare: return Action::Favorite;
        case kPadL1: return Action::PageUp;
        case kPadR1: return Action::PageDown;
        case kPadL2: return Action::JumpBack;
        case kPadR2: return Action::JumpForward;
        case kPadOptions: return Action::Menu;
        case kPadTouchpad: return Action::Touchpad;
        default: return Action::None;
    }
}

bool isDirection(Action action) {
    return action == Action::Up || action == Action::Down || action == Action::Left ||
           action == Action::Right;
}

}  // namespace

void Input::open() {
    const int count = SDL_NumJoysticks();
    for (int i = 0; i < count; ++i) {
        SDL_Joystick* joystick = SDL_JoystickOpen(i);
        if (joystick != nullptr) joysticks_.push_back(joystick);
    }
    LOGI("input: opened %zu controller(s)", joysticks_.size());
}

void Input::close() {
    for (SDL_Joystick* joystick : joysticks_) SDL_JoystickClose(joystick);
    joysticks_.clear();
}

void Input::push(Action action) {
    if (action != Action::None) actions_.push_back(action);
}

bool Input::handleEvent(const SDL_Event& event) {
    switch (event.type) {
        case SDL_JOYBUTTONDOWN: {
            const Action action = buttonAction(event.jbutton.button);
            push(action);
            if (isDirection(action)) {
                heldDirection_ = action;
                heldSince_ = core::monotonicMs();
                lastRepeat_ = heldSince_;
            }
            return true;
        }
        case SDL_JOYBUTTONUP: {
            const Action action = buttonAction(event.jbutton.button);
            if (isDirection(action) && heldDirection_ == action) heldDirection_ = Action::None;
            return true;
        }
        case SDL_JOYAXISMOTION: {
            if (event.jaxis.axis == 0) stickX_ = event.jaxis.value;
            if (event.jaxis.axis == 1) stickY_ = event.jaxis.value;

            Action direction = Action::None;
            if (std::abs(stickY_) > std::abs(stickX_)) {
                if (stickY_ < -kStickDeadzone) direction = Action::Up;
                if (stickY_ > kStickDeadzone) direction = Action::Down;
            } else {
                if (stickX_ < -kStickDeadzone) direction = Action::Left;
                if (stickX_ > kStickDeadzone) direction = Action::Right;
            }

            if (direction != stickDirection_) {
                stickDirection_ = direction;
                if (direction != Action::None) {
                    push(direction);
                    heldDirection_ = direction;
                    heldSince_ = core::monotonicMs();
                    lastRepeat_ = heldSince_;
                } else if (isDirection(heldDirection_)) {
                    heldDirection_ = Action::None;
                }
            }
            return true;
        }
        case SDL_KEYDOWN: {
            // Convenience mapping so the UI can also be driven by a USB keyboard.
            switch (event.key.keysym.sym) {
                case SDLK_UP: push(Action::Up); return true;
                case SDLK_DOWN: push(Action::Down); return true;
                case SDLK_LEFT: push(Action::Left); return true;
                case SDLK_RIGHT: push(Action::Right); return true;
                case SDLK_RETURN: push(Action::Confirm); return true;
                case SDLK_BACKSPACE: case SDLK_ESCAPE: push(Action::Back); return true;
                case SDLK_TAB: push(Action::Menu); return true;
                default: return false;
            }
        }
        default:
            return false;
    }
}

void Input::update() {
    if (!isDirection(heldDirection_)) return;
    const uint64_t now = core::monotonicMs();
    if (now - heldSince_ < kRepeatDelayMs) return;
    if (now - lastRepeat_ < kRepeatIntervalMs) return;
    lastRepeat_ = now;
    push(heldDirection_);
}

bool Input::poll(Action* action) {
    if (actions_.empty() || action == nullptr) return false;
    *action = actions_.front();
    actions_.erase(actions_.begin());
    return true;
}

bool Input::held(Action action) const { return heldDirection_ == action; }

}  // namespace ui
