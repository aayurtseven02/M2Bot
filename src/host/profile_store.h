#ifndef GMB_PROFILE_STORE_H
#define GMB_PROFILE_STORE_H

#include <string>
#include <vector>

#include "app_types.h"

namespace gmb::host {

std::string ApplicationDirectory();
std::string ProfileDirectory();
std::vector<std::string> ListProfiles();
bool SaveProfile(const std::string& name, const AutomationSettings& settings,
                 std::string& error);
bool LoadProfile(const std::string& name, AutomationSettings& settings,
                 std::string& error);
bool EnsureDefaultProfiles(std::string& error);
std::string SanitizeProfileName(const std::string& name);

} // namespace gmb::host

#endif
