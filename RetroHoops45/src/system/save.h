// RetroHoops45 - corruption-safe record files
//
// Every record (settings, franchise) is stored twice, in an "A" and a "B" file
// next to the game's .tns. Each write goes to the slot that does NOT hold the
// newest valid copy, so a crash, a battery pull or a full disk in the middle of
// a write can only damage the copy being written - the previous one survives.
//
// File layout (little endian):
//   magic 'RH45' | kind (4 chars) | version u16 | reserved u16 | size u32 |
//   sequence u32 | crc32(payload) u32 | header crc32 u32 | payload[size]
#pragma once
#include <stdint.h>
#include <stddef.h>

namespace save {

uint32_t crc32(const void* data, size_t n, uint32_t crc = 0);

enum Result { OK = 0, NOT_FOUND, CORRUPT, WRONG_VERSION, IO_ERROR };

// kind: 4-character tag, e.g. "CNFG" / "FRAN". base: file name stem, e.g. "rh45cfg".
Result write(const char* base, const char kind[4], uint16_t version, const void* data, uint32_t size);
Result read(const char* base, const char kind[4], uint16_t version, void* data, uint32_t size);
bool exists(const char* base);
void erase(const char* base);
const char* resultName(Result r);

// Path of slot 0 (A) / 1 (B) for a base name (used by tests and the docs).
void slotPath(const char* base, int slot, char* out, int outLen);

} // namespace save
