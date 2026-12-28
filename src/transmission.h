#ifndef DUNE_TRANSMISSION_H
#define DUNE_TRANSMISSION_H
void transmission_reset(void);
int transmission_busy(void);
int transmission_cancel(void);
int transmission_disconnect(int event);
unsigned transmission_voice(void);
unsigned transmission_effect(void);
int transmission_tick(unsigned ticks,int speaking);
#endif
