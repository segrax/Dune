/* state.c for initcall_probe.c, with 1E594's DOS callees recorded. */
#include "initcall.h"

#define init_hnm_descriptors rec_init_hnm_descriptors
#define select_back_buffer rec_select_back_buffer
#define clear_buffer rec_clear_buffer
#define portrait_save_backdrop rec_portrait_save_backdrop
#define init_sound_drivers rec_init_sound_drivers
#define set_pointer_input rec_set_pointer_input
#include "../src/state.c"

void rec_init_hnm_descriptors(void) { record('H',0,NULL); }
unsigned char *rec_select_back_buffer(unsigned char *back) { record('b',0,NULL); return back; }
void rec_clear_buffer(unsigned char *target) { (void)target; record('c',0,NULL); }
const uint8_t *rec_portrait_save_backdrop(const uint8_t *from) { record('d',0,NULL); return from; }
void rec_init_sound_drivers(const SoundPlatform *platform) { (void)platform; record('N',0,NULL); }
void rec_set_pointer_input(int x,int y,uint8_t buttons)
{
    unsigned w[2]={(unsigned)x,(unsigned)y};
    (void)buttons;
    record('P',2,w);
}
