// ApexRadarAim Suite - Pointer zinciri cozumleme
// ---------------------------------------------------------------------------
// Adres hesaplama ile bellek okuma ayridir:
//   1) Asama 1 (bu modul): modul tabani + RVA + zincir adimlarindan nihai
//      adresi uretir; her adimda null, tasma ve derinlik denetimi yapar.
//   2) Asama 2 (entity_scanner): uretilen adresten alanlari okur.
// Hatalar Turkce, adim numarali ve loglanabilir bicimde raporlanir.
// ---------------------------------------------------------------------------
#pragma once

#include "config/offsets.h"
#include "memory/memory_reader.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace ara {

// "0x10, 0x24, 8" veya "0x10 0x24" bicimini ayristirir.
// Bos metin gecerli sayilir (dolaylama yok) ve bos vektor dondurur.
bool ParsePointerChain(std::string_view text, std::vector<uint64_t>& offsets,
                       std::string& error);

// Zinciri "0x10, 0x24, 0x8" biciminde yazar.
std::string FormatPointerChain(const std::vector<uint64_t>& offsets);

// `baseAddress` uzerinden zinciri cozer. Her adimda:
//  * isaretci null kontrolu
//  * adres + ofset tasma kontrolu
//  * ReadProcessMemory basarisi
// denetlenir. Basarida `outAddress` nihai (null olmayan) adrestir.
bool ResolvePointerChain(IMemoryReader& reader, uint64_t baseAddress,
                         const std::vector<uint64_t>& offsets,
                         uint64_t& outAddress, std::string& error);

// OffsetChain (modul + rva + offsets) cozumleyicisi; `moduleBase` onceden
// ModuleResolver tarafindan cozulmus olmalidir (boylece bu katman Windows
// API'sine bagimli kalmaz).
bool ResolveOffsetChain(IMemoryReader& reader, uint64_t moduleBase,
                        const OffsetChain& chain, uint64_t& outAddress,
                        std::string& error);

} // namespace ara
