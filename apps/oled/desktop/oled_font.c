#include "oled_font.h"
#include "cbin_font.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "miniz.h"

_Static_assert(sizeof(lv_font_fmt_txt_glyph_dsc_t) == 16,
               "The XiaoZhi CBIN font requires LV_FONT_FMT_TXT_LARGE");

enum { WIDTH = 12, HEIGHT = 14, BASELINE = 11, METADATA = 3, ENTRY_BYTES = METADATA + WIDTH * HEIGHT / 8 };
extern const uint8_t font_start[] asm("_binary_oled_thin_bin_start");
extern const uint8_t font_end[] asm("_binary_oled_thin_bin_end");
extern uint8_t common_font_bin[] asm("_binary_font_noto_sans_common_14_1_bin_start");
LV_FONT_DECLARE(font_noto_sans_basic_14_1);
LV_FONT_DECLARE(font_material_symbols_14_1);
static uint8_t *glyphs;
static size_t count;

static void prepare_extra_glyphs(void)
{
    size_t bytes = font_end - font_start;
    if (glyphs || bytes <= 4) return;
    uint32_t size = font_start[0] | (uint32_t)font_start[1] << 8 |
                    (uint32_t)font_start[2] << 16 | (uint32_t)font_start[3] << 24;
    if (!size || size > 256 * 1024 || size % ENTRY_BYTES) return;
    uint8_t *data = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    tinfl_decompressor *decoder = heap_caps_malloc(sizeof(*decoder), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    bool loaded = false;
    if (data && decoder) {
        size_t input = bytes - 4, output = size;
        tinfl_init(decoder);
        loaded = tinfl_decompress(decoder, font_start + 4, &input, data, data, &output,
                                  TINFL_FLAG_PARSE_ZLIB_HEADER | TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF)
                 == TINFL_STATUS_DONE && output == size;
    }
    heap_caps_free(decoder);
    if (loaded) {
        glyphs = data;
        count = size / ENTRY_BYTES;
    } else {
        heap_caps_free(data);
        ESP_LOGW("oled_font", "Thin font unavailable");
    }
}

static bool find_glyph(const lv_font_t *font, lv_font_glyph_dsc_t *out, uint32_t letter, uint32_t next)
{
    (void)font;
    (void)next;
    size_t low = 0, high = count;
    while (low < high) {
        size_t index = low + (high - low) / 2;
        const uint8_t *entry = glyphs + index * ENTRY_BYTES;
        uint32_t codepoint = entry[0] | (uint32_t)entry[1] << 8;
        if (codepoint < letter) low = index + 1;
        else if (codepoint > letter) high = index;
        else {
            out->adv_w = entry[2];
            out->box_w = WIDTH;
            out->box_h = HEIGHT;
            out->ofs_x = 0;
            out->ofs_y = BASELINE - HEIGHT;
            out->stride = 0;
            out->format = LV_FONT_GLYPH_FORMAT_A8;
            out->is_placeholder = false;
            out->gid.index = index;
            return true;
        }
    }
    return false;
}

static const void *bitmap(lv_font_glyph_dsc_t *glyph, lv_draw_buf_t *buffer)
{
    if (!buffer || glyph->gid.index >= count) return NULL;
    const uint8_t *bits = glyphs + glyph->gid.index * ENTRY_BYTES + METADATA;
    for (unsigned y = 0; y < HEIGHT; ++y) {
        for (unsigned x = 0; x < WIDTH; ++x) {
            unsigned bit = y * WIDTH + x;
            buffer->data[y * buffer->header.stride + x] = (bits[bit / 8] & (0x80U >> (bit % 8))) ? 255 : 0;
        }
    }
    return buffer;
}

static const lv_font_t extra_glyph_font = {
    .get_glyph_dsc = find_glyph,
    .get_glyph_bitmap = bitmap,
    .line_height = HEIGHT,
    .base_line = HEIGHT - BASELINE,
};

const lv_font_t *oled_font_prepare(void)
{
    static lv_font_t text, icons;
    if (text.get_glyph_dsc) return &text;

    prepare_extra_glyphs();
    lv_font_t *common = cbin_font_create(common_font_bin);
    if (common) common->fallback = &extra_glyph_font;
    icons = font_material_symbols_14_1;
    icons.fallback = common ? common : &extra_glyph_font;
    text = font_noto_sans_basic_14_1;
    text.fallback = &icons;
    return &text;
}
