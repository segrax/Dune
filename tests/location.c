#include "location.h"
#include "archive.h"
#include "init.h"
#include "state.h"
#include "room.h"
#include "actors.h"
#include <stdio.h>
#include <string.h>

static uint8_t page[64000];
static unsigned palette[256];

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static int probe(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    for (int slots=1; slots<=23; ++slots) {
        for (unsigned i=0; i<256; ++i) {
            uint8_t cast[23];
            world.present=(uint16_t)(i*0x1501);
            world.followers=(uint16_t)(world.present & (i*0x113));
            world.actor_slot_rotation=(uint8_t)i;
            session.chief_count=(i&8) ? 0 : (uint8_t)(1+(i>>4)%8);
            room_place_actors(-2,slots,cast);
            fwrite(&world.present,2,1,stdout);
            fwrite(&world.followers,2,1,stdout);
            putchar(world.actor_slot_rotation);
            putchar(session.chief_count);
            fwrite(cast,1,slots,stdout);
        }
    }
    return ferror(stdout);
}

int main(int argc,char **argv)
{
    if (!archive_open("data/DUNE.DAT") || !game_init(1) ||
        !state_init())
        return 1;
    if (argc==2 && !strcmp(argv[1],"--cast")) return probe();
    int ok = location_rooms(1)==12 && location_rooms(2)==2 &&
             location_rooms(10)==1 && location_rooms(12)==2 && !location_rooms(0);
    static uint8_t empty[64000];
    actors_refresh();
    if (!location_draw(empty, palette, 1, 10, -1) ||
        !location_draw(page, palette, 1, 10, -2) || !memcmp(empty,page,320*152))
        ok = 0;
    for (int site = 1; site <= 70; ++site) {
        int count = location_rooms(site);
        if (!count || location_draw(page, palette, site, count+1, -1))
            ok = 0;
        for (int room = 1; room <= count; ++room) {
            memset(palette, 0, sizeof palette);
            actors_relocate(room + 256 * world.sites[site-1].type, 0x80 + 256*site);
            actors_refresh();
            if (!location_draw(page, palette, site, room, -2)) {
                printf("Failed site %d room %d\n",site,room);
                ok = 0;
            }
        }
    }
    game_shutdown();
    archive_close();
    return !ok;
}
