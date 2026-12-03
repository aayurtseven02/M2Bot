#include "pattern_scanner.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

namespace gmb {
namespace {

constexpr std::size_t kScanChunkSize = 64 * 1024;

int HexValue(char ch) {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
}

} // namespace

bool PatternScanner::Compile(const std::string& text, CompiledPattern& pattern, std::string& error) {
    pattern = CompiledPattern{};
    std::size_t position = 0;
    while (position < text.size()) {
        while (position < text.size() &&
               std::isspace(static_cast<unsigned char>(text[position])) != 0) {
            ++position;
        }
        if (position >= text.size()) break;

        const std::size_t start = position;
        while (position < text.size() &&
               std::isspace(static_cast<unsigned char>(text[position])) == 0) {
            ++position;
        }
        const std::string token = text.substr(start, position - start);
        if (token == "?" || token == "??") {
            pattern.bytes.push_back(0);
            pattern.wildcards.push_back(true);
            continue;
        }
        if (token.size() != 2) {
            error = "Pattern tokeni iki hex hane veya wildcard olmalidir: " + token;
            return false;
        }
        const int high = HexValue(token[0]);
        const int low = HexValue(token[1]);
        if (high < 0 || low < 0) {
            error = "Pattern tokeni gecersiz: " + token;
            return false;
        }
        pattern.bytes.push_back(static_cast<std::uint8_t>((high << 4) | low));
        pattern.wildcards.push_back(false);
    }
    if (pattern.bytes.empty()) {
        error = "Pattern bos olamaz";
        return false;
    }
    if (pattern.bytes.size() > kScanChunkSize) {
        error = "Pattern tarama blogundan buyuk";
        return false;
    }
    return true;
}

bool PatternScanner::MatchAt(const std::vector<std::uint8_t>& buffer, std::size_t offset,
                             const CompiledPattern& pattern) {
    if (offset > buffer.size() || pattern.bytes.size() > buffer.size() - offset) {
        return false;
    }
    for (std::size_t i = 0; i < pattern.bytes.size(); ++i) {
        if (!pattern.wildcards[i] && buffer[offset + i] != pattern.bytes[i]) {
            return false;
        }
    }
    return true;
}

bool PatternScanner::FindInModule(MemoryReader& reader, const ModuleInfo& module,
                                  const CompiledPattern& pattern,
                                  std::uintptr_t& match, std::string& error) const {
    match = 0;
    if (module.base == 0 || module.size == 0 || pattern.bytes.empty() ||
        pattern.bytes.size() != pattern.wildcards.size()) {
        error = "Pattern tarama parametreleri gecersiz";
        return false;
    }

    const std::uintptr_t module_end = module.base + static_cast<std::uintptr_t>(module.size);
    if (module_end < module.base) {
        error = "Modul adres araligi tasma uretiyor";
        return false;
    }

    std::uintptr_t current = module.base;
    while (current < module_end) {
        MEMORY_BASIC_INFORMATION information{};
        if (VirtualQueryEx(reader.Handle(), reinterpret_cast<LPCVOID>(current),
                           &information, sizeof(information)) != sizeof(information)) {
            error = "VirtualQueryEx pattern taramasinda basarisiz";
            return false;
        }

        const std::uintptr_t region_base = reinterpret_cast<std::uintptr_t>(information.BaseAddress);
        const std::uintptr_t region_end = region_base + static_cast<std::uintptr_t>(information.RegionSize);
        if (region_end < region_base) {
            error = "Bellek bolgesi adres tasmasi uretti";
            return false;
        }
        if (region_end <= current) {
            error = "Bellek bolgesi ilerlemiyor";
            return false;
        }
        const std::uintptr_t readable_end = std::min(region_end, module_end);
        if (information.State == MEM_COMMIT &&
            MemoryReader::IsReadableProtection(information.Protect) &&
            current >= region_base && current < readable_end) {
            const std::size_t region_size = static_cast<std::size_t>(readable_end - current);
            const std::size_t overlap = pattern.bytes.size() - 1;
            std::size_t region_offset = 0;
            while (region_offset < region_size) {
                const std::size_t remaining = region_size - region_offset;
                const std::size_t wanted = std::min(kScanChunkSize + overlap, remaining);
                std::vector<std::uint8_t> buffer(wanted);
                const std::uintptr_t read_address = current + static_cast<std::uintptr_t>(region_offset);
                if (reader.ReadBytes(read_address, buffer.data(), buffer.size())) {
                    const std::size_t search_limit = std::min(kScanChunkSize, remaining);
                    const std::size_t last_start = wanted >= pattern.bytes.size()
                                                       ? wanted - pattern.bytes.size()
                                                       : 0;
                    const std::size_t limit = std::min(search_limit, last_start + 1);
                    for (std::size_t i = 0; i < limit; ++i) {
                        if (MatchAt(buffer, i, pattern)) {
                            match = read_address + static_cast<std::uintptr_t>(i);
                            return true;
                        }
                    }
                }
                if (remaining <= kScanChunkSize) break;
                region_offset += kScanChunkSize;
            }
        }

        if (readable_end <= current) break;
        current = readable_end;
    }

    error = "Pattern modul icinde bulunamadi";
    return false;
}

} // namespace gmb