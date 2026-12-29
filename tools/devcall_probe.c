/* Direct calls of the VGA page routines for check_devcall.py, in the
   check_simcall.py protocol. DNVGA runs at 9000:0100. The back page DBD6
   is 7000h, the front DBD8 8000h and the scratch page DC32 A000h. The
   pages and the DNVGA palette, dirty map and DAC are preloaded as DATA
   blocks and compared after the call. "devcall_probe driver" writes
   DNVGA.HSQ for the checker to install. */
#include "sim_state.h"
#include "game.h"
#include "simcall_proto.h"

enum { PAGE = 64000, BACK = 0x7000, FRONT = 0x8000, SCRATCH = 0xa000,
       DNVGA = 0x90000, DAC = 0xb0000, CASES = 24 };

static uint8_t back[PAGE], scratch[PAGE], before[3][PAGE];

static void random_page(uint8_t *p)
{
    for (unsigned i = 0; i < PAGE; ++i)
        p[i] = (uint8_t)rnd(256);
}

static unsigned segment_of(const uint8_t *p)
{
    return p == back ? BACK : p == page ? FRONT : p == scratch ? SCRATCH : 0;
}

/* 1C07C and 1C08E: the target selected is the back or the front page. */
static void select_case(unsigned front)
{
    begin(front ? 0x1c08e : 0x1c07c, 3, (Reg[]){ { MEM, BACK, 0xdbd6 }, { MEM, FRONT, 0xdbd8 },
                                                 { MEM, SCRATCH, 0xdbda } });
    const uint8_t *target = front ? select_front_buffer() : select_back_buffer(back);
    end(1, (Reg[]){ { MEM, (uint16_t)segment_of(target), 0xdbda } });
}

/* 1C0AD clears the DBDA target. */
static void clear_case(void)
{
    uint8_t *target = rnd(3) == 0 ? back : rnd(2) ? page : scratch;
    random_page(before[0]);
    memcpy(target, before[0], PAGE);
    unsigned segment = segment_of(target);
    begin(0x1c0ad, 2, (Reg[]){ { MEM, (uint16_t)segment, 0xdbda },
                               { DATA, PAGE, 0, before[0], segment * 16u } });
    clear_buffer(target);
    end(1, (Reg[]){ { DATA, PAGE, 0, target, segment * 16u } });
}

/* 1C49A front to back and 1C4CD back to front, sometimes aliased. */
static void copy_case(unsigned to_front)
{
    int alias = rnd(6) == 0;
    random_page(before[0]);
    random_page(before[1]);
    memcpy(back, before[0], PAGE);
    memcpy(page, before[1], PAGE);
    uint8_t *other = alias ? page : back;
    unsigned segment = segment_of(other);
    begin(to_front ? 0x1c4cd : 0x1c49a, 4,
          (Reg[]){ { MEM, (uint16_t)segment, 0xdbd6 }, { MEM, FRONT, 0xdbd8 },
                   { DATA, PAGE, 0, before[0], BACK * 16u },
                   { DATA, PAGE, 0, before[1], FRONT * 16u } });
    if (to_front)
        copy_full_page_to_front(other);
    else
        copy_full_page_to_back(other);
    end(2, (Reg[]){ { DATA, PAGE, 0, back, BACK * 16u }, { DATA, PAGE, 0, page, FRONT * 16u } });
}

static unsigned dac_word(const uint8_t *rgb)
{
    unsigned v = 0;
    for (unsigned c = 0; c < 3; ++c)
        v = v << 8 | (rgb[c] << 2 | rgb[c] >> 4);
    return v;
}

/* 1C0F4. The DAC holds the last publication. DNVGA's palette differs
   from it only in entries its dirty map marks; some marked entries keep
   their value. CS:01BE flags any marked entry. */
static void publish_case(void)
{
    static uint8_t dac[768], table[768], dirty[256], shown[768];
    static unsigned displayed[256], source[256];
    uint8_t flag = 0;
    for (unsigned i = 0; i < 768; ++i)
        dac[i] = table[i] = (uint8_t)rnd(64);
    unsigned marks = rnd(3) ? rnd(256) : 0;
    memset(dirty, 0, sizeof dirty);
    for (unsigned k = 0; k < marks; ++k) {
        unsigned i = rnd(rnd(2) ? 256 : 16) + (rnd(2) ? 0 : 240);
        if (i > 255) i = 255;
        dirty[i] = 1;
        flag = 1;
        if (rnd(4))
            for (unsigned c = 0; c < 3; ++c)
                table[3 * i + c] = (uint8_t)rnd(64);
    }
    for (unsigned i = 0; i < 256; ++i) {
        displayed[i] = dac_word(dac + 3 * i);
        source[i] = dac_word(table + 3 * i);
    }
    int alias = rnd(5) == 0;
    begin(0x1c0f4, 7, (Reg[]){ { MEM, alias ? FRONT : BACK, 0xdbd6 }, { MEM, FRONT, 0xdbd8 },
                               { DATA, 1, 0, &flag, DNVGA + 0x1be },
                               { DATA, 256, 0, dirty, DNVGA + 0x1bf },
                               { DATA, 768, 0, table, DNVGA + 0x5bf },
                               { DATA, 768, 0, dac, DAC },
                               { DATA, 1, 0, (const uint8_t[]){ 0 }, DNVGA + 0x1bd } });
    publish_palette(displayed, source, alias ? page : back, page);
    for (unsigned i = 0; i < 256; ++i)
        for (unsigned c = 0; c < 3; ++c)
            shown[3 * i + c] = (uint8_t)(displayed[i] >> (16 - 8 * c) >> 2 & 63);
    end(1, (Reg[]){ { DATA, 768, 0, shown, DAC } });
}

int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "driver")) {
#ifdef _WIN32
        if (_setmode(_fileno(stdout), _O_BINARY) == -1) return 1;
#endif
        size_t length = 0;
        uint8_t *driver = archive_open("data/DUNE.DAT") ? archive_load("DNVGA.HSQ", &length) : NULL;
        if (!driver) return 1;
        put(driver, length);
        free(driver);
        return ferror(stdout) != 0;
    }
    if (!sim_begin())
        return 1;
    size_t n = 0;
    uint8_t *regions = archive_load("MAP2.HSQ", &n);
    if (!regions || n != MAP_SIZE)
        return 1;
    put_word(MAP_SIZE);
    put(regions, MAP_SIZE);
    free(regions);
    if (!sim_episode(0))
        return 1;
    for (unsigned k = 0; k < CASES; ++k) {
        select_case(k & 1);
        clear_case();
        copy_case(0);
        copy_case(1);
        publish_case();
        publish_case();
    }
    putchar(0);
    game_shutdown();
    archive_close();
    return ferror(stdout) != 0;
}
