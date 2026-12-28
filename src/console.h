#ifndef DUNE_CONSOLE_H
#define DUNE_CONSOLE_H

#include <stdint.h>

enum {
    CONSOLE_SIGNAL_FRAMES = 20,
    CONSOLE_CONNECT_FRAMES = 13,
    CONSOLE_DISCONNECT_FRAMES = 5,
    CONSOLE_FRAME_TICKS = 9
};

/* Pass the visible page for the console and animation, the transition's
   destination page for the sender. Frame numbers start at zero. */
int console_draw(uint8_t *page, unsigned *palette);
int console_indicator(uint8_t *page, unsigned *palette, unsigned index);
int console_signal(uint8_t *page, unsigned *palette, unsigned frame);
int console_connect(uint8_t *page, unsigned *palette, unsigned frame);
int console_disconnect(uint8_t *page, unsigned *palette, unsigned frame);
int console_sender(uint8_t *page, unsigned *palette, unsigned actor);

#endif
