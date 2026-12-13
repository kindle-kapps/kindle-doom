#ifndef KINDLE_FB_H
#define KINDLE_FB_H

#include <stdbool.h>
#include <stdint.h>

enum { PANEL_WIDTH = 600, PANEL_HEIGHT = 800 };

bool kindle_fb_open(void);
bool kindle_fb_draw(const uint8_t *gray, bool full);
bool kindle_fb_clear(void);
void kindle_fb_close(void);

#endif
