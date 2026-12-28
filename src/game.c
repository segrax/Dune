#include "game.h"
#include "archive.h"
#include "state.h"
#include "play.h"
#include "hud.h"
#include "intro.h"
#include "music.h"
#include "sprite.h"
#include "transition.h"
#include <stdlib.h>
#include <string.h>

unsigned char page[320 * 200];
unsigned int palette[256];
Movie movie;

/* 1C07C. DBDA = DBD6. Port: the caller holds its back page and draws
   to the target returned. */
unsigned char *select_back_buffer(unsigned char *back)
{
    return back;
}

/* 1C08E. DBDA = DBD8, the indexed front page. */
unsigned char *select_front_buffer(void)
{
    return page;
}

/* 1C0AD. DNVGA 19F7h clears 7D00h words of the DBDA target. */
void clear_buffer(unsigned char *target)
{
    memset(target,0,sizeof page);
}

/* 1C0F4. Skip when back and front alias, else DNVGA 3935h writes the
   DAC entries changed since the last publication. */
void publish_palette(unsigned *displayed,const unsigned *source,
                     const unsigned char *back,const unsigned char *front)
{
    if (back==front) return;
    for (unsigned i=0;i<256;++i)
        if (displayed[i]!=source[i]) displayed[i]=source[i];
}

/* 1C49A and 1C4CD. Transfer all 200 rows, including the panel. These
   are indexed pages. The window converts to display colours later. */
void copy_full_page_to_back(unsigned char *back)
{
    if (back!=page) memcpy(back,page,sizeof page);
}

void copy_full_page_to_front(const unsigned char *back)
{
    if (back!=page) memcpy(page,back,sizeof page);
}

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))
static int scene;

int playing(void)
{
    return scene==PALACE;
}

static const char *const stills[] = {
    "PALAIS.HSQ","INT02.HSQ","INT04.HSQ","INT05.HSQ","INT06.HSQ",
    "INT07.HSQ","INT08.HSQ","INT09.HSQ","INT10.HSQ","INT11.HSQ",
    "INT13.HSQ","INT14.HSQ","INT15.HSQ"
};

/* 109F5 runs 10A16 for the Book's credits film (14h). Use the
   descriptor clock directly, without converting seven ticks to a
   truncated count of PCM samples. */
int credits_due(unsigned long long elapsed)
{
    if (!movie.data || !movie.shown || movie_finished(&movie)) return 0;
    unsigned period=movie_ticks(20)*5;
    return elapsed>=(unsigned long long)movie.shown*period;
}

void scene_close(void)
{
    movie_close(&movie);
}

int scene_index(void) { return scene; }

const char *scene_name(void)
{
    if (scene < PALACE + 1)
        return "Arrakis";
    return stills[scene - PALACE - 1];
}

int scene_open(int index)
{
    return scene_open_view(index,0);
}

/* Port: distinguish 1002C from the general location redraw. */
int scene_open_view(int index,int starting)
{
    int total = 1 + COUNT(stills);
    int previous = scene;
    scene_close();
    clear_buffer(page);
    scene = PALACE + ((index - PALACE) % total + total) % total;
    /* DOS keeps one DAC for the whole game and never clears it. The
       session starts from the DNVGA table and play keeps it from then on. */
    if (scene != PALACE)
        memset(palette,0,sizeof palette);
    else if (previous != PALACE && !vga_initial_palette(palette))
        return 0;
    if (scene < PALACE + 1) {
        if (!starting) return play_room();
        play_new();
        return initial_game_view();
    }

    size_t size;
    unsigned char *data = archive_load(scene_name(), &size);
    int ok = sprite_draw(data,size,0,page,palette,0,0);
    free(data);
    return ok;
}

