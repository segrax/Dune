/* Emit native Book history searches for check_visions.py.

   The probe includes visions.c for its static helpers. Usage:
   visions_probe SEED PAGES. Random histories of up to 70 pages run
   seek_book_page, find_book_entry, update_book_topics and lookup; the
   last history has PAGES pages and visions_append_movies runs twice.
   Every input precedes its result in the binary trace. */
#include "../src/visions.c"
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static uint32_t seed;

static unsigned next(unsigned n)
{
    seed=seed*1103515245u+12345u;
    return (seed>>16)%n;
}

static void put16(unsigned value)
{
    putchar(value&255);
    putchar(value>>8&255);
}

/* A history of n pages with keys inside DIALOGUE. */
static void fill_history(int n)
{
    unsigned phrases=(unsigned)(dialogue.size-6)/4;
    if (phrases>(0x11f4-2)/4) phrases=(0x11f4-2)/4;
    memset(story_history,0,sizeof story_history);
    for (int i=0;i<n;++i) {
        unsigned key=next(17)<<11 | (1+next(phrases));
        if (next(8)==0) key=word(clip_keys+2*next(12));
        store(story_history+2*i,key);
    }
    world.history_end=(uint16_t)(HISTORY_BASE+2*n);
    fwrite(story_history,1,sizeof story_history,stdout);
    put16(world.history_end);
}

int main(int argc,char **argv)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (argc!=3 || !archive_open("data/DUNE.DAT") || !game_init(42) ||
        !state_init()) return 1;
    dialogue_bootstrap();
    seed=(uint32_t)atoi(argv[1]);
    int last=atoi(argv[2]);
    static const unsigned topics[]={0x001c,0x041c,0x081c,0x0c1c,0x0000,0x0404,0x0808,0x0c0c};
    fwrite(script_data,1,sizeof script_data,stdout);
    for (int trial=0;trial<200;++trial) {
        fill_history((int)next(71));
        for (int q=0;q<24;++q) {
            unsigned bx=topics[next(8)];
            unsigned si=q<8 ? 0xa8 : HISTORY_BASE+2*next(72);
            int cx=(int)next(4);
            int dx=q<8 ? 2 : next(2) ? -2 : next(2) ? 0 : 2;
            put16(bx); put16(si); put16((unsigned)cx); put16((unsigned)dx);
            put16(seek_book_page(bx,si,cx,dx));
        }
        for (int t=0;t<4;++t) put16(find_book_entry(topics[t]));
        for (int i=1;i<=3;++i) {
            ui.book_menu[i].text=(uint16_t)next(0x10000);
            put16(ui.book_menu[i].text);
        }
        update_book_topics();
        for (int i=1;i<=3;++i) put16(ui.book_menu[i].text);
        for (int q=0;q<8;++q) {
            unsigned key=q<4 ? word(clip_keys+2*next(12)) : word(story_history+2*next(81));
            put16(key);
            put16((unsigned)lookup(key));
        }
    }
    fill_history(last);
    putchar(visions_append_movies());
    putchar(visions_append_movies());
    fwrite(story_history,1,sizeof story_history,stdout);
    put16(world.history_end);
    game_shutdown();
    archive_close();
    return ferror(stdout)!=0;
}
