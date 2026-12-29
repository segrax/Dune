#include "archive.h"
#include "init.h"
#include <stdio.h>

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "Failed at line %d: %s\n", __LINE__, #expr); \
        return 1; \
    } \
} while (0)

int main(int argc, char **argv)
{
    CHECK(!game_init(0));
    CHECK(archive_open(argc > 1 ? argv[1] : "data/DUNE.DAT"));
    CHECK(game_init(0x1234));
    CHECK(latitude[1][0] == 398 && latitude[1][1] == 199);
    CHECK(reciprocal[0] == 165 && reciprocal[98] == 10923);
    CHECK(world_map_size == 50681 && map_origin == world_map + 0x62fc);
    CHECK(dialogue.count == 136 && dialogue.size == 4496);
    CHECK(dialogue.entries[135] == dialogue.bytes + 4442);
    CHECK(conditions.count == 713 && conditions.size == 10907);
    CHECK(conditions.entries[712] == conditions.bytes + 10901);
    CHECK(random_masked(0xffff) == 0x5044);
    CHECK(random_masked(0xff) == 0x1c);
    CHECK(random_word() == 0x7e18);
    CHECK(random_range(0) == 0 && random_range(8) == 8);
    CHECK(random_range(10) == 9);
    CHECK(random_word() == 0x78be);
    CHECK(game_init(0x1234) && random_word() == 0x7e18);
    /* These products end in FFFF. INC wraps AX without changing DX. */
    CHECK(game_init(0x139b) && random_masked(0xffff) == 0x9100);
    CHECK(game_init(0x92cf) && random_word() == 0xe100);
    CHECK(random_range(0xffff) == 0xe100);
    game_shutdown();
    CHECK(!world_map && !dialogue.entries && !conditions.entries);
    archive_close();
    return 0;
}
