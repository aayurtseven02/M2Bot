#ifndef GMB_ASCII_VALUE_PARSER_H
#define GMB_ASCII_VALUE_PARSER_H

#include <cstddef>
#include <cstdint>

namespace gmb {

// Tek bir ASCII sayi alaninin guvenli ayrisma sonucu.
// "3337"        -> value=3337, maximum=3337, has_maximum=false
// "3337/3337"   -> value=3337, maximum=3337, has_maximum=true
// "3337 / 3337" -> value=3337, maximum=3337, has_maximum=true
struct AsciiValue {
    std::int32_t value = 0;
    std::int32_t maximum = 0;
    bool has_maximum = false;
};

namespace ascii_detail {

inline bool IsDigit(char ch) {
    return ch >= '0' && ch <= '9';
}

inline bool IsSpace(char ch) {
    return ch == ' ' || ch == '\t';
}

inline void SkipSpaces(const char* text, std::size_t length, std::size_t& position) {
    while (position < length && IsSpace(text[position])) {
        ++position;
    }
}

inline bool ParseNumber(const char* text, std::size_t length, std::size_t& position,
                        std::int32_t& output) {
    SkipSpaces(text, length, position);
    if (position >= length || !IsDigit(text[position])) {
        return false;
    }

    std::uint32_t value = 0;
    while (position < length && IsDigit(text[position])) {
        const std::uint32_t digit = static_cast<std::uint32_t>(text[position] - '0');
        if (value > (2147483647u - digit) / 10u) {
            return false;
        }
        value = value * 10u + digit;
        ++position;
    }
    output = static_cast<std::int32_t>(value);
    return true;
}

} // namespace ascii_detail

// Uzunluk NUL terminatoru icermez. Yalnizca su bicimler kabul edilir:
//   sayi
//   sayi / sayi
//   sayi sayi
// Sayilarin onunde/arkasinda bosluk veya sekme bulunabilir. Baska her
// karakter, tasma, bos metin ve eksik ikinci sayi gecersizdir.
inline bool ParseAsciiValue(const char* text, std::size_t length, AsciiValue& output) {
    output = AsciiValue{};
    if (text == nullptr || length == 0) {
        return false;
    }

    std::size_t position = 0;
    std::int32_t current = 0;
    if (!ascii_detail::ParseNumber(text, length, position, current)) {
        return false;
    }

    output.value = current;
    // Tek sayili metinlerde maksimum bilinmez. Current degerini guvenli bir
    // alt sinir olarak kullanmak, validation'in bunu "hp > max_hp" diye
    // elemesini onler; has_maximum false kalir.
    output.maximum = current;

    const std::size_t first_end = position;
    ascii_detail::SkipSpaces(text, length, position);
    if (position == length) {
        return true;
    }

    if (text[position] == '/') {
        ++position;
    } else if (position == first_end) {
        // Ilk sayidan sonra ayirici yok.
        return false;
    }
    // Buraya yalnizca '/' veya en az bir bosluk ayiricisi ile gelinir.

    std::int32_t maximum = 0;
    if (!ascii_detail::ParseNumber(text, length, position, maximum)) {
        return false;
    }
    ascii_detail::SkipSpaces(text, length, position);
    if (position != length) {
        return false;
    }

    output.maximum = maximum;
    output.has_maximum = true;
    return true;
}

} // namespace gmb

#endif