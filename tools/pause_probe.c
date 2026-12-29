/* Emit the native pause notice over a patterned page in each language. */
#include "archive.h"
#include "hud.h"
#include "init.h"
#include "state.h"
#include "text.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static void put_word(unsigned value)
{
    putchar(value&255);
    putchar(value>>8);
}

static int resource(const char *name)
{
    size_t size;
    uint8_t *bytes=archive_load(name,&size);
    if (!bytes || size>65535) {
        free(bytes);
        return 0;
    }
    put_word((unsigned)size);
    fwrite(bytes,1,size,stdout);
    free(bytes);
    return !ferror(stdout);
}

int main(void)
{
    static uint8_t page[64000];
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) ||
        !state_init() || !resource("DNVGA.HSQ") ||
        !resource("DNCHAR.BIN") || !resource("DNCHAR2.BIN")) return 1;
    for (unsigned language=0; language<7; ++language) {
        char name[16];
        sprintf(name,"COMMAND%u.HSQ",language+1);
        if (!text_language(language) || !resource(name)) return 1;
        /* Every pixel the notice leaves alone stays distinguishable. */
        for (unsigned i=0; i<sizeof page; ++i) page[i]=(uint8_t)(i*7+i/320);
        draw_pause_notice(page);
        fwrite(page,1,sizeof page,stdout);
    }
    text_close();
    game_shutdown();
    archive_close();
    return ferror(stdout);
}
