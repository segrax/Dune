#include "console.h"
#include "archive.h"
#include "init.h"
#include "sprite.h"
#include "world.h"

#include <stdlib.h>

typedef struct {
    uint8_t *sheet, *page;
    size_t size;
    unsigned *palette;
} Console;

static int select_console(Console *c, uint8_t *page, unsigned *palette)
{
    c->page = page;
    c->palette = palette;
    c->sheet = archive_load("COMM.HSQ", &c->size);
    return c->sheet != NULL;
}

static int draw(const Console *c, unsigned sprite, int x, int y)
{
    return sprite_draw_ex(c->sheet, c->size, sprite & 0x1ff, c->page, c->palette,
                          x, y, sprite & 0x6000, 0);
}

static int panels(const Console *c, unsigned first)
{
    for (unsigned i = first; i < 3; ++i) {
        const SpritePlacement *p = &ui.console_panels[i];
        if (!draw(c, p->sprite, p->x, p->y))
            return 0;
    }
    return 1;
}

/* 1275F */
static int indicator(const Console *c, unsigned index)
{
    return draw(c, 11 + (index & 7), 100, 86);
}

int console_indicator(uint8_t *page, unsigned *palette, unsigned index)
{
    Console c;
    if (!select_console(&c, page, palette)) return 0;
    int ok = indicator(&c, index);
    free(c.sheet);
    return ok;
}

/* 1274E. Both lamps retain the phase left in the list by 127C9. */
int console_draw(uint8_t *page, unsigned *palette)
{
    Console c;
    if (!select_console(&c, page, palette)) return 0;
    int ok = panels(&c, 0) && indicator(&c, 1);
    free(c.sheet);
    return ok;
}

/* 127C9. Each strip must differ from the one immediately above it.
   Only the low byte of each lamp entry changes, preserving the mirror. */
static int signal_frame(const Console *c, unsigned frame)
{
    /* DNVGA leaves its nibble mask in DL after the indicator or right lamp. */
    unsigned previous = 15;
    for (int y = 103; y <= 112; y += 3) {
        unsigned strip;
        do {
            strip = random_masked(15);
        } while (strip == previous);
        previous = strip;
        if (!draw(c, 23 + strip, 163, y))
            return 0;
    }
    for (int i = 1; i <= 2; ++i) {
        SpritePlacement *p = &ui.console_panels[i];
        p->sprite = (uint16_t)((p->sprite & 0xff00) | (19 + (frame & 3)));
    }
    return panels(c, 1);
}

int console_signal(uint8_t *page, unsigned *palette, unsigned frame)
{
    Console c;
    if (!select_console(&c, page, palette)) return 0;
    int ok = signal_frame(&c, frame);
    free(c.sheet);
    return ok;
}

/* 127B6. The connection sweeps the indicator back and forth. */
static int connection_frame(uint8_t *page, unsigned *palette, unsigned frame)
{
    Console c;
    if (!select_console(&c, page, palette)) return 0;
    unsigned phase = frame & 7;
    if (phase > 4) phase = 8 - phase;
    int ok = indicator(&c, phase + 2) && signal_frame(&c, frame);
    free(c.sheet);
    return ok;
}

/* 12795 */
int console_connect(uint8_t *page, unsigned *palette, unsigned frame)
{
    return frame < CONSOLE_CONNECT_FRAMES && connection_frame(page, palette, frame);
}

/* 12773. The caller redraws the idle console after the final hold. */
int console_disconnect(uint8_t *page, unsigned *palette, unsigned frame)
{
    return frame < CONSOLE_DISCONNECT_FRAMES &&
           connection_frame(page, palette, CONSOLE_DISCONNECT_FRAMES - 1 - frame);
}

/* 128B5. Sender portraits are sprites 39 through 41 in COMM. */
int console_sender(uint8_t *page, unsigned *palette, unsigned actor)
{
    Console c;
    if (actor < 9 || actor > 11 || !select_console(&c, page, palette))
        return 0;
    ActorAnchor *anchor = &session.anchors[actor];
    anchor->x = console_senders[actor - 9].x;
    anchor->y = console_senders[actor - 9].y;
    int ok = draw(&c, 30 + actor, anchor->x, anchor->y);
    free(c.sheet);
    return ok;
}
