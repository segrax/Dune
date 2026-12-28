#ifndef DUNE_TRAVEL_H
#define DUNE_TRAVEL_H
#include "dialogue.h"
int travel_available(void);
int travel_nearest(void);
int travel_nearest_to(int longitude,int row);
int travel_redirect(int site,int bearing);
void head_for_site(uint16_t offset);
int travel_begin(int id);
int travel_ride(int id);
int get_world_position(int *x,int *y);
int travel_ride_course(int id,int course);
int travel_explore(int bearing);
/* A departure remark precedes the launch or worm animation. */
int travel_take_departure(DialogueLine *line);
int travel_launch_step(void);
int travel_step(DialogueLine *reaction);
int travel_skip_step(DialogueLine *reaction);
/* 14E8E. Terrain and the last forward landmark, sampled once per step. */
typedef struct {
    int16_t offset;
    uint16_t sprite;
    uint8_t cooldown, terrain;
} TravelAhead;
TravelAhead travel_ahead(void);
int travel_destination(void);
void travel_vector(int bearing,int *x,int *y);
int travel_bearing(int x, int y, int tx, int ty);
int travel_vector_bearing(int dx,int dy);
int travel_walk(int direction, DialogueLine *reaction);
/* Consume a pending step, returning the sun hold in 200 Hz ticks. */
unsigned travel_exhaustion(void);
int travel_rescue_due(void);
int travel_rescue(DialogueLine *reaction);
void travel_harvesters(void);
int travel_background(uint8_t *screen,unsigned *palette);
#endif
