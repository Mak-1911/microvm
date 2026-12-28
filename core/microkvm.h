#pragma once
#include <cstdint>

namespace GuestMemory{
    inline constexpr uint64_t RAM_SIZE = 0x100000;

    inline constexpr uint64_t MMIO_START = 0xD0000;
    inline constexpr uint64_t MMIO_END = 0xD1000;

    // Slot 0
    inline constexpr uint64_t SLOT0_ID = 0;
    inline constexpr uint64_t SLOT0_GPA = 0x00000;
    inline constexpr uint64_t SLOT0_SIZE = MMIO_START - SLOT0_GPA;

    // Slot 1 
    inline constexpr uint64_t SLOT1_ID = 1;
    inline constexpr uint64_t SLOT1_GPA = MMIO_END;
    inline constexpr uint64_t SLOT1_SIZE = RAM_SIZE - SLOT1_GPA;
}