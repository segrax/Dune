#include "archive.h"
#include "danger.h"
#include "flight.h"
#include "hud.h"
#include "init.h"
#include "state.h"
#include "dos_fixture.h"
#include "text.h"
#include <stdio.h>
#include <string.h>

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "Failed at line %d: %s\n", __LINE__, #expr); \
        return 1; \
    } \
} while (0)

int main(void)
{
    DialogueLine line;
    CHECK(archive_open("data/DUNE.DAT") && game_init(42));
    CHECK(state_init() && text_init());
    world.room = world.type = world.mode = 0;
    world.travel_destination=(uint16_t)site_offset(&world.sites[0]);
    world.flight = 1;
    world.exploration = 0;
    world.companions[0] = world.companions[1] = 255;
    world_map[0x62fc] = 0x37;
    danger_reset();
    CHECK(!danger_step(&line) && !session.danger_timer);
    world.exploration = 1;
    CHECK(danger_step(&line) == 2 && !line.phrase && world.event == 4);
    CHECK(session.danger_timer == 224 && (*state_address(0x21fd)) == 64);
    CHECK(flight_commands()[0]==172); /* No Skip command during exploration. */
    CHECK(!danger_step(&line) && session.danger_timer == 192 && !world.event);
    world_map[0x62fc] = 0x17;
    CHECK(!danger_step(&line) && !session.danger_timer && !(*state_address(0x21fd)));

    world.companions[0] = 4;
    world.companions[1] = 1;
    (*state_address(0)) = 0;
    world.travel_direction = 1;
    CHECK(flight_message(3, &line) && line.actor == 1 && line.voice == 0x3f7);
    world.travel_direction = 0;
    CHECK(flight_message(3, &line) && line.actor == 1 && line.voice == 0x3f8);
    (*state_address(0)) = 128;
    world.exploration = 0;
    world.travel_destination=(uint16_t)site_offset(&world.sites[7]);
    world_map[0x62fc] = 0x30;
    world.flight = 2;
    CHECK(!danger_step(&line) && !session.danger_timer);
    world.flight = 1;
    world.sites[7].flags |= 8;
    CHECK(!danger_step(&line) && !session.danger_timer);
    world.sites[7].flags &= 247;
    ui.active_menu[0]=ui.skip_destination;
    CHECK(danger_step(&line) == 2 && line.actor == 4);
    CHECK(ui.active_menu[0].text>>8==64);
    CHECK(line.bank == 2 && line.phrase == 455 && line.voice == 0x3f9);
    CHECK(!flight_skip_enabled() && flight_commands()[0]==(169|0x4000));
    CHECK(flight_commands()[1]==88);
    static uint8_t screen[320*200];
    hud_commands(screen,flight_commands());
    CHECK(memchr(screen+320*160,245,320*7) && !memchr(screen+320*160,250,320*7));
    CHECK(memchr(screen+320*168,250,320*7));
    for (unsigned i = 1; i < 7; ++i)
        CHECK(!danger_step(&line) && !session.defeat);
    CHECK(danger_step(&line) == 3 && session.defeat == 2);
    danger_reset();
    CHECK(!(ui.active_menu[0].text>>8));
    CHECK(flight_skip_enabled() && flight_commands()[0]==169);
    text_close();
    game_shutdown();
    archive_close();
    return 0;
}
