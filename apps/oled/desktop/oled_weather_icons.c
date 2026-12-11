#include "oled_weather_icons.h"

enum { ICON_SIZE = 20, ICON_STRIDE = 4, PALETTE_BYTES = 8 };
/* White logical background and black logical ink, matching the OLED labels. */
#define PALETTE 255, 255, 255, 255, 0, 0, 0, 255
#define ROW(bits) ((bits) >> 16), (((bits) >> 8) & 0xff), ((bits) & 0xff), 0

static const LV_ATTRIBUTE_MEM_ALIGN uint8_t pixels[][PALETTE_BYTES + ICON_SIZE * ICON_STRIDE] = {
    [OLED_SKY_CLEAR] = {
        PALETTE,
        ROW(0x004000), ROW(0x004000), ROW(0x204040), ROW(0x104080),
        ROW(0x080100), ROW(0x00f000), ROW(0x010800), ROW(0x020400),
        ROW(0x040200), ROW(0xf402f0), ROW(0x040200), ROW(0x040200),
        ROW(0x020400), ROW(0x010800), ROW(0x00f000), ROW(0x080100),
        ROW(0x104080), ROW(0x204040), ROW(0x004000), ROW(0x004000),
    },
    [OLED_SKY_PARTLY_CLOUDY] = {
        PALETTE,
        ROW(0x020800), ROW(0x021000), ROW(0x402000), ROW(0x270000),
        ROW(0x18c000), ROW(0x104000), ROW(0xe02f00), ROW(0x21e000),
        ROW(0x233000), ROW(0x165800), ROW(0x0c0f80), ROW(0x1800c0),
        ROW(0x300040), ROW(0x600060), ROW(0x400020), ROW(0x400060),
        ROW(0x600040), ROW(0x3000c0), ROW(0x1fff80), ROW(0x000000),
    },
    [OLED_SKY_CLOUDY] = {
        PALETTE,
        ROW(0x000000), ROW(0x000000), ROW(0x000000), ROW(0x000000),
        ROW(0x01e000), ROW(0x033000), ROW(0x061800), ROW(0x0c0f80),
        ROW(0x1800c0), ROW(0x300040), ROW(0x600060), ROW(0x400020),
        ROW(0x400060), ROW(0x600040), ROW(0x3000c0), ROW(0x1fff80),
        ROW(0x000000), ROW(0x000000), ROW(0x000000), ROW(0x000000),
    },
    [OLED_SKY_FOG] = {
        PALETTE,
        ROW(0x000000), ROW(0x01e000), ROW(0x033000), ROW(0x061800),
        ROW(0x0c0f80), ROW(0x1800c0), ROW(0x300040), ROW(0x600060),
        ROW(0x400020), ROW(0x400060), ROW(0x600040), ROW(0x3000c0),
        ROW(0x1fff80), ROW(0x000000), ROW(0x1fffc0), ROW(0x000000),
        ROW(0x000000), ROW(0x7fff00), ROW(0x000000), ROW(0x01ffc0),
    },
    [OLED_SKY_RAIN] = {
        PALETTE,
        ROW(0x000000), ROW(0x01e000), ROW(0x033000), ROW(0x061800),
        ROW(0x0c0f80), ROW(0x1800c0), ROW(0x300040), ROW(0x600060),
        ROW(0x400020), ROW(0x400060), ROW(0x600040), ROW(0x3000c0),
        ROW(0x1fff80), ROW(0x000000), ROW(0x042100), ROW(0x084200),
        ROW(0x084200), ROW(0x108400), ROW(0x108400), ROW(0x000000),
    },
    [OLED_SKY_SNOW] = {
        PALETTE,
        ROW(0x000000), ROW(0x01e000), ROW(0x033000), ROW(0x061800),
        ROW(0x0c0f80), ROW(0x1800c0), ROW(0x300040), ROW(0x600060),
        ROW(0x400020), ROW(0x400060), ROW(0x600040), ROW(0x3000c0),
        ROW(0x1fff80), ROW(0x000000), ROW(0x040400), ROW(0x0e0e00),
        ROW(0x040400), ROW(0x004000), ROW(0x00e000), ROW(0x004000),
    },
    [OLED_SKY_THUNDER] = {
        PALETTE,
        ROW(0x000000), ROW(0x01e000), ROW(0x033000), ROW(0x061800),
        ROW(0x0c0f80), ROW(0x1800c0), ROW(0x300040), ROW(0x600060),
        ROW(0x400020), ROW(0x400060), ROW(0x600040), ROW(0x3000c0),
        ROW(0x1fff80), ROW(0x007e00), ROW(0x00fc00), ROW(0x01f800),
        ROW(0x03fe00), ROW(0x00f800), ROW(0x00c000), ROW(0x010000),
    },
};

#define ICON(sky) [sky] = { \
    .header = {.magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_I1, \
               .w = ICON_SIZE, .h = ICON_SIZE, .stride = ICON_STRIDE}, \
    .data_size = sizeof(pixels[sky]), .data = pixels[sky], \
}
static const lv_image_dsc_t icons[] = {
    ICON(OLED_SKY_CLEAR), ICON(OLED_SKY_PARTLY_CLOUDY), ICON(OLED_SKY_CLOUDY),
    ICON(OLED_SKY_FOG), ICON(OLED_SKY_RAIN), ICON(OLED_SKY_SNOW), ICON(OLED_SKY_THUNDER),
};

const lv_image_dsc_t *oled_weather_icon(oled_sky_t sky)
{
    return sky == OLED_SKY_NONE ? NULL : &icons[sky];
}
