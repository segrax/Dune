#include "state.h"
#include "dos_fixture.h"
#include "archive.h"
#include "init.h"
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
    const char *path = "build/state-test.tmp";
    CHECK(archive_open("data/DUNE.DAT"));
    CHECK(game_init(42));
    CHECK(state_init());
    CHECK(!strcmp(resource_name(0),"ICONES.HSQ"));
    CHECK(!strcmp(resource_name(209),"DNSBP.HSQ") && !resource_name(210));
    CHECK(!strcmp(movie_name(1),"DFL2.HNM") && movie_ticks(1)==18);
    CHECK(!strcmp(movie_name(36),"SEQR.HNM") && movie_ticks(36)==16);
    CHECK(!movie_name(37) && !movie_ticks(37));
    CHECK(world.room == 10 && world.type == 0x20 && world.site == 1);
    CHECK((*state_address(0x106)) == 0xeb && (*state_address(0x107)) == 0x5c);
    CHECK(world.sites[0].map_region == 1 && world.sites[0].area == 6 && world_map[0x5ceb] == 0x66);
    CHECK((*state_address(0xfa4)) == 0x1c && (*state_address(0xfa5)) == 1);
    CHECK(!memcmp(state_address(0xfa6), state_address(0x11e), 4));
    CHECK(script_data[0] == 0x86 && (*state_address(0xaa77)) == 0xab);

    FILE *file = fopen(path, "wbx");
    CHECK(file);
    fclose(file);
    (*state_address(2)) = 0x45;
    (*state_address(3)) = 0x23;
    (*state_address(0xab88)) = 0xf7;
    memset(state_address(0x200), 0xf7, 260);
    world_map[0] = 0;
    world_map[1] = 0x10;
    world_map[2] = 0x20;
    world_map[3] = 0x30;
    world_map[world_map_size - 1] = 0x30;
    CHECK(state_save(path));
    uint16_t time;
    CHECK(state_time(path, &time) && time == 0x2345);
    uint8_t bytes[65536];
    file = fopen(path, "rb");
    CHECK(file);
    size_t n = fread(bytes, 1, sizeof(bytes), file);
    fclose(file);
    CHECK(n > 8 && n == 2u + bytes[4] + 256u * bytes[5]);
    CHECK(bytes[2] == 0xf7 && bytes[6] == 0x1b);
    memset(&world, 0, sizeof world);
    (*state_address(0xab88)) = 1;
    world.current_view = 0x80;
    memset(world_map, 0x41, world_map_size);
    CHECK(state_load(path));
    CHECK(world.current_view == 0x80 && (*state_address(0xab88)) == 0xf7 && (*state_address(2)) == 0x45);
    CHECK((*state_address(0x200)) == 0xf7 && world.sites[18].discovery == 0xf7);
    CHECK(world_map[0] == 0x41 && world_map[1] == 0x51);
    CHECK(world_map[2] == 0x61 && world_map[3] == 0x71);
    CHECK(world_map[world_map_size - 1] == 0x71);

    /* Truncate after the escape byte while keeping the declared length valid. */
    bytes[4] = 5;
    bytes[5] = 0;
    bytes[6] = 0xf7;
    file = fopen(path, "wb");
    CHECK(file && fwrite(bytes, 1, 7, file) == 7);
    fclose(file);
    (*state_address(2)) = 0x42;
    CHECK(!state_load(path) && (*state_address(2)) == 0x42);
    CHECK(remove(path) == 0);
    game_shutdown();
    archive_close();
    return 0;
}
