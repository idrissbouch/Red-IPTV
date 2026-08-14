#pragma once

#include <string>

namespace ui {

// PS4 system on-screen keyboard (SceImeDialog). Text entry goes through the
// console's own IME so every installed language, emoji, the DualShock and a USB
// keyboard all work; the app's drawn grid keyboard stays as the fallback for
// when the dialog cannot be opened.
namespace syskeyboard {

// Loads and initialises the common dialog subsystem. Safe to call repeatedly.
bool init();
bool available();

enum class Result {
    Accepted,     // `out` holds the entered text
    Cancelled,    // the user dismissed the dialog
    Unavailable,  // the dialog could not be opened; use the drawn keyboard
};

// Opens the IME modally and blocks until the user confirms or cancels.
Result prompt(const std::string& title, const std::string& initialText, bool password,
              std::string* out);

}  // namespace syskeyboard
}  // namespace ui
