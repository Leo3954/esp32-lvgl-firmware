#include "music_font.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "miniz.h"

enum { GLYPH_WIDTH = 20, GLYPH_HEIGHT = 22, ENTRY_BYTES = 2 + GLYPH_WIDTH * GLYPH_HEIGHT / 2 };
extern const uint8_t font_start[] asm("_binary_music_han_bin_start");
extern const uint8_t font_end[] asm("_binary_music_han_bin_end");
static uint8_t *glyph_data;
static size_t glyph_count;

static uint16_t read_u16(const uint8_t *data)
{
    return data[0] | (uint16_t)data[1] << 8;
}

void music_font_prepare(void)
{
    if (glyph_data) return;
    size_t size = read_u16(font_start) | (uint32_t)read_u16(font_start + 2) << 16;
    if (!size || size % ENTRY_BYTES || size > 2 * 1024 * 1024) return;
    uint8_t *data = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    tinfl_decompressor *decoder = heap_caps_malloc(sizeof(*decoder), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (data && decoder) {
        size_t input = font_end - font_start - 4;
        size_t output = size;
        tinfl_init(decoder);
        if (tinfl_decompress(decoder, font_start + 4, &input, data, data, &output,
                             TINFL_FLAG_PARSE_ZLIB_HEADER | TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF) ==
            TINFL_STATUS_DONE && output == size) {
            glyph_count = size / ENTRY_BYTES;
            glyph_data = data;
            ESP_LOGI("music_font", "Loaded %zu title glyphs into PSRAM", glyph_count);
        }
    }
    heap_caps_free(decoder);
    if (!glyph_data) {
        heap_caps_free(data);
        ESP_LOGW("music_font", "Cannot load the music glyphs into PSRAM");
    }
}

void music_font_release(void)
{
    heap_caps_free(glyph_data);
    glyph_data = NULL;
    glyph_count = 0;
}

static bool find_glyph(const lv_font_t *font, lv_font_glyph_dsc_t *out, uint32_t letter, uint32_t next)
{
    (void)font;
    (void)next;
    if (letter > UINT16_MAX) return false;
    size_t lo = 0, hi = glyph_count;
    while (lo < hi) {
        size_t index = lo + (hi - lo) / 2;
        uint32_t codepoint = read_u16(glyph_data + index * ENTRY_BYTES);
        if (codepoint < letter) lo = index + 1;
        else if (codepoint > letter) hi = index;
        else {
            out->adv_w = out->box_w = GLYPH_WIDTH;
            out->box_h = GLYPH_HEIGHT;
            out->ofs_x = 0;
            out->ofs_y = -5;
            out->stride = 0;
            out->format = LV_FONT_GLYPH_FORMAT_A8;
            out->is_placeholder = false;
            out->gid.index = index;
            return true;
        }
    }
    return false;
}

static const void *glyph_bitmap(lv_font_glyph_dsc_t *glyph, lv_draw_buf_t *buffer)
{
    if (!buffer || glyph->gid.index >= glyph_count) return NULL;
    const uint8_t *packed = glyph_data + glyph->gid.index * ENTRY_BYTES + 2;
    const uint32_t stride = buffer->header.stride;
    for (unsigned y = 0; y < GLYPH_HEIGHT; ++y) {
        for (unsigned x = 0; x < GLYPH_WIDTH; x += 2) {
            uint8_t byte = packed[y * (GLYPH_WIDTH / 2) + x / 2];
            buffer->data[y * stride + x] = (byte >> 4) * 17;
            buffer->data[y * stride + x + 1] = (byte & 15) * 17;
        }
    }
    return buffer;
}

const lv_font_t music_han_font = {
    .get_glyph_dsc = find_glyph,
    .get_glyph_bitmap = glyph_bitmap,
    .line_height = 21,
    .base_line = 4,
    .fallback = &lv_font_source_han_sans_sc_14_cjk,
};
