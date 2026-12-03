#ifndef GMB_INPUT_SERVICE_H
#define GMB_INPUT_SERVICE_H

#include <cstdint>
#include <string>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace gmb::host {

class IInputService {
public:
    virtual ~IInputService() = default;
    virtual void KeyTap(HWND hwnd, int virtual_key, bool background) = 0;
    virtual void SendText(HWND hwnd, const std::string& utf8_text, bool shout,
                          bool background) = 0;
    virtual void ClickRelative(HWND hwnd, float x_ratio, float y_ratio, bool background) = 0;
    virtual void Update() = 0;
};

class Win32InputService final : public IInputService {
public:
    void KeyTap(HWND hwnd, int virtual_key, bool background) override;
    void SendText(HWND hwnd, const std::string& utf8_text, bool shout,
                  bool background) override;
    void ClickRelative(HWND hwnd, float x_ratio, float y_ratio, bool background) override;
    void Update() override;

private:
    struct PendingKey {
        HWND hwnd = nullptr;
        int virtual_key = 0;
        bool background = true;
        std::uint64_t release_at_ms = 0;
    };

    void PressKey(HWND hwnd, int virtual_key, bool background, bool key_up);
    std::vector<PendingKey> pending_;
};

} // namespace gmb::host

#endif
