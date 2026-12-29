/* The 14BB9 callback for check_harvester.py --callback. The probe
   includes harvester.c for advance_harvester: get_active_menu_table
   returns the menu the probe scripts (DOS reads it through 21DA), and
   present_screen_rectangle (1C4F0) records its bounds instead of
   presenting. Output: the DNVGA and MOIS resources, then per operating
   distance the parked page and, per callback, the 47C6 word, the menu,
   the present record {count, bounds} and the page. */
#define present_screen_rectangle record_present
#define get_active_menu_table probe_menu
#include "../src/harvester.c"
#undef present_screen_rectangle
#undef get_active_menu_table
#include "init.h"
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static uint16_t menu;
static uint8_t presents;
static PanelBounds presented;

uint16_t probe_menu(void) { return menu; }

int record_present(uint8_t *front, uint8_t *back, const PanelBounds *bounds)
{
    (void)front, (void)back;
    ++presents;
    presented = *bounds;
    return 1;
}

static uint32_t seed = 0x14bb9u;
static unsigned rnd(unsigned n)
{
    seed = seed * 1103515245u + 12345u;
    return (seed >> 8) % n;
}

static int asset(const char *name)
{
    size_t size;
    uint8_t *data = archive_load(name, &size);
    if (!data || size > 65535) {
        free(data);
        return 0;
    }
    putchar(size & 255);
    putchar((int)(size >> 8));
    fwrite(data, 1, size, stdout);
    free(data);
    return 1;
}

static void put_word(unsigned w)
{
    putchar(w & 255);
    putchar((w >> 8) & 255);
}

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout), _O_BINARY) == -1)
        return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init())
        return 1;
    if (!asset("DNVGA.HSQ") || !asset(resource_name(49)))
        return 1;
    static const unsigned distances[] = { 1, 2, 3, 6, 37 };
    for (unsigned d = 0; d < sizeof distances / sizeof *distances; ++d) {
        unsigned colors[256];
        for (unsigned i = 0; i < 256; ++i)
            colors[i] = i * 0x010101;
        for (unsigned i = 0; i < 320 * 200; ++i)
            page[i] = (uint8_t)(31 * i + i / 320);
        if (!harvester_start(page, colors, distances[d], 1))
            return 1;
        fwrite(page, 1, 320 * 200, stdout);
        for (unsigned n = 0; n < 48; ++n) {
            session.reserved_47c6[0] = (uint8_t)(rnd(6) ? 0 : 1 + rnd(255));
            session.reserved_47c6[1] = (uint8_t)(rnd(6) ? 0 : 1 + rnd(255));
            menu = rnd(5) ? MENU_ROOM : (uint16_t)rnd(65536);
            put_word(session.reserved_47c6[0] | session.reserved_47c6[1] << 8);
            put_word(menu);
            presents = 0;
            presented = (PanelBounds){ 0, 0, 0, 0 };
            advance_harvester();
            putchar(presents);
            fwrite(&presented, 1, sizeof presented, stdout);
            fwrite(page, 1, 320 * 200, stdout);
        }
        harvester_close();
    }
    session.reserved_47c6[0] = session.reserved_47c6[1] = 0;
    return ferror(stdout) != 0;
}
