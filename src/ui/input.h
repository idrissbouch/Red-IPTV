#pragma once

#include <SDL2/SDL.h>

#include <cstdint>
#include <vector>

namespace ui {

// DualShock 4 button indices reported by the SDL joystick backend of the
// OpenOrbis SDL port.
enum PadButtonIndex {
    kPadCross = 0,
    kPadCircle = 1,
    kPadSquare = 2,
    kPadTriangle = 3,
    kPadL1 = 4,
    kPadR1 = 5,
    kPadOptions = 9,
    kPadL3 = 11,
    kPadR3 = 12,
    kPadUp = 13,
    kPadDown = 14,
    kPadLeft = 15,
    kPadRight = 16,
    kPadTouchpad = 17,
    kPadL2 = 18,
    kPadR2 = 19,
};

enum class Action {
    None,
    Up,
    Down,
    Left,
    Right,
    Confirm,   // cross
    Back,      // circle
    Context,   // triangle — details / EPG
    Favorite,  // square — toggle favourite
    PageUp,    // L1
    PageDown,  // R1
    JumpBack,  // L2
    JumpForward,  // R2
    Menu,      // options
    Touchpad,
};

// Translates joystick events into a queue of UI actions, with auto-repeat for
// the directional inputs (D-pad and left stick).
class Input {
public:
    void open();
    void close();

    // Feeds one SDL event; returns true when the event was consumed.
    bool handleEvent(const SDL_Event& event);
    // Produces repeat actions for held directions; call once per frame.
    void update();

    bool poll(Action* action);
    void clear() { actions_.clear(); }
    bool held(Action action) const;

private:
    void push(Action action);

    std::vector<SDL_Joystick*> joysticks_;
    std::vector<Action> actions_;
    Action heldDirection_ = Action::None;
    uint64_t heldSince_ = 0;
    uint64_t lastRepeat_ = 0;
    int stickX_ = 0;
    int stickY_ = 0;
    Action stickDirection_ = Action::None;
};

}  // namespace ui
