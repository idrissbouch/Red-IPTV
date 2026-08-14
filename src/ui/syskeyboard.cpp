#include "ui/syskeyboard.h"

#include <orbis/CommonDialog.h>
#include <orbis/ImeDialog.h>
#include <orbis/Sysmodule.h>
#include <orbis/UserService.h>

#include <cstdint>
#include <cstring>
#include <ctime>
#include <vector>

#include "core/log.h"

namespace ui {
namespace syskeyboard {
namespace {

constexpr size_t kMaxText = 512;
constexpr uint32_t kOptionPassword = 0x1;

bool ready = false;
int32_t userId = 0;

// IME buffers are UTF-16 while wchar_t is 32 bit on this toolchain, so the text
// is kept in uint16_t storage and only cast at the API boundary.
void toUtf16(const std::string& in, uint16_t* out, size_t capacity) {
    size_t written = 0;
    const unsigned char* p = reinterpret_cast<const unsigned char*>(in.c_str());
    while (*p != 0 && written + 1 < capacity) {
        const unsigned char lead = *p;
        uint32_t codepoint;
        if (lead < 0x80) {
            codepoint = lead;
            p += 1;
        } else if ((lead >> 5) == 0x6 && p[1] != 0) {
            codepoint = ((lead & 0x1Fu) << 6) | (p[1] & 0x3Fu);
            p += 2;
        } else if ((lead >> 4) == 0xE && p[1] != 0 && p[2] != 0) {
            codepoint = ((lead & 0x0Fu) << 12) | ((p[1] & 0x3Fu) << 6) | (p[2] & 0x3Fu);
            p += 3;
        } else {
            codepoint = '?';
            p += 1;
        }
        if (codepoint > 0xFFFF) codepoint = '?';  // outside the BMP: no surrogates
        out[written++] = static_cast<uint16_t>(codepoint);
    }
    out[written] = 0;
}

std::string fromUtf16(const uint16_t* in) {
    std::string out;
    for (size_t i = 0; in[i] != 0; ++i) {
        const uint32_t codepoint = in[i];
        if (codepoint < 0x80) {
            out.push_back(static_cast<char>(codepoint));
        } else if (codepoint < 0x800) {
            out.push_back(static_cast<char>(0xC0 | (codepoint >> 6)));
            out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xE0 | (codepoint >> 12)));
            out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
        }
    }
    return out;
}

}  // namespace

bool init() {
    if (ready) return true;

    const int module = sceSysmoduleLoadModule(ORBIS_SYSMODULE_IME_DIALOG);
    if (module < 0) {
        LOGW("syskeyboard: IME_DIALOG module unavailable 0x%08X — using the drawn keyboard", module);
        return false;
    }

    sceUserServiceInitialize(nullptr);
    if (sceUserServiceGetInitialUser(&userId) != 0) userId = 0;

    // Returns "already initialised" when SDL or a previous prompt got there
    // first, which is harmless.
    sceCommonDialogInitialize();

    ready = true;
    LOGI("syskeyboard: system IME ready (user %d)", userId);
    return true;
}

bool available() { return ready; }

Result prompt(const std::string& title, const std::string& initialText, bool password,
              std::string* out) {
    if (!ready || out == nullptr) return Result::Unavailable;

    std::vector<uint16_t> text(kMaxText, 0);
    uint16_t titleText[128] = {0};
    uint16_t placeholder[64] = {0};
    toUtf16(initialText, text.data(), kMaxText);
    toUtf16(title.empty() ? "Enter text" : title, titleText, 128);
    toUtf16(password ? "password" : "", placeholder, 64);

    OrbisImeDialogSetting setting;
    memset(&setting, 0, sizeof(setting));
    setting.userId = static_cast<uint32_t>(userId);
    setting.type = ORBIS_TYPE_DEFAULT;
    setting.enterLabel = ORBIS_BUTTON_LABEL_DEFAULT;
    setting.inputMethod = ORBIS__DEFAULT;
    setting.option = password ? kOptionPassword : 0u;
    setting.maxTextLength = static_cast<uint32_t>(kMaxText - 1);
    setting.inputTextBuffer = reinterpret_cast<wchar_t*>(text.data());
    setting.horizontalAlignment = ORBIS_H_CENTER;
    setting.verticalAlignment = ORBIS_V_CENTER;
    setting.placeholder = reinterpret_cast<const wchar_t*>(placeholder);
    setting.title = reinterpret_cast<const wchar_t*>(titleText);

    const int rc = sceImeDialogInit(&setting, nullptr);
    if (rc != 0) {
        LOGW("syskeyboard: sceImeDialogInit failed 0x%08X", rc);
        return Result::Unavailable;
    }

    const timespec tick{0, 10 * 1000 * 1000};
    OrbisDialogStatus status;
    while ((status = sceImeDialogGetStatus()) == ORBIS_DIALOG_STATUS_RUNNING) {
        nanosleep(&tick, nullptr);
    }

    bool accepted = false;
    if (status == ORBIS_DIALOG_STATUS_STOPPED) {
        OrbisDialogResult result;
        memset(&result, 0, sizeof(result));
        sceImeDialogGetResult(&result);
        if (result.endstatus == ORBIS_DIALOG_OK) {
            *out = fromUtf16(text.data());
            accepted = true;
        }
    }
    sceImeDialogTerm();
    return accepted ? Result::Accepted : Result::Cancelled;
}

}  // namespace syskeyboard
}  // namespace ui
