#ifndef DUNE_EVENTS_H
#define DUNE_EVENTS_H
int event_defeat(void);
int event_restore(void);
int event_restore_slot(unsigned slot);
int event_repeat(void);
int event_worm(void);
int event_sun(unsigned ticks);
/* 1C8FB is playing an HNM (the defeat, restore or worm-ride clip), for
   the window's per-tick hook. 13723's sun and 10E77's rescue
   (rescue.c event_sun) are loops of their own over the base state, for
   the window's paint and music cues; event_stop and rescue_stop leave
   them. */
int event_clip_running(void);
void event_stop(void);
int rescue_sun_running(void);
int rescue_running(void);
void rescue_stop(void);
#endif
