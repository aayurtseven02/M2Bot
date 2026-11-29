#pragma once
#include <cstdint>
#include <vector>

namespace Metin2 {
    // metin2client.bin taban ofsetleri
    inline uintptr_t LocalPlayer = 0x00000000;
    inline uintptr_t EntityListBase = 0x00000000;
    inline uintptr_t TargetVIDOffset = 0x00000000;

    // Oyuncu pointer zinciri
    inline std::vector<uintptr_t> PlayerChain = {};

    // Varlik yapi ofsetleri
    inline uintptr_t OffHP = 0x0000;
    inline uintptr_t OffMaxHP = 0x0000;
    inline uintptr_t OffVID = 0x0000;
    inline uintptr_t OffPosX = 0x0000;
    inline uintptr_t OffPosY = 0x0000;

    // Tarama ust siniri
    inline constexpr size_t EntityCount = 512;
}
