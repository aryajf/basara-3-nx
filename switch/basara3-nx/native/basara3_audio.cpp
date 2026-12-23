// Sengoku Basara 3 Utage (S3HJ08): AIStopDMA (0x805590F0), which the toolkit has
// no native for. It clears the enable bit in 0xCC005036; the movie player calls
// it when the video ends and the run stopped there (run 7, docs/STATUS.md).
// Every caller sets the buffer again (AIInitDMA) before its next AIStartDMA, so
// forgetting the buffer stops the callbacks the same way.
#include "abi_bridge.h"

#include <cstdint>

extern "C" void AIInitDMA_80123fcc(uint32_t start_addr, uint32_t length);

extern "C" void Basara3_AIStopDMA_805590F0() { AIInitDMA_80123fcc(0, 0); }
PPC_NATIVE_OVERRIDE_VOID(805590F0, Basara3_AIStopDMA_805590F0, (), ());
