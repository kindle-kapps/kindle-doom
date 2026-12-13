#ifndef KINDLE_TOUCH_H
#define KINDLE_TOUCH_H

#include <stdbool.h>

typedef struct {
    int x, y;
    bool down;
} KindleContact;

typedef void (*KindleTouchHandler)(const KindleContact *contacts, int count);

bool kindle_touch_open(void);
bool kindle_touch_poll(KindleTouchHandler handler);
void kindle_touch_close(void);

#endif
