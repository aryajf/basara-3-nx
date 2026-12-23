// Sengoku Basara 3 Utage (S3HJ08): the frame flip needs a real retrace wait
// (run 2, docs/STATUS.md).
//
// The renderer's present (0x8071B3A4) marks a flip as pending and, on the next
// frame, waits for it:
//
//     8071B534  bl   VIWaitForRetrace
//     8071B53C  lbz  r0, 0x2280(r3)     ; read once
//     8071B540  cmpwi r0, 0
//     8071B544  bne  8071B540           ; never reads it again
//
// Its pre-retrace callback (0x8071B79C) does the flip and clears the flag, so
// on the console one wait is always enough. The runtime returns from the wait
// at once when the frame is already late, before any callback: the flag was
// still set and the main thread spun there for good.
#include "memory.h"

#include <cstdint>

// (patch 0007) true while VIWaitForRetrace has to wait, however late the frame.
extern "C" bool WiinxViMustWait() {
    constexpr uint32_t kRendererPtr = 0x808F3FF0u;       // r13 - 25904
    constexpr uint32_t kFlipPending = 0x20000u + 8832u;  // the renderer's flag byte
    const uint32_t renderer = Memory::Read32(kRendererPtr);
    if (renderer == 0 || !Memory::Contains(renderer + kFlipPending, 1)) return false;
    return Memory::Read8(renderer + kFlipPending) != 0;
}
