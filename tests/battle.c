#include "snapshot.h"
#include "archive.h"
#include "battle.h"
#include "combat.h"
#include "init.h"
#include "state.h"
#include "dos_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

#define CHECK(x) do { if (!(x)) { printf("Battle failed at %d\n",__LINE__); return 1; } } while (0)

static unsigned word(unsigned pos)
{
    return (*state_address(pos))+256u*(*state_address(pos+1));
}

static int engage(void)
{
    if (!game_init(42) || !state_init()) return 0;
    for (unsigned t=0x8aa;t<0xfbb;t+=27) if ((*state_address(t+3))==128) {
        (*state_address(t+3))=4;
        (*state_address(word(t+4)+10))&=127;
    }
    world.stage=60;
    (*state_address(2))=36;
    (*state_address(1))=128;
    combat_check_attack();
    (*state_address(0x114e))=0x18;
    (*state_address(0x114f))=2;
    combat_refresh();
    return world.battle!=0;
}

/* The optional 8086 comparison in tools/check_attack.py consumes the
   original unpacked resources, followed by frames and VGA DAC bytes. */
static int resource(const char *name)
{
    size_t n;
    uint8_t *p=archive_load(name,&n);
    if (!p || n>65535) { free(p); return 0; }
    putchar((int)(n&255));
    putchar((int)(n>>8));
    int ok=fwrite(p,1,n,stdout)==n;
    free(p);
    return ok;
}

static int trace(unsigned seed,unsigned cycle,unsigned frames)
{
    static uint8_t screen[64000];
    static unsigned palette[256];
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init((uint16_t)seed) ||
        !state_init() || !resource("ATTACK.HSQ") ||
        !resource("DNVGA.HSQ")) return 1;
    world.combat_cycle=(uint16_t)cycle;
    if (!battle_intro(screen,palette)) return 1;
    for (unsigned i=0;i<frames;++i) {
        if (battle_tick(15,screen,palette)<0 ||
            fwrite(screen,1,320*152,stdout)!=320*152) return 1;
        for (int k=128;k<156;++k) {
            putchar((palette[k]>>18)&63);
            putchar((palette[k]>>10)&63);
            putchar((palette[k]>>2)&63);
        }
    }
    battle_close();
    archive_close();
    game_shutdown();
    return ferror(stdout)!=0;
}

int main(int argc,char **argv)
{
    if (argc==5 && !strcmp(argv[1],"--trace"))
        return trace((unsigned)atoi(argv[2]),(unsigned)atoi(argv[3]),(unsigned)atoi(argv[4]));
    static uint8_t screen[64000], initial[64000];
    static unsigned palette[256];
    CHECK(archive_open("data/DUNE.DAT") && engage());
    combat_battle();
    snapshot_take();
    unsigned expected=random_word(), other=random_masked(65535);
    CHECK(engage());
    memset(screen,88,sizeof screen);
    CHECK(battle_draw(screen,palette));
    memcpy(initial,screen,sizeof screen);
    CHECK(battle_tick(150,screen,palette)==0 && memcmp(initial,screen,320*137));
    combat_battle();
    CHECK(battle_begin());
    int r=1,ticks=0;
    while (r==1 && ticks++<90) r=battle_tick(50,screen,palette);
    CHECK(!r && ticks>=80 && ticks<=84);
    CHECK(!snapshot_changed());
    CHECK(random_word()==expected && random_masked(65535)==other);
    for (int i=320*152;i<64000;++i) CHECK(screen[i]==88);
    for (int id=47;id<=52;++id) {
        world.battle_sprites[0]=(uint8_t)id;
        CHECK(battle_draw(screen,palette));
        CHECK(battle_tick(5000,screen,palette)==0);
    }
    battle_close();
    unsigned seed1=random_word_state(), seed2=random_masked_state();
    unsigned colors[256];
    CHECK(battle_intro(screen,palette));
    CHECK(battle_tick(915,screen,palette)==0);
    memcpy(initial,screen,sizeof screen);
    memcpy(colors,palette,sizeof colors);
    CHECK(battle_intro(screen,palette));
    for (int i=0;i<183;++i) CHECK(battle_tick(5,screen,palette)==0);
    CHECK(!memcmp(screen,initial,sizeof screen) && !memcmp(colors,palette,sizeof colors));
    CHECK(random_word_state()==seed1 && random_masked_state()==seed2);
    battle_close();
    archive_close();
    game_shutdown();
    printf("Battle replay finished in %d ms\n",ticks*50);
    return 0;
}
