/* Emit native Book film plays for tools/check_bookclip.py.

   The probe includes visions.c with the hnm.c film calls replaced: the
   film opens, its first frame draws a fixed pattern into the film
   viewport and the next update ends it. Everything around the film is
   the real code: 1B1EE play_book_clip's 1C108 dissolves and the 1B23F
   page redraw. Each case opens the Book, turns to one of the film
   pages visions_append_movies adds and writes the page, palette, DS,
   RNG, 1E3CC's D826 seed, CS:00AA history, DIALOGUE and the make code
   (none, Esc or Enter) that arrives during the film's update, then the
   front page and palette at every 15 ms pass of both dissolves (marker
   2), 0, and the page, palette, DS, RNG, seed, the panel backdrop and
   the clip the film opened after. */
#include "../src/hnm.h"
int probe_movie_open_id(Movie *m, unsigned id, unsigned int *colors);
int probe_movie_next(Movie *m, unsigned char *screen, unsigned int *colors);
void probe_movie_close(Movie *m);
int probe_movie_finished(const Movie *m);
#define movie_open_id probe_movie_open_id
#define movie_next probe_movie_next
#define movie_close probe_movie_close
#define movie_finished probe_movie_finished
#include "../src/visions.c"
#undef movie_open_id
#undef movie_next
#undef movie_close
#undef movie_finished
#include "dos_image.h"
#include "game.h"
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static uint8_t ds[0x3cbc];
static unsigned shown, opened, skip_key;

/* The film's first frame, as check_bookclip.py's 1CA1B draws it. */
int probe_movie_open_id(Movie *m, unsigned id, unsigned int *colors)
{
    (void)colors;
    memset(m,0,sizeof *m);
    shown=0;
    opened=id;
    return 1;
}

int probe_movie_next(Movie *m, unsigned char *screen, unsigned int *colors)
{
    (void)m; (void)colors;
    if (shown++) {
        /* The key the harness stores in CEE8 during 1CA60. */
        if (skip_key) runtime.scan_code=(uint8_t)skip_key;
        return 0;
    }
    for (unsigned y=20;y<115;++y)
        for (unsigned x=80;x<240;++x)
            screen[y*320+x]=(uint8_t)(x*7+y*3);
    return 1;
}

void probe_movie_close(Movie *m)
{
    (void)m;
}

int probe_movie_finished(const Movie *m)
{
    (void)m;
    return 1;
}

static void put_word(unsigned value)
{
    putchar(value&255);
    putchar(value>>8&255);
}

static int resource(const char *name)
{
    size_t size;
    uint8_t *bytes=archive_load(name,&size);
    if (!bytes) return 0;
    put_word((unsigned)(size&0xffff));
    put_word((unsigned)(size>>16));
    fwrite(bytes,1,size,stdout);
    free(bytes);
    return !ferror(stdout);
}

static void put_palette(const unsigned *colors)
{
    for (int i=0;i<256;++i)
        for (int shift=18;shift>=2;shift-=8)
            putchar((colors[i]>>shift)&63);
}

static void put_state(void)
{
    fwrite(page,1,sizeof page,stdout);
    put_palette(palette);
    dos_data_segment(ds,&world,&ui);
    fwrite(ds,1,sizeof ds,stdout);
    put_word(random_masked_state());
}

/* wait_irq: DNVGA 2572 waits once per 15 ms pass of 34h. */
static void tick(void)
{
    const unsigned *colors=NULL;
    const uint8_t *frame=book_frame(&colors);
    if (frame && turn.elapsed%15==0) {
        putchar(2);
        fwrite(frame,1,64000,stdout);
        put_palette(colors);
    }
    ++runtime.ticks;
}

static int clip_case(unsigned film,unsigned seed)
{
    world.panel_frame=0;
    world.ticks=(uint16_t)(seed*97);
    if (visions_begin()!=1) return 0;
    world.history_cursor=(uint16_t)(world.history_end-20+2*film);
    if (visions_redraw()!=1 || !ui.book_clip_item.flags || clip<25) return 0;
    hud_save_panel_background(page);
    for (unsigned i=0;i<seed;++i) random_word();
    put_state();
    put_word(random_word_state());
    fwrite(story_history,1,sizeof story_history,stdout);
    fwrite(script_data,1,sizeof script_data,stdout);
    static const uint8_t keys[]={0,1,0x1c};
    skip_key=keys[film%3];
    putchar((int)skip_key);
    if (play_book_clip()!=1) return 0;
    putchar(0);
    put_state();
    put_word(random_word_state());
    PanelBackdrop under=hud_panel_background();
    fwrite(under.pixels,1,sizeof under.pixels,stdout);
    put_word(opened);
    visions_close();
    return !ferror(stdout);
}

int main(void)
{
    static const PlayWaits hooks={tick};
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init() ||
        !text_init()) return 1;
    static const char *const files[]={"DNVGA.HSQ","ICONES.HSQ","DNCHAR.BIN",
                                      "DNCHAR2.BIN","COMMAND1.HSQ","BOOK.HSQ",
                                      "PERS.HSQ","POR.HSQ","PHRASE11.HSQ",
                                      "PHRASE12.HSQ"};
    for (size_t i=0;i<sizeof files/sizeof *files;++i)
        if (!resource(files[i])) return 1;
    play_set_waits(&hooks);
    world.type=0x20;
    world.room=3;
    if (!visions_append_movies()) return 1;
    for (unsigned film=0;film<10;++film)
        if (!clip_case(film,film*3+1)) return 1;
    putchar(255);
    text_close();
    game_shutdown();
    archive_close();
    return ferror(stdout);
}
