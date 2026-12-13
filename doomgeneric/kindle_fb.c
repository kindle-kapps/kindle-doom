/* Ordered dither from raw2gmv by geekmaster, Copyright (C) 2012 (MIT).
 * Adapted from the framebuffer code in HimbeersaftLP/kindle-touch-doom. */
#include "kindle_fb.h"
#include "gmplay.h"

#include <errno.h>

enum {
    WAVEFORM_DU = 1,
    WAVEFORM_GC16 = 2,
    GRAYSCALE_INVERTED = 2,
};

struct update_marker {
    uint32_t marker;
    uint32_t collision;
};

#define WAIT_COMPLETE _IOWR('F', 0x2f, struct update_marker)
#define WAIT_COMPLETE_PEARL _IOW('F', 0x2f, uint32_t)
#define WAIT_SUBMISSION _IOW('F', 0x37, uint32_t)

static int fb_fd = -1;
static uint8_t *mapping;
static uint8_t *visible;
static size_t map_size, stride;
static unsigned width, height, rotation;
static uint32_t marker, pending_marker;
static uint8_t white;
static uint8_t dither[8][8][256];
static uint8_t saved[PANEL_WIDTH * PANEL_HEIGHT];
static bool changed;

bool kindle_fb_open(void)
{
    struct fb_var_screeninfo var;
    struct fb_fix_screeninfo fix;

    fb_fd = open("/dev/fb0", O_RDWR | O_CLOEXEC);
    if (fb_fd < 0 || ioctl(fb_fd, FBIOGET_VSCREENINFO, &var) < 0 ||
        ioctl(fb_fd, FBIOGET_FSCREENINFO, &fix) < 0) {
        perror("Opening the Kindle framebuffer");
        return false;
    }

    width = var.xres;
    height = var.yres;
    /* On the KT3 the EPDC's CCW orientation is the panel's native portrait. */
    rotation = (var.rotate + 1) % 4;
    stride = fix.line_length;
    map_size = ((size_t)var.yoffset + height) * stride;
    if (var.bits_per_pixel != 8 || var.rotate > FB_ROTATE_CCW ||
        width != (rotation % 2 ? PANEL_HEIGHT : PANEL_WIDTH) ||
        height != (rotation % 2 ? PANEL_WIDTH : PANEL_HEIGHT) ||
        stride < (size_t)var.xoffset + width ||
        map_size > fix.smem_len) {
        fprintf(stderr, "Unsupported framebuffer mode: %ux%u/%u, rotation %u\n",
                width, height, var.bits_per_pixel, var.rotate);
        return false;
    }

    mapping = mmap(NULL, map_size, PROT_READ | PROT_WRITE, MAP_SHARED, fb_fd, 0);
    if (mapping == MAP_FAILED) {
        mapping = NULL;
        perror("Mapping the Kindle framebuffer");
        return false;
    }
    visible = mapping + var.yoffset * stride + var.xoffset;
    white = var.grayscale == GRAYSCALE_INVERTED || strcmp(fix.id, "eink_fb") == 0 ? 0 : 255;
    marker = (uint32_t)getpid() << 12;

    for (unsigned y = 0; y < height; ++y)
        memcpy(saved + y * width, visible + y * stride, width);

    for (unsigned y = 0; y < 8; ++y) {
        for (unsigned x = 0; x < 8; ++x) {
            unsigned o = x ^ y;
            unsigned threshold = (y >> 2 & 1) | (o >> 1 & 2) | (y << 1 & 4) |
                                 (o << 2 & 8) | (y << 4 & 16) | (o << 5 & 32);
            for (unsigned gray = 0; gray < 256; ++gray)
                dither[y][x][gray] = gray == 255 || threshold < (gray * 63 + 120) / 250
                                      ? white : 255 - white;
        }
    }
    return true;
}

static void wait_complete(void)
{
    if (!pending_marker)
        return;
    struct update_marker update = { .marker = pending_marker };
    int result;
    do {
        result = ioctl(fb_fd, WAIT_COMPLETE, &update);
    } while (result < 0 && errno == EINTR);
    if (result < 0 && (errno == ENOTTY || errno == EINVAL)) {
        while (ioctl(fb_fd, WAIT_COMPLETE_PEARL, &pending_marker) < 0 && errno == EINTR) {}
    }
    pending_marker = 0;
}

static bool refresh(bool full)
{
    struct mxcfb_update_data51 update = {
        .update_region = { .width = width, .height = height },
        .waveform_mode = full ? WAVEFORM_GC16 : WAVEFORM_DU,
        .update_mode = full ? 1 : 0,
        .update_marker = ++marker,
        .temp = 0x1000,
    };
    int result;
    do {
        result = ioctl(fb_fd, EU51, &update);
    } while (result < 0 && errno == EINTR);
    if (result < 0) {
        perror("Submitting a Kindle display update");
        return false;
    }
    pending_marker = update.update_marker;
    if (full)
        wait_complete();
    return true;
}

static void copy_row(uint8_t *out, const uint8_t *in, int step, unsigned y)
{
    for (unsigned x = 0; x < width; ++x) {
        out[x] = dither[y & 7][x & 7][*in];
        if (x + 1 < width)
            in += step;
    }
}

bool kindle_fb_draw(const uint8_t *gray, bool full)
{
    const uint8_t *start = gray;
    int row_step = PANEL_WIDTH, pixel_step = 1;
    switch (rotation) {
    case FB_ROTATE_CW:
        start += PANEL_WIDTH - 1;
        row_step = -1;
        pixel_step = PANEL_WIDTH;
        break;
    case FB_ROTATE_UD:
        start += PANEL_WIDTH * PANEL_HEIGHT - 1;
        row_step = -PANEL_WIDTH;
        pixel_step = -1;
        break;
    case FB_ROTATE_CCW:
        start += PANEL_WIDTH * (PANEL_HEIGHT - 1);
        row_step = 1;
        pixel_step = -PANEL_WIDTH;
        break;
    }

    if (full)
        wait_complete();
    else if (pending_marker)
        while (ioctl(fb_fd, WAIT_SUBMISSION, &pending_marker) < 0 && errno == EINTR) {}
    for (unsigned y = 0; y < height; ++y)
        copy_row(visible + y * stride, start + (int)y * row_step, pixel_step, y);
    changed = true;
    return refresh(full);
}

bool kindle_fb_clear(void)
{
    for (unsigned y = 0; y < height; ++y)
        memset(visible + y * stride, white, width);
    return refresh(true);
}

void kindle_fb_close(void)
{
    if (mapping) {
        if (changed) {
            wait_complete();
            for (unsigned y = 0; y < height; ++y)
                memcpy(visible + y * stride, saved + y * width, width);
            refresh(true);
        }
        munmap(mapping, map_size);
    }
    if (fb_fd >= 0)
        close(fb_fd);
}
