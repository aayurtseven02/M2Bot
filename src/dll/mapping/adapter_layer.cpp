#include "adapter_layer.h"

#include <algorithm>
#include <cstddef>
#include <string>

namespace gmb {

std::string AdapterLayer::SanitizeName(const char* raw, std::size_t capacity) {
    if (raw == nullptr || capacity == 0) return std::string();
    std::string output;
    output.reserve(std::min<std::size_t>(capacity, 32));
    for (std::size_t i = 0; i < capacity && raw[i] != '\0'; ++i) {
        const unsigned char ch = static_cast<unsigned char>(raw[i]);
        if (ch < 0x20 || ch == 0x7F) {
            break;
        }
        output.push_back(static_cast<char>(ch));
    }
    const std::string::size_type first = output.find_first_not_of(' ');
    if (first == std::string::npos) return std::string();
    const std::string::size_type last = output.find_last_not_of(' ');
    return output.substr(first, last - first + 1);
}

CreatureSnapshot AdapterLayer::Adapt(const RawCreature& raw, std::uint64_t sample_id,
                                     std::uint64_t timestamp_ms) const {
    CreatureSnapshot snapshot{};
    snapshot.hp = raw.hp;
    snapshot.max_hp = raw.max_hp;
    snapshot.sp = raw.sp;
    snapshot.max_sp = raw.max_sp;
    snapshot.x = raw.x;
    snapshot.y = raw.y;
    snapshot.z = raw.z;
    snapshot.sample_id = sample_id;
    snapshot.timestamp_ms = timestamp_ms;
    snapshot.valid = 0;

    const std::string name = SanitizeName(raw.name, kMaxNameLength);
    const std::size_t count = std::min<std::size_t>(name.size(), kMaxNameLength - 1);
    for (std::size_t i = 0; i < count; ++i) {
        snapshot.name[i] = name[i];
    }
    snapshot.name[count] = '\0';
    return snapshot;
}

} // namespace gmb