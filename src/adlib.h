#ifndef DUNE_ADLIB_H
#define DUNE_ADLIB_H

#include <stddef.h>
#include <stdint.h>

/* The caller owns the unpacked song until the driver stops. */
/* once: 1 plays a single pass, 0 loops (DNADP 02B2's AL). */
int adlib_start(const uint8_t *data, size_t size,
                void (*write)(unsigned reg, unsigned value), uint8_t once);
void adlib_finish(void);
int adlib_tick(void);
void adlib_position(unsigned *bar,unsigned *left);
void adlib_stop(void);

#endif
