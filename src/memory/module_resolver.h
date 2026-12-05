// ApexRadarAim Suite - Modul ve taban adresi cozumleyici
// ---------------------------------------------------------------------------
// Hedef surecte `client.dll` / `r5apex_dx12.exe` gibi modullerin taban
// adresini ve boyutunu bulur, RVA'lari mutlak adrese cevirir.
//
// OYUN GUNCELLEMESI: Modul adlari ve RVA'lar her buyuk guncellemede
// degisebilir. `ObtainFingerprint` fonksiyonu PE zaman damgasi ve
// SizeOfImage bilgisini dondurur; bu deger `offsets_config.json` icindeki
// `buildTag` ile birlikte dogrulama/uyari amaciyla loglanir.
// ---------------------------------------------------------------------------
#pragma once

#include "memory/process_handle.h"

#include <cstdint>
#include <string>
#include <vector>

namespace ara {

struct ModuleInfo {
    std::string name;
    uint64_t base = 0;
    uint32_t size = 0;
    bool isMain = false;
    bool valid = false;
};

class ModuleResolver {
public:
    explicit ModuleResolver(const ProcessHandle& process);

    ModuleResolver(const ModuleResolver&) = delete;
    ModuleResolver& operator=(const ModuleResolver&) = delete;

    // Modul listesini yeniler (Toolhelp32, gerekirse EnumProcessModulesEx).
    bool Refresh(std::string& error);

    // Ada gore (buyuk/kucuk harf duyarsiz) modul arar.
    bool Find(const std::string& moduleName, ModuleInfo& out) const;

    // `module + rva` -> mutlak adres. Tasma ve modul siniri denetlenir.
    bool ResolveRva(const std::string& moduleName, uint64_t rva,
                    uint64_t& absoluteAddress, std::string& error) const;

    // PE basligindan zaman damgasi ve image boyutu (guncelleme tespiti).
    bool ObtainFingerprint(const std::string& moduleName,
                           uint32_t& timeDateStamp,
                           uint32_t& sizeOfImage,
                           std::string& error) const;

    const std::vector<ModuleInfo>& Modules() const { return m_modules; }
    bool IsLoaded() const { return m_loaded; }

private:
    const ProcessHandle& m_process;
    std::vector<ModuleInfo> m_modules;
    bool m_loaded = false;
};

} // namespace ara
