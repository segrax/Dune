#include "init.h"
#include "state.h"
#include "timegame.h"
#include "world.h"
#include "dialogue.h"
#include "archive.h"
#include "effects.h"

#include <stdlib.h>
#include <string.h>

uint16_t latitude[99][4], reciprocal[99];
uint8_t *world_map, *map_origin;
size_t world_map_size;
ScriptTable dialogue, conditions;
static uint16_t seed_masked, seed_word, seed_range;

/* DS:2942..2944, 39A9..39BA and 3826. Port: 39A9 stands for the XMS or
   EMS kilobytes 1E594 finds, so native memory is available by default. */
LaunchOptions launch_options={.xms=0xffff};

/* The PSP tail cursor SI and its end BP. */
static const uint8_t *option_si, *option_bp;

/* 1E56B. CR once SI reaches BP, otherwise the next byte with 61h and
   above masked by DFh. Callers test below space (CF) and space (ZF). */
static unsigned next_option_char(void)
{
    unsigned c=13;
    if (option_si<option_bp) {
        c=*option_si++;
        if (c>=0x61) c&=0xdf;
    }
    return c;
}

/* 1E537. Port: words past 39B9 are dropped. */
static void store_option_word(unsigned address,uint16_t value)
{
    LaunchOptions *o=&launch_options;
    uint16_t *words[]={&o->xms,&o->joystick[0],&o->joystick[1],&o->joystick[2],
                       &o->joystick[3],&o->music_port,&o->sound[0],&o->sound[1],&o->sound[2]};
    if (address>=0x39a9 && address<=0x39b9) *words[(address-0x39a9)/2]=value;
}

/* 1E54D. Copy to 3826 up to 3898, end with a backslash and record the
   end at 38A6. Port: saves keeps a terminating zero after it. */
static void copy_save_path(void)
{
    char *saves=launch_options.saves;
    unsigned di=0, c;
    while ((c=next_option_char())>' ') {
        saves[di++]=(char)c;
        if (di>=0x3898-0x3826) break;
    }
    if (saves[di-1]!='\\') saves[di++]='\\';
    saves[di]=0;
}

/* 1E512. Hexadecimal words to successive fields; any other byte above
   space separates the next word. */
static void read_option_words(unsigned bx)
{
    unsigned ah;
    do {
        uint16_t dx=0;
        for (;;) {
            unsigned al=next_option_char();
            ah=al;
            if (al<=' ' || al<'0') break;
            al-='0';
            if (al>9) al-=7;
            if (al>15) break;
            dx=(uint16_t)(dx<<4|al);
        }
        store_option_word(bx,dx);
        bx+=2;
    } while (ah>' ');
}

/* 1E4AD. CS:E40C has 23 seven-byte entries: three letters, the flag
   index from 2942, the mask and the argument address. Driver arguments
   follow the name without a space. Port: args is the PSP tail. */
void parse_command_line(const char *args)
{
    static const struct { char key[4]; uint8_t index, mask; uint16_t address; } options[]={
        {"386",0,1,0},{"MON",0,2,0},{"FRA",0,4,0},{"GER",0,8,0},
        {"ENG",0,12,0},{"ITA",0,16,0},{"SPA",0,20,0},{"DUT",0,24,0},
        {"NOM",0,64,0},{"JOY",0,128,0x39ab},{"SAF",1,1,0},{"VSF",1,2,0},
        {"XMS",1,32,0x39a9},{"EMS",1,64,0},{"EM4",1,8,0},{"HIM",1,128,0},
        {"ADL",2,1,0},{"ADP",2,2,0x39b3},{"ADG",2,3,0x39b3},
        {"MID",2,4,0x39b3},{"SDB",2,16,0x39b5},{"SBP",2,32,0x39b5},
        {"WRI",0,0,0x3826}
    };
    uint8_t *flags[]={&launch_options.system,&launch_options.audio,&launch_options.drivers};
    size_t length=args ? strlen(args) : 0;
    if (length>127) length=127;                         /* the PSP tail */
    option_si=(const uint8_t *)args;
    option_bp=option_si+length;
    for (;;) {
        unsigned first, second, third, c;               /* 1E4B9 */
        do first=next_option_char(); while (first==' ');
        if (first<' ') return;
        if ((second=next_option_char())>' ' && (third=next_option_char())>' ') {
            for (size_t i=0;i<sizeof options/sizeof *options;++i) {
                if ((uint8_t)options[i].key[0]!=first || (uint8_t)options[i].key[1]!=second ||
                    (uint8_t)options[i].key[2]!=third) continue;
                *flags[options[i].index]|=options[i].mask;        /* 1E4E6 */
                unsigned bx=options[i].address;
                if (!bx) break;
                c=next_option_char();                   /* 1E504 */
                if (c<' ') return;
                if (c==' ') break;
                --option_si;
                if (bx==0x3826) copy_save_path();
                else read_option_words(bx);
                break;
            }
        }
        --option_si;                                    /* 1E542 */
        do {
            c=next_option_char();
            if (c<' ') return;
        } while (c!=' ');
    }
}

/* 10098. Read the count before relocating the first word. */
int relocate_offset_table(uint8_t *data,size_t length,uint16_t base)
{
    if (!data || length<2) return 0;
    unsigned bytes=data[0]|data[1]<<8;
    if (!bytes || (bytes&1) || bytes>length) return 0;
    for (unsigned i=0;i<bytes;i+=2) {
        unsigned value=(data[i]|data[i+1]<<8)+base;
        data[i]=(uint8_t)value;
        data[i+1]=(uint8_t)(value>>8);
    }
    return 1;
}

/* 10098. Keep the embedded offset table intact and relocate into a
   separate native pointer array, since each original slot is two bytes. */
static int load_script(ScriptTable *table)
{
    size_t i, bytes;
    const uint8_t *p;
    if (!table->bytes || table->size < 2)
        return 0;
    p = table->bytes;
    bytes = p[0] | p[1] << 8;
    if (!bytes || (bytes & 1) || bytes > table->size)
        return 0;
    table->count = bytes / 2;
    table->entries = malloc(table->count * sizeof(*table->entries));
    if (!table->entries)
        return 0;
    for (i = 0; i < table->count; ++i, p += 2) {
        size_t offset = p[0] | p[1] << 8;
        if (offset < bytes || offset >= table->size)
            return 0;
        table->entries[i] = table->bytes + offset;
    }
    return 1;
}

void game_shutdown(void)
{
    effect_discard();
    free(world_map);
    world_map = map_origin = NULL;
    world_map_size = 0;
    free(dialogue.entries);
    free(dialogue.bytes);
    free(conditions.entries);
    free(conditions.bytes);
    memset(&dialogue, 0, sizeof(dialogue));
    memset(&conditions, 0, sizeof(conditions));
}

/* 100D1. TABLAT (4948) is big-endian; 4880 holds 10000h/2r rounded,
   where DIV by the doubled radius is followed by CMP [SI],DX and ADC
   AX,0, so an exact tie rounds down. MAP (DCFE at 62FCh), DIALOGUE
   (AA76) and CONDIT (AA72) follow, then 1CFB9. Port: the 47AC/47B0
   arena buffers are static and 1C137's icon sheet is selected by its
   users; scripts are checked and point into native arrays. */
static int load_core_tables(void)
{
    size_t size;
    uint8_t *data = load_resource(0xba, &size); /* TABLAT.BIN */
    if (!data || size != sizeof(latitude)) {
        free(data);
        return 0;
    }
    for (size_t i = 0; i < 99*4; ++i)
        latitude[i/4][i%4] = (uint16_t)(data[2*i] << 8 | data[2*i+1]);
    free(data);
    for (size_t i = 0; i < 99; ++i) {
        unsigned radius = latitude[i][1];
        if (!radius)
            return 0;
        reciprocal[i] = (uint16_t)(65536u / (2 * radius) +
                                  (65536u % (2 * radius) > radius));
    }
    world_map = load_resource(0xbf, &world_map_size); /* MAP.HSQ */
    if (!world_map || world_map_size <= 0x62fc)
        return 0;
    map_origin = world_map + 0x62fc;
    dialogue.bytes = load_hsq_via_scratch(0xbd, &dialogue.size); /* DIALOGUE.HSQ */
    if (!load_script(&dialogue) || dialogue.size > sizeof script_data)
        return 0;
    /* DOS loads DIALOGUE at AA76 and relocates it there (10098). Port:
       dialogue.bytes keeps the unrelocated copy. */
    memcpy(script_data, dialogue.bytes, dialogue.size);
    if (!relocate_offset_table(script_data, dialogue.size, 0xaa76))
        return 0;
    conditions.bytes = load_resource(0xbc, &conditions.size); /* CONDIT.HSQ */
    if (!load_script(&conditions))
        return 0;
    dialogue_voice_bases(); /* 1CFB9. Port: script users can precede text_init. */
    return 1;
}

/* 100B0 init_game_data. ticks is 0:046C. Port: game_shutdown frees
   the tables of an earlier call, and a failed load or location pass
   returns 0. */
int init_game_data(unsigned short ticks)
{
    game_shutdown();
    if (!load_core_tables()) {                       /* 100B0 */
        game_shutdown();
        return 0;
    }
    if (!init_map_locations()) return 0;             /* 100B3 */
    clear_timed_callbacks();                         /* 100B6 */
    update_reminder();                               /* 100B9 */
    update_reminder();                               /* 100BC */
    seed_masked = seed_word = seed_range = ticks;    /* 100BF..100CD */
    return 1;
}

/* Port: tests and tools load the 100D1 tables and seed as 100BF does,
   without the world passes; state_init runs those. */
int game_init(unsigned short ticks)
{
    game_shutdown();
    if (!load_core_tables()) {
        game_shutdown();
        return 0;
    }
    seed_masked = seed_word = seed_range = ticks;
    return 1;
}

/* Port: state_init's new game keeps the random state. */
int game_restart(void)
{
    uint16_t masked = seed_masked, words = seed_word, range = seed_range;
    int ok = init_system(NULL) && init_game_data(0);
    seed_masked = masked;
    seed_word = words;
    seed_range = range;
    return ok;
}

/* MUL leaves DX:AX. INC AX deliberately does not propagate carry to DX. */
static uint16_t next_random(uint16_t *seed, uint32_t multiplier)
{
    uint32_t product = *seed * multiplier;
    *seed = (uint16_t)(product + 1);
    return (uint16_t)((product >> 8 & 0xff00) | (*seed >> 8));
}

/* 1E3B7, 1E3CC and 1E3DF have independent state at DS:D824, D826, D828. */
uint16_t random_masked(uint16_t mask)
{
    return next_random(&seed_masked, 0xe56d) & mask;
}

uint16_t random_masked_state(void)
{
    return seed_masked;
}

uint16_t random_word(void)
{
    return next_random(&seed_word, 0xcbd1);
}

uint16_t random_word_state(void)
{
    return seed_word;
}

uint16_t random_range_state(void)
{
    return seed_range;
}

/* 1ACD2 perturbs only the inclusive range stream while shuffling. */
void random_range_stir(uint16_t value)
{
    seed_range=(uint16_t)(seed_range+value);
}

uint16_t random_range(uint16_t maximum)
{
    uint16_t mask = 0, value, bits = maximum;
    if (!maximum)
        return 0;
    while (bits) {
        mask = (uint16_t)((mask << 1) | 1);
        bits >>= 1;
    }
    do {
        value = next_random(&seed_range, 0xcbd1) & mask;
    } while (value > maximum);
    return value;
}
