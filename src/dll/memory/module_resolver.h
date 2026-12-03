#ifndef GMB_MODULE_RESOLVER_H
#define GMB_MODULE_RESOLVER_H

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdint>
#include <string>

namespace gmb {

struct ModuleInfo {
    std::uintptr_t base = 0;
    std::uint32_t size = 0;
    std::wstring name;
    std::wstring path;
};

class ModuleResolver {
public:
    bool FindModule(DWORD process_id, const std::string& module_name,
                    ModuleInfo& output, std::string& error);
    DWORD LastError() const { return last_error_; }

private:
    DWORD last_error_ = ERROR_SUCCESS;
};

} // namespace gmb

#endif