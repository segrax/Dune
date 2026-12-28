#ifndef DUNE_ROOM_H
#define DUNE_ROOM_H

/* Draw an empty SAL background without resetting the live room hit targets. */
enum { ROOM_BACKDROP = -3 };

/* Zero-based PALACE.SAL room, 320x152 playfield on a 320x200 page.
   Actor -2 places the current cast, -1 suppresses it. */
void room_place_actors(int actor, int slots, unsigned char *cast);
const unsigned char *room_polygon(unsigned char *screen,int command,
                                  const unsigned char *p,const unsigned char *end);
int room_pick(int x,int y);
void room_clear_hits(void);
int room_park_aircraft(unsigned char *screen, unsigned *palette, int type, int count);
int room_launch_aircraft(unsigned char *screen, unsigned *palette, int type, int parked, unsigned frame);
int room_land_aircraft(unsigned char *screen, unsigned *palette, int type, int parked, unsigned frame);
int room_draw(int index, int actor, unsigned char *screen, unsigned int *palette);
int room_draw_sal(const char *layout, const char *sheet, int index, int actor,
                  unsigned char *screen, unsigned *palette);
int room_desert_sky(void);
void room_fade_sky(unsigned *colors,const unsigned *target,int desert,int include_tail,unsigned remaining);
int room_sky(unsigned *palette, int bank, int desert);

#endif
