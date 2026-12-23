// Sengoku Basara 3 Utage (S3HJ08): no background copies of disc files to NAND
// (runs 8 and 11, docs/STATUS.md).
//
// Behind "Loading" the game copies the .arc files of its next menus from the
// disc to /tmp/nativeWii, 256 KB at a time, because the Wii's NAND is faster
// than its disc drive. Here both are the same SD card, so a copy gains nothing,
// and every write held the game thread: 20 seconds at 0 to 3 fps.
//
// 0x807256A0(resources, type, name) queues such a copy. It answers 1 for queued
// or already there, 0 when it takes no more (its table holds 64 files); every
// caller then goes on exactly as after a finished copy, and the loader
// (0x807261C0) reads a file that is not in the table from the disc. The few
// files copied while the game waits (0x80724E74: pause, HOME menu) stay.
#include "abi_bridge.h"

#include <cstdint>

extern "C" uint32_t Basara3_QueueNandCopy_807256A0(uint32_t, uint32_t, uint32_t) { return 0; }
PPC_NATIVE_OVERRIDE(807256A0, Basara3_QueueNandCopy_807256A0, uint32_t,
                    (uint32_t resources, uint32_t type, uint32_t name), (resources, type, name));
