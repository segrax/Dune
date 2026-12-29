#include "archive.h"
#include "ecology.h"
#include "init.h"
#include "state.h"
#include "dos_fixture.h"
#include "timegame.h"
#include <stdio.h>

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "Failed at line %d: %s\n", __LINE__, #expr); \
        return 1; \
    } \
} while (0)

static unsigned word(unsigned i)
{
    return (*state_address(i)) | (*state_address(i+1)) << 8;
}

int main(void)
{
    const unsigned t = 0x8aa, nursery = 0x7c8;
    CHECK(archive_open("data/DUNE.DAT") && game_init(42));
    CHECK(state_init());
    time_reset();
    unsigned site = word(t+4);
    CHECK(site >= 0x138 && site < 0x8a8 && site != nursery);
    (*state_address(t+3)) = 9;
    (*state_address(t+21)) = (*state_address(t+24)) = 80;
    (*state_address(t+22)) = 16;
    (*state_address(t+25)) = 2;
    (*state_address(t+26)) = 100;
    (*state_address(site+10)) = 0;
    (*state_address(site+27)) = 255;
    ecology_work(t, site);
    CHECK(((*state_address(site+10)) & 32) && ((*state_address(site+8)) & 8));
    CHECK((*state_address(site+27)) == 5 && (*state_address(t+3)) == 8);
    ecology_work(t, site);
    CHECK(((*state_address(site+10)) & 1) && !(*state_address(site+18)) && (*state_address(site+11)) == 4);
    CHECK(word(site+12) == word(site+2) && (*state_address(site+14)) == (*state_address(site+4)));
    (*state_address(site+27)) = 30;
    (*state_address(site+15)) = 250;
    ecology_work(t, site);
    CHECK((*state_address(site+27)) == 18 && (*state_address(site+11)) == 5);
    CHECK((*state_address(site+14)) == (uint8_t)((*state_address(site+4))-2) && (*state_address(t+24)) == 81);
    (*state_address(site+27)) = 11;
    (*state_address(site+15)) = 250;
    ecology_work(t, site);
    CHECK(!(*state_address(site+27)) && (*state_address(t+3)) == 24);
    session.day_change = 1;
    unsigned tile = word(site+6);
    CHECK(tile > 0 && tile+4 < world_map_size);
    for (unsigned i = tile-1; i <= tile+4; ++i)
        world_map[i] = 0x10;
    ecology_day();
    CHECK((*state_address(site+27)) == 4);
    (*state_address(site+27)) = 249;
    ecology_day();
    CHECK((*state_address(site+27)) == 250);

    (*state_address(t+3)) = 11;
    (*state_address(t+12)) = (*state_address(t+4));
    (*state_address(t+13)) = (*state_address(t+5));
    (*state_address(t+14)) = 6;
    (*state_address(t+15)) = 2;
    (*state_address(t+25)) = 0;
    (*state_address(nursery+26)) = 16;
    CHECK(equipment_arrive(t, nursery));
    CHECK((*state_address(nursery+26)) == 15 && (*state_address(t+25)) == 2 && !(*state_address(t+15)));
    CHECK(!equipment_arrive(t, site) && (*state_address(t+3)) == 8);

    (*state_address(t+3)) = 10;
    (*state_address(t+4)) = (uint8_t)nursery;
    (*state_address(t+5)) = (uint8_t)(nursery >> 8);
    (*state_address(nursery+26)) = 0;
    world.nursery_progress = 254;
    ecology_work(t, nursery);
    CHECK(!(*state_address(nursery+26)) && world.nursery_progress == 255);
    ecology_work(t, nursery);
    CHECK((*state_address(nursery+26)) == 16 && ((*state_address(t+3)) & 15) == 8);
    game_shutdown();
    archive_close();
    return 0;
}
