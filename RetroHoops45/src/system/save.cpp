// RetroHoops45 - corruption-safe record files (see save.h)
#include "save.h"
#include "platform/nspire_platform.h"
#include <stdio.h>
#include <string.h>

namespace save {

static uint32_t s_table[256];
static bool s_tableReady = false;

uint32_t crc32(const void* data, size_t n, uint32_t crc) {
    if (!s_tableReady) {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            s_table[i] = c;
        }
        s_tableReady = true;
    }
    const uint8_t* p = (const uint8_t*)data;
    crc = ~crc;
    for (size_t i = 0; i < n; ++i) crc = s_table[(crc ^ p[i]) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

struct Header {
    char magic[4];
    char kind[4];
    uint16_t version;
    uint16_t reserved;
    uint32_t size;
    uint32_t seq;
    uint32_t crc;
    uint32_t hcrc;      // crc32 of the bytes above
};
static_assert(sizeof(Header) == 28, "header layout");

void slotPath(const char* base, int slot, char* out, int outLen) {
    // ".tns" so the files are visible (and transferable) in the calculator's
    // document browser; they are data, not programs.
    snprintf(out, (size_t)outLen, "%s%s_%c.tns", platform::dataDir(), base, slot ? 'b' : 'a');
}

// Reads and validates one slot header (and optionally the payload).
// data == 0 && verify: the payload CRC is checked by streaming through a small buffer.
static Result readSlot(const char* base, int slot, const char kind[4], uint16_t version, Header* h, void* data, uint32_t size,
                       bool verify = false) {
    char path[256];
    slotPath(base, slot, path, sizeof(path));
    FILE* f = fopen(path, "rb");
    if (!f) return NOT_FOUND;
    Result r = OK;
    if (fread(h, 1, sizeof(Header), f) != sizeof(Header)) r = CORRUPT;
    else if (memcmp(h->magic, "RH45", 4) != 0 || memcmp(h->kind, kind, 4) != 0) r = CORRUPT;
    else if (crc32(h, offsetof(Header, hcrc)) != h->hcrc) r = CORRUPT;
    else if (h->version != version || h->size != size) r = WRONG_VERSION;
    else if (data) {
        if (fread(data, 1, size, f) != size) r = CORRUPT;
        else if (crc32(data, size) != h->crc) r = CORRUPT;
    } else if (verify) {
        uint8_t buf[512];
        uint32_t left = size, crc = 0;
        while (left > 0 && r == OK) {
            uint32_t n = left < sizeof(buf) ? left : (uint32_t)sizeof(buf);
            if (fread(buf, 1, n, f) != n) r = CORRUPT;
            else crc = crc32(buf, n, crc);
            left -= n;
        }
        if (r == OK && crc != h->crc) r = CORRUPT;
    }
    fclose(f);
    return r;
}

Result write(const char* base, const char kind[4], uint16_t version, const void* data, uint32_t size) {
    // pick the slot that does not hold the newest valid copy
    Header ha, hb;
    bool va = readSlot(base, 0, kind, version, &ha, 0, size, true) == OK;
    bool vb = readSlot(base, 1, kind, version, &hb, 0, size, true) == OK;
    uint32_t seq = 1;
    int slot = 0;
    if (va && vb) { slot = ha.seq > hb.seq ? 1 : 0; seq = (ha.seq > hb.seq ? ha.seq : hb.seq) + 1; }
    else if (va) { slot = 1; seq = ha.seq + 1; }
    else if (vb) { slot = 0; seq = hb.seq + 1; }
    Header h;
    memcpy(h.magic, "RH45", 4);
    memcpy(h.kind, kind, 4);
    h.version = version;
    h.reserved = 0;
    h.size = size;
    h.seq = seq;
    h.crc = crc32(data, size);
    h.hcrc = crc32(&h, offsetof(Header, hcrc));
    char path[256];
    slotPath(base, slot, path, sizeof(path));
    FILE* f = fopen(path, "wb");
    if (!f) return IO_ERROR;
    bool ok = fwrite(&h, 1, sizeof(h), f) == sizeof(h) && fwrite(data, 1, size, f) == size;
    ok = (fflush(f) == 0) && ok;
    ok = (fclose(f) == 0) && ok;
    if (!ok) return IO_ERROR;
    // verify what actually reached the disk
    Header hv;
    if (readSlot(base, slot, kind, version, &hv, 0, size, true) != OK || hv.seq != seq) return IO_ERROR;
    return OK;
}

Result read(const char* base, const char kind[4], uint16_t version, void* data, uint32_t size) {
    Header ha, hb;
    Result ra = readSlot(base, 0, kind, version, &ha, 0, size, true);
    Result rb = readSlot(base, 1, kind, version, &hb, 0, size, true);
    // newest valid first, fall back to the other slot if its payload is damaged
    int order[2] = {0, 1};
    if (ra == OK && rb == OK && hb.seq > ha.seq) { order[0] = 1; order[1] = 0; }
    else if (ra != OK && rb == OK) { order[0] = 1; order[1] = 0; }
    Result best = (ra == NOT_FOUND && rb == NOT_FOUND) ? NOT_FOUND
                : (ra == WRONG_VERSION || rb == WRONG_VERSION) ? WRONG_VERSION : CORRUPT;
    for (int i = 0; i < 2; ++i) {
        Header h;
        if (readSlot(base, order[i], kind, version, &h, data, size) == OK) return OK;
    }
    return best;
}

bool exists(const char* base) {
    char path[256];
    for (int s = 0; s < 2; ++s) {
        slotPath(base, s, path, sizeof(path));
        FILE* f = fopen(path, "rb");
        if (f) { fclose(f); return true; }
    }
    return false;
}

void erase(const char* base) {
    char path[256];
    for (int s = 0; s < 2; ++s) {
        slotPath(base, s, path, sizeof(path));
        remove(path);
    }
}

const char* resultName(Result r) {
    switch (r) {
    case OK: return "OK";
    case NOT_FOUND: return "NO SAVE";
    case CORRUPT: return "SAVE DAMAGED";
    case WRONG_VERSION: return "OLD SAVE VERSION";
    default: return "DISK ERROR";
    }
}

} // namespace save
