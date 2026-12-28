#ifndef DUNE_GAME_H
#define DUNE_GAME_H
#include "hnm.h"

extern unsigned char page[320 * 200];
extern unsigned int palette[256];
extern Movie movie;

unsigned char *select_back_buffer(unsigned char *back);
unsigned char *select_front_buffer(void);
void clear_buffer(unsigned char *target);
void publish_palette(unsigned *displayed,const unsigned *source,
                     const unsigned char *back,const unsigned char *front);
void copy_full_page_to_front(const unsigned char *back);
void copy_full_page_to_back(unsigned char *back);
int scene_open(int index);
int scene_open_view(int index,int starting);
int credits_due(unsigned long long elapsed);
void scene_close(void);
int playing(void);
int scene_index(void);
const char *scene_name(void);
/* Port: scene numbers. 0 is the opening, before the game starts. */
enum { PALACE=11 };
#endif
