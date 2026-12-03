#ifndef GMB_STRING_UTILS_H
#define GMB_STRING_UTILS_H

#include <cstddef>
#include <string>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace gmb {

inline std::wstring Utf8ToWide(const std::string& text) {
    if (text.empty()) return std::wstring();
    const int required = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                                             text.data(), static_cast<int>(text.size()),
                                             nullptr, 0);
    if (required <= 0) return std::wstring();
    std::wstring output(static_cast<std::size_t>(required), L'\0');
    const int written = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                                            text.data(), static_cast<int>(text.size()),
                                            output.data(), required);
    if (written != required) return std::wstring();
    return output;
}

inline std::string WideToUtf8(const std::wstring& text) {
    if (text.empty()) return std::string();
    const int required = WideCharToMultiByte(CP_UTF8, 0, text.data(),
                                             static_cast<int>(text.size()),
                                             nullptr, 0, nullptr, nullptr);
    if (required <= 0) return std::string();
    std::string output(static_cast<std::size_t>(required), '\0');
    const int written = WideCharToMultiByte(CP_UTF8, 0, text.data(),
                                            static_cast<int>(text.size()),
                                            output.data(), required, nullptr, nullptr);
    if (written != required) return std::string();
    return output;
}

template <std::size_t N>
inline void CopyString(char (&destination)[N], const std::string& source) {
    static_assert(N > 0, "Hedef dizi bos olamaz");
    const std::size_t count = source.size() < (N - 1) ? source.size() : (N - 1);
    for (std::size_t i = 0; i < count; ++i) {
        destination[i] = source[i];
    }
    destination[count] = '\0';
}

} // namespace gmb

#endif