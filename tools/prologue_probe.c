/* Emit the native prologue 1021C for check_prologue_run.py.

   The probe includes intro.c for its scene page. It writes DNVGA.HSQ,
   MAP.HSQ, TABLAT.BIN, GLOBDATA.HSQ, both fonts and COMMAND1.HSQ, then
   every HSQ resource up to 145. intro_prologue then runs with no input:
   each slide waits its full 4,000 ticks. At each 1AB4F narrator cue
   ('V'), after each slide's wait ('W'), when the XPLAIN9 dissolve has finished ('P'), when 138F1 has
   started the sky ('S') and at the last tick of its wait ('E') the
   probe writes the scene page, the front page and the 6-bit palette;
   then the result and the same after 10292 ('F'). */
#include "../src/intro.c"
#include "init.h"
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static unsigned narrated, waited, phase, waiting;
static uint8_t last[2*64000+768];

static void capture(uint8_t *out)
{
    memcpy(out,frame,64000);
    memcpy(out+64000,page,64000);
    out+=2*64000;
    for (unsigned i=0;i<256;++i)
        for (int shift=18;shift>=2;shift-=8) *out++=(uint8_t)((palette[i]>>shift)&63);
}

static void put_state(int tag,const uint8_t *state)
{
    static uint8_t current[sizeof last];
    if (!state) capture(current);
    putchar(tag);
    fwrite(state ? state : current,1,sizeof last,stdout);
}

static void probe_voice(unsigned id)
{
    narrated=id;
    waited=0;
    put_state('V',NULL);
}

/* The state after the last tick of a wait goes out when the next
   transition starts: 'W' after each slide (10251), 'E' after the sky
   (10282). */
static void probe_tick(void)
{
    time_interrupt(1,1);
    if (runtime.menu_transition) {
        if (waiting && phase!=1) {
            put_state(phase==2 ? 'E' : 'W',last);
            if (phase==2) phase=3;
        }
        waiting=0;
        return;
    }
    waiting=1;
    capture(last);
    if (narrated<8 || ++waited<=4001) return;
    if (!phase) {                                         /* 1026F */
        put_state('P',NULL);
        phase=1;
    }
    if (phase==1 && session.sky_delay) {                  /* 1027F */
        put_state('S',NULL);
        phase=2;
    }
}

static int put_resource(unsigned char *data,size_t n)
{
    uint32_t length=(uint32_t)n;
    int ok=data && fwrite(&length,4,1,stdout)==1 && fwrite(data,1,n,stdout)==n;
    free(data);
    return ok;
}

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    static const char *const files[]={"DNVGA.HSQ","MAP.HSQ","TABLAT.BIN","GLOBDATA.HSQ",
                                      "DNCHAR.BIN","DNCHAR2.BIN","COMMAND1.HSQ"};
    size_t n;
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init() || !text_init()) return 1;
    time_reset();
    for (size_t i=0;i<sizeof files/sizeof *files;++i) {
        unsigned char *data=archive_load(files[i],&n);
        if (!put_resource(data,n)) return 1;
    }
    for (unsigned id=0;id<146;++id) {
        const char *name=resource_name(id);
        size_t length=name ? strlen(name) : 0;
        if (length<4 || strcmp(name+length-4,".HSQ")) continue;
        unsigned char *data=archive_load(name,&n);
        if (!data || n>0x40000) { free(data); continue; }
        putchar((int)id);
        if (!put_resource(data,n)) return 1;
    }
    putchar(255);
    static const PlayWaits hooks={probe_tick,probe_voice};
    play_set_waits(&hooks);
    int status=intro_prologue();
    play_set_waits(NULL);
    putchar(status==0);
    put_state('F',NULL);
    text_close();
    game_shutdown();
    archive_close();
    return ferror(stdout)!=0 || narrated!=8 || phase!=3;
}
