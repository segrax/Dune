#include "story.h"
#include "actors.h"
#include "archive.h"
#include "economy.h"
#include "init.h"
#include "state.h"
#include "dos_fixture.h"
#include "troops.h"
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
    CHECK(archive_open("data/DUNE.DAT"));
    CHECK(game_init(2));
    CHECK(state_init());
    dialogue_bootstrap();
    CHECK(!troop_select(0) && !troop_select(68));
    CHECK(!troop_current());
    CHECK(!troop_recruit(&line));
    CHECK(troop_order(0, TROOP_MINING, &line) == -1);
    actors_relocate(2, 0x0d80);
    CHECK(troop_current() == 1 && troop_for_actor(14) == 1);
    CHECK(troop_select(1));
    CHECK(world.troop_id == 1 && world.effective_morale == 28 && world.selected_skill == 10);
    CHECK(!troop_order(1, TROOP_MINING, &line));
    /* 195E2 is a 1F7E handler: 193DF has set 47BE for the Fremen. */
    CHECK(dialogue_begin(14));
    CHECK(troop_recruit(&line) == 1);
    CHECK(line.actor == 14 && line.phrase == 233 && line.bank == 2);
    CHECK(world.troops_recruited == 1 && world.charisma == 1 && world.troops[0].task == TROOP_WAITING);
    CHECK(!troop_for_actor(14) && troop_for_actor(15) == 1);
    CHECK(!troop_recruit(&line));
    CHECK(troop_order(1, TROOP_MINING, &line) == 1);
    CHECK(line.actor == 15 && line.phrase == 399 && world.troops[0].task == TROOP_MINING);
    CHECK((*state_address(0x8b4)) == 2 && (world.troops[0].status & 0x20));
    CHECK(troop_order(1, TROOP_MILITARY, &line) == 0 && line.phrase == 403);
    CHECK(world.troops[0].task == TROOP_MINING);
    CHECK(troop_order(1, TROOP_ECOLOGY, &line) == 0);
    CHECK(troop_order(1, TROOP_PROSPECTING, &line) == 0);

    actors_relocate(0x0102, 0x0c80);
    CHECK(troop_current() == 3);
    CHECK(!troop_recruit(&line) && line.phrase == 235);
    CHECK(world.troops[2].task == 0x80 && world.troops_recruited == 1);
    story_step(4);
    CHECK(troop_recruit(&line) == 1 && line.phrase == 234);
    CHECK(world.stage == 5 && world.troops_recruited == 2 && world.troops[2].morale == 40);
    CHECK(troop_order(3, TROOP_MINING, &line) == 1);
    /* Site 12 was already prospected. Occupation remains set but paused. */
    CHECK(line.phrase == 390 && world.troops[2].task == (0x10 | TROOP_PROSPECTING));

    /* The original stage-four transition has revealed sites 11 and 18. */
    CHECK(!troop_move(3, 12, &line));
    CHECK(troop_move(3, 11, &line) == 1 && line.phrase == 417);
    CHECK(troop_destination(3) == 11 && world.sites[11].first_troop != 3);
    CHECK(troop_move(3, 18, &line) == 1 && troop_destination(3) == 11);
    CHECK(!troop_move(3, 18, &line));
    for (unsigned i = 0; i < 100 && !(world.sites[17].flags & 0x40); ++i) {
        ++(*state_address(2));
        economy_update();
    }
    CHECK(!troop_destination(3));
    CHECK((world.sites[10].flags & 0x40) && (world.sites[17].flags & 0x40));
    CHECK(world.troops[2].location == 0x2dc && world.troops[2].slot == 2);
    CHECK(!world.prospector_route[0]);

    /* Original paired scanlines, including the extra two outer spans. */
    memset(world_map, 0, world_map_size);
    world.sites[0].discovery = 2;
    mark_territory(0x100);
    unsigned cells = 0;
    for (size_t i = 0; i < world_map_size; ++i)
        cells += world_map[i] == 0x20;
    CHECK(cells == 28);
    game_shutdown();
    archive_close();
    return 0;
}

