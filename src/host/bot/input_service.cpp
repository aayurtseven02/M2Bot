#include "input_service.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

#include "../bridge/external_bridge.h"
#include "../../common/string_utils.h"

namespace gmb::host {
namespace {

LPARAM MakeKeyLParam(int virtual_key, bool key_up) {
    const UINT scan_code = MapVirtualKeyW(static_cast<UINT>(virtual_key), MAPVK_VK_TO_VSC);
    LPARAM value = 1;
    value |= static_cast<LPARAM>(scan_code & 0xFFu) << 16;
    switch (virtual_key) {
    case VK_RCONTROL:
    case VK_RMENU:
    case VK_INSERT:
    case VK_DELETE:
    case VK_HOME:
    case VK_END:
    case VK_PRIOR:
    case VK_NEXT:
    case VK_LEFT:
    case VK_RIGHT:
    case VK_UP:
    case VK_DOWN:
        value |= static_cast<LPARAM>(1) << 24;
        break;
    default:
        break;
    }
    if (key_up) value |= static_cast<LPARAM>(3) << 30;
    return value;
}

} // namespace

void Win32InputService::PressKey(HWND hwnd, int virtual_key, bool background, bool key_up) {
    if (virtual_key <= 0 || virtual_key > 255) return;
    if (background && hwnd != nullptr && IsWindow(hwnd)) {
        PostMessageW(hwnd, key_up ? WM_KEYUP : WM_KEYDOWN,
                     static_cast<WPARAM>(virtual_key),
                     MakeKeyLParam(virtual_key, key_up));
        return;
    }

    INPUT input{};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = static_cast<WORD>(virtual_key);
    input.ki.wScan = static_cast<WORD>(MapVirtualKeyW(static_cast<UINT>(virtual_key),
                                                      MAPVK_VK_TO_VSC));
    input.ki.dwFlags = KEYEVENTF_SCANCODE | (key_up ? KEYEVENTF_KEYUP : 0);
    if (virtual_key == VK_RCONTROL || virtual_key == VK_RMENU ||
        virtual_key == VK_INSERT || virtual_key == VK_DELETE ||
        virtual_key == VK_HOME || virtual_key == VK_END ||
        virtual_key == VK_PRIOR || virtual_key == VK_NEXT ||
        virtual_key == VK_LEFT || virtual_key == VK_RIGHT ||
        virtual_key == VK_UP || virtual_key == VK_DOWN) {
        input.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
    }
    SendInput(1, &input, sizeof(input));
}

void Win32InputService::KeyTap(HWND hwnd, int virtual_key, bool background) {
    if (virtual_key <= 0 || virtual_key > 255) return;
    PressKey(hwnd, virtual_key, background, false);
    PendingKey pending{};
    pending.hwnd = hwnd;
    pending.virtual_key = virtual_key;
    pending.background = background;
    pending.release_at_ms = TickMs() + 30;
    pending_.push_back(pending);
}

void Win32InputService::SendText(HWND hwnd, const std::string& utf8_text,
                                 bool shout, bool background) {
    if (utf8_text.empty()) return;
    if (shout) {
        // Bazi istemciler Shift+Enter ile bagirma kipini acar. Diger istemcilerde
        // normal sohbet satiri acilir; mesaj yine de yalnizca oyun HWND'sine gider.
        PressKey(hwnd, VK_SHIFT, background, false);
        KeyTap(hwnd, VK_RETURN, background);
        PressKey(hwnd, VK_SHIFT, background, true);
    } else {
        KeyTap(hwnd, VK_RETURN, background);
    }
    std::wstring wide = Utf8ToWide(utf8_text);
    if (wide.size() > 180) wide.resize(180);
    if (background && hwnd != nullptr && IsWindow(hwnd)) {
        for (const wchar_t ch : wide) {
            if (ch == L'\r' || ch == L'\n') continue;
            PostMessageW(hwnd, WM_CHAR, static_cast<WPARAM>(ch), 0);
        }
        PostMessageW(hwnd, WM_CHAR, static_cast<WPARAM>(L'\r'), 0);
    } else {
        for (const wchar_t ch : wide) {
            if (ch == L'\r' || ch == L'\n') continue;
            INPUT input[2]{};
            input[0].type = INPUT_KEYBOARD;
            input[0].ki.wScan = static_cast<WORD>(ch);
            input[0].ki.dwFlags = KEYEVENTF_UNICODE;
            input[1] = input[0];
            input[1].ki.dwFlags = KEYEVENTF_UNICODE | KEYEVENTF_KEYUP;
            SendInput(2, input, sizeof(INPUT));
        }
        KeyTap(hwnd, VK_RETURN, false);
    }
}

void Win32InputService::ClickRelative(HWND hwnd, float x_ratio, float y_ratio,
                                      bool background) {
    if (hwnd == nullptr || !IsWindow(hwnd)) return;
    RECT client{};
    if (!GetClientRect(hwnd, &client)) return;
    const int width = client.right - client.left;
    const int height = client.bottom - client.top;
    if (width <= 0 || height <= 0) return;
    const int x = static_cast<int>(std::clamp(x_ratio, 0.0F, 1.0F) * width);
    const int y = static_cast<int>(std::clamp(y_ratio, 0.0F, 1.0F) * height);
    const LPARAM point = MAKELPARAM(x, y);
    if (background) {
        PostMessageW(hwnd, WM_LBUTTONDOWN, MK_LBUTTON, point);
        PostMessageW(hwnd, WM_LBUTTONUP, 0, point);
        return;
    }
    POINT screen{x, y};
    if (!ClientToScreen(hwnd, &screen)) return;
    SetCursorPos(screen.x, screen.y);
    INPUT input[2]{};
    input[0].type = INPUT_MOUSE;
    input[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
    input[1].type = INPUT_MOUSE;
    input[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
    SendInput(2, input, sizeof(INPUT));
}

void Win32InputService::Update() {
    const std::uint64_t now = TickMs();
    for (auto it = pending_.begin(); it != pending_.end();) {
        if (now >= it->release_at_ms) {
            PressKey(it->hwnd, it->virtual_key, it->background, true);
            it = pending_.erase(it);
        } else {
            ++it;
        }
    }
}

} // namespace gmb::host
