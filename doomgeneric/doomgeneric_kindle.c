#include "doomgeneric.h"
#include "doomkeys.h"
#include "i_system.h"
#include "kindle_fb.h"
#include "kindle_touch.h"

#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

enum {
    VIEW_TOP = 76,
    VIEW_HEIGHT = 450,
    FRAME_INTERVAL_MS = 60,
    KEY_QUEUE_SIZE = 256,
};

enum { EXIT = 256, CANCEL, CONFIRM };

_Static_assert(DOOMGENERIC_RESX == 320 && DOOMGENERIC_RESY == 200,
               "The Kindle display uses Doom's native picture size");

typedef struct {
    int x, y, w, h, key;
    const char *label;
} Button;

static const Button controls[] = {
    {  12,  6,  94, 64, KEY_ESCAPE, "MENU" },
    { 172,  6,  94, 64, KEY_TAB, "MAP" },
    { 334,  6,  94, 64, 'w', "NEXT" },
    { 494,  6,  94, 64, EXIT, "EXIT" },
    {  94, 541, 78, 76, KEY_UPARROW, "UP" },
    {  12, 621, 78, 76, KEY_LEFTARROW, "LEFT" },
    {  94, 621, 78, 76, KEY_DOWNARROW, "DOWN" },
    { 176, 621, 78, 76, KEY_RIGHTARROW, "RIGHT" },
    {  12, 711, 116, 76, KEY_STRAFE_L, "STEP L" },
    { 138, 711, 116, 76, KEY_STRAFE_R, "STEP R" },
    { 334, 541, 116, 76, KEY_USE, "USE" },
    { 464, 541, 124, 156, KEY_FIRE, "FIRE" },
    { 334, 621, 116, 76, KEY_ENTER, "OK" },
    { 334, 711, 116, 76, 'y', "YES" },
    { 464, 711, 124, 76, 'n', "NO" },
};

static const Button dialog[] = {
    { 74, 442, 210, 80, CANCEL, "CANCEL" },
    { 316, 442, 210, 80, CONFIRM, "EXIT" },
};

#define COUNT(array) (sizeof(array) / sizeof((array)[0]))

/* Original 5x7 lettering for the controls and messages. */
static const uint8_t glyphs[][7] = {
    {14,17,17,31,17,17,17}, {30,17,17,30,17,17,30}, {14,17,16,16,16,17,14},
    {30,17,17,17,17,17,30}, {31,16,16,30,16,16,31}, {31,16,16,30,16,16,16},
    {14,17,16,23,17,17,14}, {17,17,17,31,17,17,17}, {31,4,4,4,4,4,31},
    {7,2,2,2,18,18,12}, {17,18,20,24,20,18,17}, {16,16,16,16,16,16,31},
    {17,27,21,21,17,17,17}, {17,25,21,19,17,17,17}, {14,17,17,17,17,17,14},
    {30,17,17,30,16,16,16}, {14,17,17,17,21,18,13}, {30,17,17,30,20,18,17},
    {15,16,16,14,1,1,30}, {31,4,4,4,4,4,4}, {17,17,17,17,17,17,14},
    {17,17,17,17,17,10,4}, {17,17,17,21,21,21,10}, {17,17,10,4,10,17,17},
    {17,17,10,4,4,4,4}, {31,1,2,4,8,16,31},
};

static uint8_t screen[PANEL_WIDTH * PANEL_HEIGHT];
static uint16_t key_queue[KEY_QUEUE_SIZE];
static unsigned read_key, write_key;
static uint32_t buttons_down, next_frame;
static bool confirming, wait_for_release, full_refresh = true, dismiss, ready;
static volatile sig_atomic_t stop_signal;

static void fill(int x, int y, int w, int h, uint8_t gray)
{
    for (int row = y; row < y + h; ++row)
        memset(screen + row * PANEL_WIDTH + x, gray, w);
}

static void label(int center, int top, const char *text, int scale, uint8_t gray)
{
    int width = ((int)strlen(text) * 6 - 1) * scale;
    int left = center - width / 2;
    for (; *text; ++text, left += 6 * scale) {
        if (*text < 'A' || *text > 'Z')
            continue;
        const uint8_t *glyph = glyphs[*text - 'A'];
        for (int y = 0; y < 7; ++y)
            for (int x = 0; x < 5; ++x)
                if (glyph[y] & (16 >> x))
                    fill(left + x * scale, top + y * scale, scale, scale, gray);
    }
}

static void draw_button(const Button *button, bool down)
{
    fill(button->x, button->y, button->w, button->h, 0);
    if (!down)
        fill(button->x + 2, button->y + 2, button->w - 4, button->h - 4, 255);
    label(button->x + button->w / 2, button->y + (button->h - 14) / 2,
          button->label, 2, down ? 255 : 0);
}

static bool contains(const Button *button, const KindleContact *touch)
{
    return touch->x >= button->x && touch->x < button->x + button->w &&
           touch->y >= button->y && touch->y < button->y + button->h;
}

static void push_key(int key, bool pressed)
{
    key_queue[write_key++ % KEY_QUEUE_SIZE] = key | (pressed << 8);
}

static void handle_touch(const KindleContact *contacts, int count)
{
    const Button *buttons = confirming ? dialog : controls;
    unsigned length = confirming ? COUNT(dialog) : COUNT(controls);
    uint32_t pressed = 0;
    bool touching = false;
    for (int i = 0; i < count; ++i) {
        if (!contacts[i].down)
            continue;
        touching = true;
        for (unsigned j = 0; j < length; ++j)
            if (contains(&buttons[j], &contacts[i]))
                pressed |= 1U << j;
    }
    if (!ready) {
        dismiss |= touching;
        return;
    }
    if (wait_for_release) {
        wait_for_release = touching;
        return;
    }

    uint32_t edges = buttons_down ^ pressed;
    for (unsigned j = 0; j < length; ++j) {
        unsigned bit = 1U << j;
        int key = buttons[j].key;
        if (!(edges & bit))
            continue;
        if (key < EXIT) {
            push_key(key, (pressed & bit) != 0);
        } else if (pressed & bit) {
            if (key == CONFIRM) {
                dismiss = true;
                break;
            }
            if (key == EXIT) {
                /* Release any game controls still held under the dialog. */
                for (unsigned k = 0; k < COUNT(controls); ++k)
                    if (k != j && ((k < j ? pressed : buttons_down) & (1U << k)))
                        push_key(controls[k].key, false);
            }
            confirming = key == EXIT;
            full_refresh = wait_for_release = true;
            buttons_down = 0;
            return;
        }
    }
    buttons_down = pressed;
}

static void close_devices(void)
{
    kindle_touch_close();
    kindle_fb_close();
}

void DG_Init(void)
{
    if (!DG_ScreenBuffer) {
        fprintf(stderr, "Could not allocate the Doom screen\n");
        exit(1);
    }
}

void DG_DrawFrame(void)
{
    uint32_t now = DG_GetTicksMs();
    if (!full_refresh && (int32_t)(now - next_frame) < 0)
        return;
    next_frame = now + FRAME_INTERVAL_MS;

    memset(screen, 255, sizeof(screen));
    for (int y = 0; y < VIEW_HEIGHT; ++y) {
        const uint32_t *source = DG_ScreenBuffer + (y * DOOMGENERIC_RESY / VIEW_HEIGHT) * DOOMGENERIC_RESX;
        uint8_t *target = screen + (y + VIEW_TOP) * PANEL_WIDTH;
        for (int x = 0; x < PANEL_WIDTH; ++x) {
            uint32_t rgb = source[x * DOOMGENERIC_RESX / PANEL_WIDTH];
            target[x] = (((rgb >> 16) & 255) * 2 + ((rgb >> 8) & 255) * 5 + (rgb & 255)) / 8;
        }
    }
    if (confirming) {
        fill(42, 302, 516, 248, 0);
        fill(46, 306, 508, 240, 255);
        label(PANEL_WIDTH / 2, 356, "QUIT DOOM", 4, 0);
        for (unsigned j = 0; j < COUNT(dialog); ++j)
            draw_button(&dialog[j], false);
    } else {
        for (unsigned j = 0; j < COUNT(controls); ++j)
            draw_button(&controls[j], (buttons_down & (1U << j)) != 0);
    }
    if (!kindle_fb_draw(screen, full_refresh))
        exit(1);
    full_refresh = false;
}

void DG_SleepMs(uint32_t ms)
{
    struct timespec delay = { ms / 1000, (ms % 1000) * 1000000 };
    nanosleep(&delay, NULL);
}

uint32_t DG_GetTicksMs(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (uint32_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

int DG_GetKey(int *pressed, unsigned char *key)
{
    /* Poll outside Doom's event processing so each tic drains a bounded queue. */
    if (read_key == write_key)
        return 0;
    uint16_t event = key_queue[read_key++ % KEY_QUEUE_SIZE];
    *pressed = event >> 8;
    *key = event & 255;
    return 1;
}

void DG_SetWindowTitle(const char *title)
{
    if (title)
        fprintf(stderr, "%s\n", title);
}

static bool is_iwad(const char *path)
{
    char magic[4];
    FILE *wad = path ? fopen(path, "rb") : NULL;
    if (!wad)
        return false;
    bool valid = fread(magic, 1, sizeof(magic), wad) == sizeof(magic) &&
                 memcmp(magic, "IWAD", sizeof(magic)) == 0;
    fclose(wad);
    return valid;
}

static char *find_iwad(void)
{
    static char *names[] = { "doom.wad", "doom2.wad", "freedoom1.wad", "freedoom2.wad" };
    static const char *folders[] = { "/mnt/us/doom", "/mnt/us/documents/doom" };
    static char path[128];
    for (unsigned i = 0; i < COUNT(names); ++i) {
        for (unsigned j = 0; j < COUNT(folders); ++j) {
            snprintf(path, sizeof(path), "%s/%s", folders[j], names[i]);
            if (is_iwad(path))
                return path;
        }
    }
    return NULL;
}

static int missing_iwad(void)
{
    fprintf(stderr, "No readable IWAD. Copy doom.wad, doom2.wad or a Freedoom IWAD to /mnt/us/documents/doom.\n");
    memset(screen, 255, sizeof(screen));
    label(PANEL_WIDTH / 2, 300, "NO WAD FOUND", 5, 0);
    label(PANEL_WIDTH / 2, 378, "ADD DOOM OR FREEDOOM", 3, 0);
    label(PANEL_WIDTH / 2, 424, "SEE THE DOOM APP", 3, 0);
    label(PANEL_WIDTH / 2, 520, "TAP TO RETURN", 3, 0);
    if (kindle_fb_draw(screen, true)) {
        uint32_t started = DG_GetTicksMs();
        while (!dismiss && !stop_signal && DG_GetTicksMs() - started < 12000) {
            if (!kindle_touch_poll(handle_touch))
                break;
            DG_SleepMs(30);
        }
    }
    return 2;
}

static void request_stop(int sig)
{
    stop_signal = sig;
}

int main(int argc, char **argv)
{
    if (argc == 2 && strcmp(argv[1], "--version") == 0) {
        puts("kindle-doom 1.0");
        return 0;
    }
    atexit(close_devices);
    if (!kindle_fb_open())
        return 1;
    if (argc == 2 && strcmp(argv[1], "--clear-screen") == 0)
        return kindle_fb_clear() ? 0 : 1;
    if (!kindle_touch_open())
        return 1;

    struct sigaction action = { .sa_handler = request_stop };
    sigemptyset(&action.sa_mask);
    sigaction(SIGTERM, &action, NULL);
    sigaction(SIGINT, &action, NULL);
    sigaction(SIGHUP, &action, NULL);
    signal(SIGPIPE, SIG_IGN);

    int wad_arg = 0;
    for (int i = 1; i < argc; ++i)
        if (strcmp(argv[i], "-iwad") == 0)
            wad_arg = i;
    char *wad = wad_arg ? (wad_arg + 1 < argc ? argv[wad_arg + 1] : NULL) : find_iwad();
    if (!is_iwad(wad))
        return missing_iwad();

    char **args = calloc(argc + 3, sizeof(*args));
    if (!args)
        return 1;
    memcpy(args, argv, argc * sizeof(*args));
    if (!wad_arg) {
        args[argc++] = "-iwad";
        args[argc++] = wad;
    }
    doomgeneric_Create(argc, args);
    ready = true;
    while (!dismiss && !stop_signal) {
        if (!kindle_touch_poll(handle_touch))
            return 1;
        if (!dismiss)
            doomgeneric_Tick();
    }
    if (stop_signal)
        return 128 + stop_signal;
    I_Quit();
    return 0;
}
