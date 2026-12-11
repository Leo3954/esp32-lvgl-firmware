#include "photo.h"
#include "jpeg_decoder.h"
#include "esp_heap_caps.h"
#include <stdio.h>
#include <stdlib.h>

enum {
    MAX_JPEG_BYTES = 4 * 1024 * 1024,
    MAX_DECODE_BYTES = 2 * 1024 * 1024,
    PREVIEW_W = 320,
    PREVIEW_H = 240,
};

static unsigned be16(const uint8_t *data)
{
    return (unsigned)data[0] * 256 + data[1];
}

static bool baseline_size(const uint8_t *data, size_t size, unsigned *width, unsigned *height)
{
    if (size < 4 || be16(data) != 0xffd8) {
        return false;
    }
    size_t pos = 2;
    while (size - pos >= 4 && data[pos] == 0xff) {
        while (pos < size && data[pos] == 0xff) {
            ++pos;
        }
        if (size - pos < 3) {
            break;
        }
        unsigned marker = data[pos++];
        unsigned length = be16(data + pos);
        if (length < 2 || length > size - pos || marker == 0xda || marker == 0xd9) {
            break;
        }
        if (marker == 0xc0) {
            if (length < 8 || data[pos + 2] != 8) {
                return false;
            }
            *height = be16(data + pos + 3);
            *width = be16(data + pos + 5);
            return *width && *height;
        }
        pos += length;
    }
    return false;
}

static media_state_t fit_preview(const uint16_t *input, unsigned width, unsigned height, media_photo_t *photo)
{
    unsigned w = width;
    unsigned h = height;
    if (w > PREVIEW_W) {
        h = h * PREVIEW_W / w;
        w = PREVIEW_W;
    }
    if (h > PREVIEW_H) {
        w = w * PREVIEW_H / h;
        h = PREVIEW_H;
    }
    w = w ? w : 1;
    h = h ? h : 1;
    unsigned stride = (w * sizeof(uint16_t) + 3U) & ~3U;
    uint8_t *pixels = heap_caps_calloc(h, stride, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!pixels) {
        return MEDIA_PHOTO_MEMORY;
    }
    for (unsigned y = 0; y < h; ++y) {
        uint16_t *dest = (uint16_t *)(pixels + y * stride);
        const uint16_t *src = input + (y * height / h) * width;
        for (unsigned x = 0; x < w; ++x) {
            dest[x] = src[x * width / w];
        }
    }
    *photo = (media_photo_t){ .pixels = pixels, .width = w, .height = h, .stride = stride };
    return MEDIA_PHOTO_READY;
}

static media_state_t decode(uint8_t *data, size_t size, media_photo_t *photo)
{
    unsigned original_w, original_h;
    if (!baseline_size(data, size, &original_w, &original_h)) {
        return MEDIA_PHOTO_ERROR;
    }
    const esp_jpeg_image_scale_t scales[] = {
        JPEG_IMAGE_SCALE_0, JPEG_IMAGE_SCALE_1_2, JPEG_IMAGE_SCALE_1_4, JPEG_IMAGE_SCALE_1_8,
    };
    unsigned shift = 0;
    while (shift < 3) {
        unsigned w = original_w >> (shift + 1);
        unsigned h = original_h >> (shift + 1);
        if (!w || !h || (w < PREVIEW_W && h < PREVIEW_H)) {
            break;
        }
        ++shift;
    }
    unsigned width = original_w >> shift;
    unsigned height = original_h >> shift;
    if ((uint64_t)width * height * sizeof(uint16_t) > MAX_DECODE_BYTES) {
        return MEDIA_PHOTO_TOO_LARGE;
    }
    size_t bytes = width * height * sizeof(uint16_t);
    uint16_t *decoded = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!decoded) {
        return MEDIA_PHOTO_MEMORY;
    }
    esp_jpeg_image_cfg_t config = {
        .indata = data,
        .indata_size = size,
        .outbuf = (uint8_t *)decoded,
        .outbuf_size = bytes,
        .out_format = JPEG_IMAGE_FORMAT_RGB565,
        .out_scale = scales[shift],
    };
    esp_jpeg_image_output_t output;
    media_state_t result = MEDIA_PHOTO_ERROR;
    if (esp_jpeg_decode(&config, &output) == ESP_OK && output.width == width && output.height == height) {
        result = fit_preview(decoded, width, height, photo);
    }
    free(decoded);
    return result;
}

media_state_t photo_read(const char *path, media_photo_t *photo)
{
    FILE *file = fopen(path, "rb");
    if (!file) {
        return MEDIA_READ_ERROR;
    }
    long size = fseek(file, 0, SEEK_END) == 0 ? ftell(file) : -1;
    if (size > MAX_JPEG_BYTES) {
        fclose(file);
        return MEDIA_PHOTO_TOO_LARGE;
    }
    if (size <= 0 || fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return MEDIA_PHOTO_ERROR;
    }
    uint8_t *data = heap_caps_malloc((size_t)size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!data) {
        fclose(file);
        return MEDIA_PHOTO_MEMORY;
    }
    size_t read = fread(data, 1, (size_t)size, file);
    fclose(file);
    media_state_t result = read == (size_t)size ? decode(data, read, photo) : MEDIA_READ_ERROR;
    free(data);
    return result;
}
