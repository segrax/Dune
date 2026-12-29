/* Emit native Book turns for check_bookflow.py.

   The probe includes visions.c for its statics. The Book history holds
   every eligible DIALOGUE entry, as tests/book.c, plus the film keys.
   Chains of random actions (a topic row 1AF58..1AF70, the next arrow
   1AFB5 or the previous arrow 1AFC7) run from random C6, 11BF, 2406,
   2034 row and 479E states, every eighth action from a fresh one. Per
   action the trace holds the state before and after, the credits film,
   and the events: 'S' at stop_digital_audio (1AC14) with the ticks the
   arrow waited since the last event and bit 15 for a backwards arrow,
   'E' at play_effect (1AB15) and 'F' once the fold has waited. */
#define wait_irq probe_wait_irq
#include "../src/visions.c"
#undef wait_irq
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

void wait_irq(void);

enum { ACTIONS=320 };

static uint32_t seed;
static unsigned ticks, fold_ticks, count;
static uint8_t events[64][3];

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

static void event(int type,unsigned value)
{
    if (count<64) {
        events[count][0]=(uint8_t)type;
        events[count][1]=(uint8_t)value;
        events[count][2]=(uint8_t)(value>>8);
    }
    ++count;
}

static void flush_fold(void)
{
    if (fold_ticks) event('F',0);
    ticks-=fold_ticks;
    fold_ticks=0;
}

/* The fold's single IRQ waits; wait_ticks reaches the real one. */
void probe_wait_irq(void)
{
    ++fold_ticks;
    wait_irq();
}

static void probe_tick(void)
{
    ++runtime.ticks;
    ++ticks;
}

static void probe_stop(void)
{
    flush_fold();
    event('S',ticks|(turn.reverse ? 0x8000u : 0));
    ticks=0;
}

static void probe_effect(unsigned id)
{
    flush_fold();
    event('E',id);
    ticks=0;
}

static void state(void)
{
    putchar(world.book_enabled);
    put16(world.history_cursor);
    put16(ui.book_page);
    for (int row=0;row<4;++row) put16(ui.book_menu[row].text);
    put16(session.phrase_shown);
    putchar(running && clip==20);
}

int main(int argc,char **argv)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (argc!=2 || !archive_open("data/DUNE.DAT") || !game_init(42) ||
        !state_init() || !text_init()) return 1;
    dialogue_bootstrap();
    seed=(uint32_t)atoi(argv[1]);
    for (unsigned group=0;group<dialogue.count;++group) {
        const uint8_t *p=dialogue.bytes+2*group;
        unsigned start=p[0]+256*p[1];
        unsigned end=group+1<dialogue.count ? p[2]+256*p[3] : (unsigned)dialogue.size;
        for (unsigned at=start;at+4<=end;at+=4) {
            unsigned key=((group/8)<<11)|((at-2)>>2);
            int i=0;
            while (i<24 && key!=clip_keys[i]+256u*clip_keys[i+1]) i+=2;
            if (i==24) visions_record(group/8,at);
        }
    }
    if (!visions_append_movies() || visions_begin()!=1) return 1;
    fwrite(script_data,1,sizeof script_data,stdout);
    fwrite(story_history,1,sizeof story_history,stdout);
    put16(world.history_end);
    static const PlayWaits hooks={.tick=probe_tick,.effect=probe_effect,.stop_voice=probe_stop};
    play_set_waits(&hooks);
    static const unsigned topics[]={0x0000,0x041c,0x081c,0x0c1c};
    unsigned pages=(world.history_end-HISTORY_BASE)/2;
    int ok=1;
    for (int action=0;action<ACTIONS && ok;++action) {
        if (action%8==0) {
            stop_credits_timer();
            /* 11BF is a page of 2406's topic, as 1AFF3 leaves it: the
               cover's 1AF76 seeks from it with DX 0. Port: from any other
               cover 1B016 starts the credits with C6 bit 1 still set, and
               a topic row (1AF77) then leaves the 0A16 timer running
               behind the page while the native film closes. */
            world.book_enabled=next(2) ? 3 : 1;
            do {
                world.history_cursor=(uint16_t)(HISTORY_BASE+2*next(pages));
                ui.book_page=(uint16_t)topics[next(4)];
            } while (!seek_book_page(ui.book_page,world.history_cursor,1,0));
            for (int row=0;row<4;++row)
                ui.book_menu[row].text=(uint16_t)(next(0x10000)&~MENU_DISABLED);
            session.phrase_shown=(uint16_t)next(3);
        }
        /* Mostly onwards, so that the chains reach the credits. */
        unsigned kind=next(world.book_enabled&4 ? 6 : 12);
        kind=kind<4 ? kind : kind==4 ? 5 : 4;
        putchar((int)kind);
        state();
        ticks=fold_ticks=count=0;
        int result=kind<4 ? select_book_topic((int)kind) :
                   kind==4 ? next_book_page() : previous_book_page();
        flush_fold();
        event('Z',ticks);
        ok=result>=0 && count<=64;
        state();
        putchar((int)count);
        fwrite(events,3,count,stdout);
    }
    play_set_waits(NULL);
    visions_close();
    game_shutdown();
    archive_close();
    return !ok || ferror(stdout)!=0;
}
