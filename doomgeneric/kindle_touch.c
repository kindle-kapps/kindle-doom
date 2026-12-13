#include "kindle_touch.h"
#include "kindle_fb.h"

#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

enum { MAX_CONTACTS = 16 };

/* The KT3 kernel's evdev ABI is time32 even with a time64 musl toolchain. */
struct kindle_input_event {
    int32_t seconds, microseconds;
    uint16_t type, code;
    int32_t value;
};

static int fd = -1, count, slot;
static bool multitouch, slotted, dropped, packet_has_xy;
static struct input_absinfo x_axis, y_axis;
static KindleContact contacts[MAX_CONTACTS], packet;

static bool axes(int device, int x, int y)
{
    return ioctl(device, EVIOCGABS(x), &x_axis) == 0 &&
           ioctl(device, EVIOCGABS(y), &y_axis) == 0 &&
           x_axis.maximum > x_axis.minimum && y_axis.maximum > y_axis.minimum;
}

bool kindle_touch_open(void)
{
    /* KOReader's KindleBasic2 (KT3) uses event0. Probe the other nodes as well. */
    for (int i = 0; i < 16; ++i) {
        char path[40];
        snprintf(path, sizeof(path), "/dev/input/event%d", i);
        int device = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (device < 0)
            continue;
        multitouch = axes(device, ABS_MT_POSITION_X, ABS_MT_POSITION_Y);
        if (multitouch || axes(device, ABS_X, ABS_Y)) {
            struct input_absinfo slots;
            fd = device;
            slotted = multitouch && ioctl(fd, EVIOCGABS(ABS_MT_SLOT), &slots) == 0;
            slot = slotted ? slots.value : 0;
            /* Keep taps away from the stock UI; closing the fd releases the grab. */
            if (ioctl(fd, EVIOCGRAB, 1) != 0)
                fprintf(stderr, "Touch input: could not grab the device\n");
            fprintf(stderr, "Touch input: %s (%s)\n", path,
                    slotted ? "slots" : multitouch ? "packets" : "single touch");
            return true;
        }
        close(device);
    }
    fprintf(stderr, "No Kindle touch input device found\n");
    return false;
}

static int coordinate(int value, struct input_absinfo axis, int size)
{
    if (value <= axis.minimum)
        return 0;
    if (value >= axis.maximum)
        return size - 1;
    return (value - axis.minimum) * (size - 1) / (axis.maximum - axis.minimum);
}

static void collect_packet(void)
{
    if (packet_has_xy && count < MAX_CONTACTS)
        contacts[count++] = packet;
    packet_has_xy = false;
    packet = (KindleContact){0};
}

bool kindle_touch_poll(KindleTouchHandler handler)
{
    struct kindle_input_event event;
    for (int i = 0; i < 64; ++i) {
        ssize_t result = read(fd, &event, sizeof(event));
        if (result < 0 && errno == EINTR)
            continue;
        if (result < 0 && errno == EAGAIN)
            return true;
        if (result != sizeof(event)) {
            perror("Reading Kindle touch input");
            kindle_touch_close();
            return false;
        }
        if (event.type == EV_SYN) {
            if (event.code == SYN_DROPPED) {
                memset(contacts, 0, sizeof(contacts));
                count = 0;
                packet_has_xy = false;
                packet = (KindleContact){0};
                dropped = true;
                handler(contacts, 0);
            } else if (event.code == SYN_REPORT) {
                if (!dropped) {
                    if (multitouch && !slotted)
                        collect_packet();
                    handler(contacts, slotted ? MAX_CONTACTS : multitouch ? count : 1);
                }
                count = 0;
                dropped = false;
            } else if (!dropped && event.code == SYN_MT_REPORT && multitouch && !slotted) {
                collect_packet();
            }
        } else if (!dropped && event.type == EV_ABS) {
            if (slotted && event.code == ABS_MT_SLOT)
                slot = event.value;
            if (slot < 0 || slot >= MAX_CONTACTS)
                continue;
            KindleContact *touch = multitouch && !slotted ? &packet : &contacts[slot];
            if (event.code == ABS_MT_TRACKING_ID && multitouch) {
                touch->down = event.value >= 0;
            } else if (event.code == (multitouch ? ABS_MT_POSITION_X : ABS_X)) {
                touch->x = coordinate(event.value, x_axis, PANEL_WIDTH);
                if (multitouch && !slotted)
                    packet_has_xy = touch->down = true;
            } else if (event.code == (multitouch ? ABS_MT_POSITION_Y : ABS_Y)) {
                touch->y = coordinate(event.value, y_axis, PANEL_HEIGHT);
                if (multitouch && !slotted)
                    packet_has_xy = touch->down = true;
            } else if (!slotted && event.code == ABS_MT_TOUCH_MAJOR && event.value == 0) {
                touch->down = false;
            }
        } else if (!dropped && event.type == EV_KEY && event.code == BTN_TOUCH) {
            if (!multitouch)
                contacts[0].down = event.value != 0;
            else if (!slotted && event.value == 0) {
                count = 0;
                packet_has_xy = false;
                packet = (KindleContact){0};
            }
        }
    }
    return true;
}

void kindle_touch_close(void)
{
    if (fd >= 0)
        close(fd);
    fd = -1;
}
