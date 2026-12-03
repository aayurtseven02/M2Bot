#ifndef GMB_LIVE_VALIDATOR_H
#define GMB_LIVE_VALIDATOR_H

#include <cstddef>
#include <cstdint>
#include <string>

#include "../transport/shared_snapshot.h"

namespace gmb {

struct ValidationResult {
    bool valid = false;
    std::uint32_t failure_mask = ValidationFailureNone;
    std::string reason;
};

class LiveValidator {
public:
    ValidationResult Validate(const CreatureSnapshot& snapshot, const ValidationRules& rules) const;
    static bool IsFinite(float value);
    static std::size_t BoundedNameLength(const char* name, std::size_t capacity);
};

class ValidationTracker {
public:
    void Reset();
    ValidationResult Update(const CreatureSnapshot& snapshot, const ValidationRules& rules);
    std::uint32_t ValidStreak() const { return valid_streak_; }
    std::uint32_t InvalidStreak() const { return invalid_streak_; }

private:
    LiveValidator validator_{};
    std::uint32_t valid_streak_ = 0;
    std::uint32_t invalid_streak_ = 0;
};

} // namespace gmb

#endif