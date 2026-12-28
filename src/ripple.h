#ifndef DUNE_RIPPLE_H
#define DUNE_RIPPLE_H

#include <stdint.h>

enum { RIPPLE_CHANGED=1, RIPPLE_SOUND=2 };
int ripple_start(uint8_t *page);
void ripple_stop(void);
unsigned ripple_events(void);

#endif
