#include "live_validator.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>

namespace gmb {
namespace {

void AddFailure(ValidationResult& result, std::uint32_t flag, const char* reason) {
    if ((result.failure_mask & flag) == 0) {
        if (!result.reason.empty()) result.reason += "; ";
        result.reason += reason;
    }
    result.failure_mask |= flag;
}

} // namespace

bool LiveValidator::IsFinite(float value) {
    return std::isfinite(value);
}

std::size_t LiveValidator::BoundedNameLength(const char* name, std::size_t capacity) {
    if (name == nullptr) return 0;
    std::size_t length = 0;
    while (length < capacity && name[length] != '\0') {
        ++length;
    }
    return length;
}

ValidationResult LiveValidator::Validate(const CreatureSnapshot& snapshot,
                                         const ValidationRules& rules) const {
    ValidationResult result{};

    if (snapshot.max_hp < rules.min_max_hp || snapshot.max_hp > rules.max_hp_limit) {
        AddFailure(result, ValidationFailureHp, "max_hp sinir disi");
    }
    if (snapshot.hp < 0) {
        AddFailure(result, ValidationFailureHp, "hp negatif");
    }
    if (snapshot.hp == 0 && rules.allow_dead == 0) {
        AddFailure(result, ValidationFailureHp, "olu karakter kabul edilmiyor");
    }
    if (rules.allow_hp_above_max == 0 && snapshot.hp > snapshot.max_hp) {
        AddFailure(result, ValidationFailureHp, "hp max_hp degerini asiyor");
    }

    if (rules.require_sp != 0) {
        if (snapshot.max_sp < rules.min_max_sp || snapshot.max_sp > rules.max_sp_limit) {
            AddFailure(result, ValidationFailureSp, "max_sp sinir disi");
        }
        if (snapshot.sp < 0 || snapshot.sp > snapshot.max_sp) {
            AddFailure(result, ValidationFailureSp, "sp aralik disi");
        }
    }

    if (!IsFinite(snapshot.x) || !IsFinite(snapshot.y) ||
        std::fabs(snapshot.x) > rules.max_abs_coordinate ||
        std::fabs(snapshot.y) > rules.max_abs_coordinate) {
        AddFailure(result, ValidationFailurePosition, "X/Y konumu gecersiz");
    }
    if (rules.require_z != 0 &&
        (!IsFinite(snapshot.z) || std::fabs(snapshot.z) > rules.max_abs_coordinate)) {
        AddFailure(result, ValidationFailurePosition, "Z konumu gecersiz");
    }

    const std::size_t name_length = BoundedNameLength(snapshot.name, kMaxNameLength);
    if (rules.require_name != 0) {
        if (name_length < rules.min_name_length || name_length > rules.max_name_length) {
            AddFailure(result, ValidationFailureName, "isim uzunlugu gecersiz");
        }
        for (std::size_t i = 0; i < name_length; ++i) {
            const unsigned char ch = static_cast<unsigned char>(snapshot.name[i]);
            if (ch < 0x20 || ch == 0x7F) {
                AddFailure(result, ValidationFailureName, "isim kontrol karakteri iceriyor");
                break;
            }
        }
    }

    result.valid = result.failure_mask == ValidationFailureNone;
    if (result.valid) {
        result.reason = "OK";
    }
    return result;
}

void ValidationTracker::Reset() {
    valid_streak_ = 0;
    invalid_streak_ = 0;
}

ValidationResult ValidationTracker::Update(const CreatureSnapshot& snapshot,
                                           const ValidationRules& rules) {
    ValidationResult result = validator_.Validate(snapshot, rules);
    if (result.valid) {
        ++valid_streak_;
        invalid_streak_ = 0;
    } else {
        ++invalid_streak_;
        valid_streak_ = 0;
    }
    return result;
}

} // namespace gmb