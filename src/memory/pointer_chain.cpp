#include "memory/pointer_chain.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>

namespace ara {
namespace {

bool ParseUint64Token(std::string_view token, uint64_t& out) {
    while (!token.empty() && (token.front() == ' ' || token.front() == '\t')) {
        token.remove_prefix(1);
    }
    while (!token.empty() && (token.back() == ' ' || token.back() == '\t')) {
        token.remove_suffix(1);
    }
    if (token.empty() || token.front() == '-') {
        return false;
    }

    int base = 10;
    if (token.size() > 2 && token[0] == '0' && (token[1] == 'x' || token[1] == 'X')) {
        base = 16;
        token.remove_prefix(2);
    }
    if (token.empty()) {
        return false;
    }

    uint64_t value = 0;
    for (char c : token) {
        int digit = -1;
        if (c >= '0' && c <= '9') {
            digit = c - '0';
        } else if (base == 16 && c >= 'a' && c <= 'f') {
            digit = c - 'a' + 10;
        } else if (base == 16 && c >= 'A' && c <= 'F') {
            digit = c - 'A' + 10;
        }
        if (digit < 0 || digit >= base) {
            return false;
        }
        if (value > (UINT64_MAX - static_cast<uint64_t>(digit)) /
                        static_cast<uint64_t>(base)) {
            return false;
        }
        value = value * static_cast<uint64_t>(base) + static_cast<uint64_t>(digit);
    }
    out = value;
    return true;
}

} // namespace

bool ParsePointerChain(std::string_view text, std::vector<uint64_t>& offsets,
                       std::string& error) {
    offsets.clear();
    error.clear();

    while (!text.empty() && (text.front() == ' ' || text.front() == '\t' ||
                             text.front() == '\r' || text.front() == '\n')) {
        text.remove_prefix(1);
    }
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t' ||
                             text.back() == '\r' || text.back() == '\n')) {
        text.remove_suffix(1);
    }
    if (text.empty()) {
        return true;
    }

    size_t index = 0;
    while (!text.empty()) {
        if (offsets.size() >= kMaxPointerDepth) {
            error = "pointer zinciri en fazla " + std::to_string(kMaxPointerDepth) +
                    " adim olabilir";
            offsets.clear();
            return false;
        }

        const size_t comma = text.find(',');
        const std::string_view token = (comma == std::string_view::npos)
                                           ? text
                                           : text.substr(0, comma);
        uint64_t value = 0;
        if (!ParseUint64Token(token, value)) {
            error = "zincir adimi " + std::to_string(index) + " gecersiz: '" +
                    std::string(token) + "'";
            offsets.clear();
            return false;
        }
        offsets.push_back(value);
        ++index;

        if (comma == std::string_view::npos) {
            break;
        }
        text.remove_prefix(comma + 1);
        while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) {
            text.remove_prefix(1);
        }
    }
    return true;
}

std::string FormatPointerChain(const std::vector<uint64_t>& offsets) {
    std::string out;
    char buffer[32] = {};
    for (size_t i = 0; i < offsets.size(); ++i) {
        std::snprintf(buffer, sizeof(buffer), "0x%llX",
                      static_cast<unsigned long long>(offsets[i]));
        if (i != 0) {
            out += ", ";
        }
        out += buffer;
    }
    return out;
}

bool ResolvePointerChain(IMemoryReader& reader, uint64_t baseAddress,
                         const std::vector<uint64_t>& offsets,
                         uint64_t& outAddress, std::string& error) {
    outAddress = 0;
    error.clear();

    if (baseAddress == 0) {
        error = "zincir tabani null";
        return false;
    }
    if (offsets.size() > kMaxPointerDepth) {
        error = "zincir derinligi siniri asildi (" +
                std::to_string(offsets.size()) + " > " +
                std::to_string(kMaxPointerDepth) + ")";
        return false;
    }
    if (!reader.IsValid()) {
        error = "bellek okuyucu gecersiz";
        return false;
    }

    uint64_t current = baseAddress;
    for (size_t step = 0; step < offsets.size(); ++step) {
        if (current == 0) {
            error = "zincir adimi " + std::to_string(step) + ": isaretci null";
            return false;
        }
        const uint64_t offset = offsets[step];
        if (current > (UINT64_MAX - offset)) {
            error = "zincir adimi " + std::to_string(step) + ": adres toplamasi tasiyor";
            return false;
        }
        const uint64_t address = current + offset;
        if (address == 0) {
            error = "zincir adimi " + std::to_string(step) + ": adres sifir";
            return false;
        }

        uint64_t next = 0;
        if (!reader.Read<uint64_t>(address, next)) {
            error = "zincir adimi " + std::to_string(step) + ": okuma basarisiz";
            return false;
        }
        current = next;
    }

    if (current == 0) {
        error = "zincir sonu null isaretci";
        return false;
    }

    outAddress = current;
    return true;
}

bool ResolveOffsetChain(IMemoryReader& reader, uint64_t moduleBase,
                        const OffsetChain& chain, uint64_t& outAddress,
                        std::string& error) {
    outAddress = 0;
    if (chain.rva == 0) {
        error = "offset zinciri RVA'si tanimsiz (" + chain.module + ")";
        return false;
    }
    if (moduleBase > (UINT64_MAX - chain.rva)) {
        error = "modul tabani + RVA tasiyor";
        return false;
    }
    const uint64_t base = moduleBase + chain.rva;
    if (base == 0) {
        error = "modul tabani + RVA sifir";
        return false;
    }
    if (chain.offsets.empty()) {
        // Dolaylama yok: RVA'nin gosterdigi adres dogrudan degerdir.
        outAddress = base;
        return true;
    }
    return ResolvePointerChain(reader, base, chain.offsets, outAddress, error);
}

} // namespace ara
