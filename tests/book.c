#include "archive.h"
#include "dialogue.h"
#include "game.h"
#include "init.h"
#include "state.h"
#include "sprite.h"
#include "text.h"
#include "visions.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static int asset(const char *name)
{
    size_t n;
    uint8_t *data=archive_load(name,&n);
    if (!data) return 0;
    uint16_t len=(uint16_t)n;
    int ok=n==len && fwrite(&len,sizeof len,1,stdout)==1 && fwrite(data,n,1,stdout)==1;
    free(data);
    return ok;
}

int main(int argc,char **argv)
{
    int trace=argc==2 && !strcmp(argv[1],"--trace");
    if (!archive_open("data/DUNE.DAT") || !game_init(42) ||
        !state_init() || !text_init()) return 1;
    dialogue_bootstrap();
    if (!visions_append_movies() || !vga_initial_palette(palette)) return 1;
    /* Add every eligible history entry outside the twelve replay keys. */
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
    int pages=(world.history_end-0xaa)/2;
    if (pages!=26) return 1;
    if (trace) {
#ifdef _WIN32
        if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
        if (!asset("DNVGA.HSQ") || !asset("DNCHAR.BIN") || !asset("DNCHAR2.BIN") ||
            !asset("ICONES.HSQ") || !asset("BOOK.HSQ") ||
            !fwrite(&world,sizeof world,1,stdout) ||
            !fwrite(script_data,sizeof script_data,1,stdout) ||
            !fwrite(story_history,sizeof story_history,1,stdout)) return 1;
    }
    for (unsigned lang=1;lang<=7;++lang) {
        world.history_cursor=0xaa; /* 11BF: the cover turns to the first page. */
        if (!text_language(lang-1) || visions_begin()!=1) return 1;
        if (trace) {
            char name[32];
            sprintf(name,"COMMAND%u.HSQ",lang);
            if (!asset(name)) return 1;
            for (int bank=1;bank<=2;++bank) {
                sprintf(name,"PHRASE%u%d.HSQ",lang,bank);
                if (!asset(name)) return 1;
            }
        }
        for (int i=0;i<pages;++i) {
            if (next_book_page()!=1 || visions_clip()!=(i<12 ? 25+i : 0) ||
                world.history_cursor!=0xaa+2*i || page[0]!=83 || page[320*152-1]!=83) return 1;
            if (trace) {
                if (!fwrite(page,320*152,1,stdout)) return 1;
                for (int slot=0;slot<256;++slot)
                    for (int shift=18;shift>=2;shift-=8)
                        if (putchar((palette[slot]>>shift)&63)==EOF) return 1;
            }
        }
        visions_close();
    }
    game_shutdown();
    text_close();
    archive_close();
    return 0;
}
