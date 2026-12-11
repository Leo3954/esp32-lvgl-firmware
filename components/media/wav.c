#include "wav.h"
#include <limits.h>
#include <string.h>

static uint16_t le16(const unsigned char *p)
{
    return (uint16_t)p[0] | (uint16_t)p[1] << 8;
}

static uint32_t le32(const unsigned char *p)
{
    return (uint32_t)le16(p) | (uint32_t)le16(p + 2) << 16;
}

bool wav_read_header(FILE *file, wav_info_t *info)
{
    unsigned char header[16];
    if (fread(header, 1, 12, file) != 12 || memcmp(header, "RIFF", 4) ||
        memcmp(header + 8, "WAVE", 4)) {
        return false;
    }
    uint32_t size = le32(header + 4);
    if (size < 4 || size > LONG_MAX - 8) {
        return false;
    }
    uint32_t end = size + 8;
    bool has_format = false;
    for (uint32_t pos = 12; end - pos >= 8;) {
        if (fread(header, 1, 8, file) != 8) {
            return false;
        }
        size = le32(header + 4);
        pos += 8;
        if (size > end - pos || (size & 1) > end - pos - size) {
            return false;
        }
        if (memcmp(header, "fmt ", 4) == 0) {
            if (size < sizeof(header) || fread(header, 1, sizeof(header), file) != sizeof(header)) {
                return false;
            }
            info->channels = le16(header + 2);
            info->rate = le32(header + 4);
            if (le16(header) != 1 || (info->channels != 1 && info->channels != 2) ||
                le16(header + 14) != 16 || le16(header + 12) != info->channels * 2 ||
                info->rate < 8000 || info->rate > 48000) {
                return false;
            }
            has_format = true;
        } else if (memcmp(header, "data", 4) == 0) {
            info->remaining = size;
            return has_format && size > 0 && size % (info->channels * 2) == 0;
        }
        pos += size + (size & 1);
        if (fseek(file, (long)pos, SEEK_SET) != 0) {
            return false;
        }
    }
    return false;
}
