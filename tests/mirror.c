#include "mirror.h"
#include "portrait.h"
#include "archive.h"
#include "init.h"
#include "sprite.h"
#include "state.h"
#include "text.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <io.h>
#include <fcntl.h>
#endif

static uint8_t initial[64000], page[64000];
static unsigned palette[256];

static void appearance(unsigned pose,int companion)
{
    world.ticks=(uint16_t)((pose/2)*64);
    world.desert_exposure=(uint8_t)((pose&1)*16);
    world.followers=companion ? 128 : 0;
}

/* Binary reference stream for tools/check_mirror.py. */
static int trace(int scene)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 0;
#endif
    const char *files[]={"DNVGA.HSQ","MIRROR.HSQ","PAUL.HSQ","CHAN.HSQ","POR.HSQ"};
    for (size_t i=0;i<sizeof files/sizeof *files;++i) {
        size_t size;
        uint8_t *sheet=archive_load(files[i],&size);
        if (!sheet) return 0;
        uint32_t n=(uint32_t)size;
        fwrite(&n,4,1,stdout);
        fwrite(sheet,1,size,stdout);
        free(sheet);
    }
    for (int companion=scene;companion<2;++companion) {
        for (unsigned pose=0;pose<18;++pose) {
            appearance(pose,companion);
            memset(palette,0,sizeof palette);
            if (scene) {
                memset(page,37,sizeof page);
                world.stage=200;
                if (!portrait_pair_begin(page,palette)) return 0;
            }
            for (unsigned tick=0;tick<=96;++tick) {
                if (scene) {
                    if (!portrait_pair_step(page,palette,tick*80)) return 0;
                } else if (!mirror_draw(page,palette,tick*80)) return 0;
                uint16_t seed=random_masked_state();
                fwrite(&seed,2,1,stdout);
                fwrite(page,1,320*(scene ? 152 : 137),stdout);
                for (int i=0;i<256;++i)
                    for (int shift=18;shift>=2;shift-=8)
                        putchar((palette[i]>>shift)&63);
            }
            mirror_close();
        }
    }
    return !ferror(stdout);
}

int main(int argc,char **argv)
{
    if (!archive_open("data/DUNE.DAT") || !game_init(42) ||
        !state_init() || !text_init())
        return 1;
    if (argc==2 && (!strcmp(argv[1],"--trace") || !strcmp(argv[1],"--pair"))) {
        int ok=trace(!strcmp(argv[1],"--pair"));
        mirror_close();
        text_close();
        game_shutdown();
        archive_close();
        return !ok;
    }
    size_t size;
    uint8_t *room=archive_load("POR.HSQ",&size);
    unsigned palace[256]={0};
    int ok=room && sprite_draw(room,size,0,page,palace,0,0);
    free(room);
    palette[200]=0x123456; /* outside all four loaded palette ranges */
    ok=ok && mirror_draw(initial,palette,0);
    int changes = 0;
    for (unsigned i = 0; i <= 96; ++i) {
        if (!mirror_draw(page,palette,i*80)) ok = 0;
        if (memcmp(palace,palette,16*sizeof *palette) ||
            memcmp(palace+240,palette+240,16*sizeof *palette) ||
            palette[200]!=0x123456) ok=0;
        if (memcmp(page,initial,320*137)) ++changes;
        if (i==1 && changes) ok=0;
    }
    for (int i=0; i<18; ++i) {
        appearance((unsigned)i,0);
        if (!mirror_draw(page,palette,0) || (i && !memcmp(initial,page,320*137)))
            ok = 0;
    }
    /* 10F35 marks only the pair, and 19B90 clears the mark. */
    if (session.mirror_portraits) ok=0;
    appearance(0,1);
    if (!mirror_draw(page,palette,0) || !memcmp(initial,page,320*137)) ok = 0;
    if (!session.mirror_portraits) ok=0;
    portrait_close();
    if (session.mirror_portraits) ok=0;
    mirror_close();
    if (!mirror_draw(page,palette,7680) ||
        memcmp(palace,palette,16*sizeof *palette) ||
        memcmp(palace+240,palette+240,16*sizeof *palette)) ok=0;
    mirror_close();
    text_close();
    game_shutdown();
    archive_close();
    printf("Mirror frames with changes %d\n",changes);
    return !ok || !changes;
}
