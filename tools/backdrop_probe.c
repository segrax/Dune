/* Direct calls for check_backdrop.py: 13AF9 prepare_dialogue_backdrop
   of portrait.c, with the DNVGA 3949 BP=6 enlargement from the DBDA
   page into the DBDE backdrop and 1C43E's restore of the 1470 view
   (DNVGA 38ED from DBDE to DBD6), on random pages, room flags, speakers,
   chief slots and anchors, in and out of battle. 137B5, the room
   drawing, is replaced by a return in DOS and by a draw that leaves the
   page in the C. The battle branch restores the same DBDE, which stands
   for the attack view battle.c keeps. The records follow
   check_simcall.py's protocol.

   The probe includes portrait.c for the DBDE backdrop. */
#include "sim_state.h"
#define battle_backdrop probe_battle_backdrop
#include "../src/portrait.c"
#undef battle_backdrop

#include "simcall_proto.h"

enum { CALL_EPISODES = 4, ROUNDS = 60, VGA = 0x7000, PAGE = 0x8000, BACKDROP = 0x9000 };

int probe_battle_backdrop(uint8_t *screen)
{
    return restore_view_from_backdrop(screen, behind);
}

/* 137B5 replaced: the page stays as it is. */
static int draw_location_view(uint8_t *screen)
{
    (void)screen;
    return 1;
}

static uint8_t *driver;
static size_t driver_size;
static uint8_t page[64000];

static void random_bytes(uint8_t *p, size_t n)
{
    for (size_t i = 0; i < n; ++i)
        p[i] = (uint8_t)rnd(256);
}

static void round_case(int first)
{
    static const uint8_t zero = 0;
    /* 3949 (entry 37) and 38ED (entry 14) of the 38B5 driver table. */
    static const uint16_t fn6[2] = { 0x100 + 3 * 37, VGA }, copy[2] = { 0x100 + 3 * 14, VGA };
    random_bytes(page, sizeof page);
    random_bytes(behind, sizeof behind);
    world.battle = (uint8_t)(rnd(5) == 0);
    session.room_flags = (uint8_t)rnd(256);
    if (rnd(2))
        session.room_flags &= 0x7f;
    session.speaker = (uint16_t)(rnd(4) ? rnd(17) : 15);
    session.chief_slot = (uint8_t)rnd(8);
    for (unsigned i = 0; i < sizeof session.anchors / sizeof *session.anchors; ++i) {
        ActorAnchor *a = &session.anchors[i];
        a->x = (uint16_t)(rnd(6) == 0 ? 0x8000 | rnd(0x8000) : rnd(4) ? rnd(0xf0) : rnd(0x8000));
        a->y = (uint16_t)(rnd(4) ? rnd(0x71) : rnd(65536));
    }
    Reg regs[] = {
        { DATA, (uint16_t)driver_size, 0, driver, (uint32_t)VGA << 4 | 0x100 },
        { DATA, 1, 0, &zero, (uint32_t)VGA << 4 | 0x1a1 },
        { DATA, 4, 0, (const uint8_t *)fn6, 0x23949 },
        { DATA, 4, 0, (const uint8_t *)copy, 0x238ed },
        { DATA, sizeof page, 0, page, (uint32_t)PAGE << 4 },
        { DATA, sizeof behind, 0, behind, (uint32_t)BACKDROP << 4 },
        { MEM, PAGE, 0xdbd6 }, { MEM, PAGE, 0xdbda }, { MEM, BACKDROP, 0xdbde } };
    /* The driver persists after the first call. */
    begin(0x13af9, sizeof regs / sizeof *regs - !first, regs + !first);
    if (!prepare_dialogue_backdrop(page, draw_location_view))
        exit(1);
    Reg checks[] = {
        { DATA, sizeof page, 0, page, (uint32_t)PAGE << 4 },
        { DATA, sizeof behind, 0, behind, (uint32_t)BACKDROP << 4 } };
    end(sizeof checks / sizeof *checks, checks);
}

int main(void)
{
    if (!sim_begin())
        return 1;
    size_t n = 0;
    uint8_t *regions = archive_load("MAP2.HSQ", &n);
    if (!regions || n != MAP_SIZE)
        return 1;
    put_word(MAP_SIZE);
    put(regions, MAP_SIZE);
    free(regions);
    driver = archive_load("DNVGA.HSQ", &driver_size);
    if (!driver || driver_size > 0xff00)
        return 1;
    int first = 1;
    for (unsigned e = 0; e < CALL_EPISODES; ++e) {
        if (!sim_episode(e))
            return 1;
        for (unsigned k = 0; k < ROUNDS; ++k, first = 0)
            round_case(first);
    }
    putchar(0);
    free(driver);
    game_shutdown();
    archive_close();
    return ferror(stdout) != 0;
}
