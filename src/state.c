#include "state.h"
#include "tables.h"
#include "archive.h"
#include "dos_image.h"
#include "init.h"
#include "flight.h"
#include "hnm.h"
#include "dispatch.h"
#include "intro.h"
#include "save_files.h"
#include "timegame.h"
#include "game.h"
#include "portrait.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

World world;
Interface ui;
Session session;
SessionTail session_tail={.flight_film=0xffff}; /* FFFF in the DS image. */
Runtime runtime;
IntroScript intro_script;
uint8_t script_data[0x11f8];

enum {
    MAP_BYTES = 0xc5f9, MAP_PACKED = (MAP_BYTES + 3) / 4,
    HISTORY = 0xa2, SPEECH = 0xaa76
};
uint8_t story_history[HISTORY];
static int ready;

typedef struct {
    uint8_t map[MAP_PACKED];
    uint8_t history[HISTORY];
    uint8_t script[sizeof script_data];
    World variables;
} SaveImage;

enum { IMAGE = sizeof(SaveImage), MAX_FILE = 6 + 3 * IMAGE };
_Static_assert(IMAGE == MAP_PACKED + HISTORY + sizeof script_data + sizeof(World),
               "CD save image must not contain padding");

/* Graph pointers in the CD table refer to two arrays. Only the palace
   graph is saved because the plot changes its exits. */
const RoomLink *room_link(unsigned type, unsigned room)
{
    if (type>=49 || room<1 || room>71) return NULL;
    unsigned start=room_graphs[type];
    unsigned pos=start+sizeof(RoomLink)*(room-1);
    if (start<offsetof(World,palace_rooms) || pos+sizeof(RoomLink)>0x13c4) return NULL;
    for (unsigned i=0;i<49;++i)
        if (room_graphs[i]>start && room_graphs[i]<=pos) return NULL;
    unsigned delta=pos-(unsigned)offsetof(World,palace_rooms);
    if (delta%sizeof(RoomLink)) return NULL;
    unsigned index=delta/sizeof(RoomLink);
    return index<12 ? &world.palace_rooms[index] : &room_links[index-12];
}

/* The CD directory, tables.c resource_files and movie_files. */
const char *resource_name(unsigned id)
{
    return id<210 ? resource_files[id].name : NULL;
}

const char *movie_name(unsigned id)
{
    return id<37 ? movie_files[id].name : NULL;
}

/* 1CE6C. 2943 bit 1, or under 350 KB at 39A9, clears bit 2 on
   descriptors 2..8; either of bits 0-1 clears bit 7 on all 37. Port:
   the CD directory stays immutable and the masks apply on lookup, since
   nothing changes those bits or 39A9 after start-up. 1CE53 owns the
   actual flight preload. */
unsigned movie_flags(unsigned id)
{
    if (id>=37) return 0;
    unsigned flags=movie_files[id].flags;
    if (((ui.audio_flags&2) || launch_options.xms<350) && id>=2 && id<9)
        flags&=~4u;
    if (ui.audio_flags&3) flags&=~128u;
    return flags;
}

unsigned movie_ticks(unsigned id)
{
    return id<37 ? movie_files[id].ticks : 0;
}

static uint16_t word(const uint8_t *p)
{
    return (uint16_t)(p[0] | p[1] << 8);
}

static void put_word(uint8_t *p, unsigned value)
{
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
}

/* 101E0, called once for each troop linked from a location. */
static int assign_troops(const Site *site)
{
    unsigned id = site->first_troop;
    unsigned count = 0;
    while (id) {
        if (id > 67 || ++count > 67)
            return 0;
        Troop *t = &world.troops[id - 1];
        t->location = (uint16_t)site_offset(site);
        t->longitude = site->longitude;
        t->latitude = site->latitude;
        unsigned type = site->region & 15;
        t->terrain = (uint8_t)((t->terrain & 0x70) | type);
        if ((type >= 4 && type <= 5) || type > 9)
            t->terrain |= 0x80;
        id = t->next;
    }
    return 1;
}

/* 10169. MAP2 supplies the region, MAP the terrain and mutable flags. */
static int init_locations(const uint8_t *regions)
{
    unsigned area[256];
    for (unsigned i = 0; i < 256; ++i)
        area[i] = 7;
    for (unsigned i = 0; i < MAP_BYTES; ++i)
        ++area[regions[i]];

    unsigned count;
    for (count = 0; count < 70 && world.sites[count].region != 0xff; ++count) {
        Site *site = &world.sites[count];
        /* 1B58B, 1B5A0, 1B5C5. Round longitude to a tile and convert back. */
        int y = site->latitude;
        if (abs(y) >= 99)
            return 0;
        const uint16_t *row = latitude[abs(y)];
        unsigned width = 2u * row[1];
        unsigned x = (site->longitude * width + 32768u) >> 16;
        int tile = 0x62fc + (y < 0 ? -row[0] : row[0]) + (int)x;
        if (!width || tile < 0 || tile >= MAP_BYTES)
            return 0;
        site->longitude = (uint16_t)((x << 16) / width);
        site->tile = (uint16_t)tile;
        world_map[tile] |= 0x40;
        site->map_region = regions[tile];
        site->area = (uint8_t)(area[regions[tile]] >> 4);
    }
    if (count == 70 && (uint8_t)world.site_end != 0xff)
        return 0;
    for (unsigned i = 0; i < count; ++i)
        if (!assign_troops(&world.sites[i]))
            return 0;
    return 1;
}

/* 10169 init_map_locations. 1016C loads MAP2 (1C13E) for the regions.
   Port: the location pass rejects a map or table it cannot place. */
int init_map_locations(void)
{
    ready = 0;
    if (!world_map || world_map_size != MAP_BYTES) return 0;
    size_t n;
    uint8_t *regions = archive_load("MAP2.HSQ", &n);
    if (regions && n == MAP_BYTES) ready = init_locations(regions);
    free(regions);
    return ready;
}

/* 1E594 init_system. platform supplies the services that touch DOS or
   the hardware; without it they are skipped and the DOS sequence around
   them still runs. */
int init_system(const SystemPlatform *p)
{
    /* 1E594..1E5A4 zero 3CBC..DD1D. Port: the rest of DS starts from the
       load image (dos_image.h), the history buffer at CS:00AA with it. */
    ready = 0;
    memset(&runtime, 0, sizeof runtime);
    memset(&session, 0, sizeof session);
    /* DS:476E..4773 hold FFFFh in the image: no idle zoom before 1C85B. */
    session.idle_start = session.idle_poll = session.idle_period = 0xffff;
    memset(script_data, 0, sizeof script_data);
    world = world_image;
    ui = ui_image;
    memcpy(story_history, story_history_image, HISTORY);
    intro_script = intro_script_image;
    runtime.cursor_offset = cursor_shape; /* 2582 from the load image */
    /* Port: 1E4AD's flags are kept in launch_options; DOS ORs them into
       the image. Enable scene-relative playback at startup. */
    ui.audio_flags=(uint8_t)((ui.audio_flags&0xef)|launch_options.audio);
    ui.music_mode = 0;
    /* 1E5A6..1E5DA: CE68 memory top, the F0FF arena, DC32, the current
       drive and the Ctrl-Break state. Port: none. */
    if (p && !p->open_archive()) return 0;            /* 1E5DC */
    if (p) p->open_video();                           /* 1E5DF..1E613 */
    unsigned system=launch_options.system;            /* 1E614 2942 */
    unsigned language=(system>>2)&7;                  /* 1E61E CEEB */
    runtime.language=(uint8_t)(language<7 ? language : 0); /* Port: no table 7 */
    if (p) {
        if (system&0x80) p->calibrate_joystick();     /* 1E624 */
        if (!(system&0x40)) p->init_mouse();          /* 1E62B */
        p->install_timer();                           /* 1E632 */
        p->init_resource_cache();                     /* 1E635 */
        p->attach_video_timer(system&2);              /* 1E638..1E640 */
    }
    /* 1E644 DC48=271C is input_win's keypad table. */
    runtime.cursor_visible=-1;                        /* 1E64A */
    if (p) p->set_cursor_bounds(0,0xc7,0,0x13f);      /* 1E64F..1E659 */
    runtime.glide.x=runtime.pointer_x=0xed;           /* 1E65C..1E662 */
    runtime.glide.y=runtime.pointer_y=0xab;
    set_pointer_input(runtime.pointer_x,runtime.pointer_y,0);
    if (p && p->sound) init_sound_drivers(p->sound);  /* 1E665 */
    init_hnm_descriptors();                           /* 1E668 */
    unsigned char *back=select_back_buffer(page);     /* 1E66B */
    clear_buffer(back);                               /* 1E66E */
    portrait_save_backdrop(back);                     /* 1E671 */
    return 1;
}

/* Port: 108F0 and 1001E for the tests and --palace, which skip the
   intro that sets the start location. */
void set_new_game_location(void)
{
    world.current_type = world.type;
    world.location = (uint16_t)site_offset(&world.sites[world.site - 1]);
    world.ticks = 2;
}

int state_init(void)
{
    if (!game_restart()) return 0;
    set_new_game_location();
    return 1;
}

/* 1B427. Four map cells share a byte, most significant pair first. */
static void assemble_image(SaveImage *image)
{
    memset(image->map, 0, MAP_PACKED);
    for (unsigned i = 0; i < MAP_BYTES; ++i)
        image->map[i / 4] |= (uint8_t)(((world_map[i] >> 4) & 3) << (6 - 2*(i & 3)));
    memcpy(image->history, story_history, HISTORY);
    memcpy(image->script, script_data, sizeof script_data);
    image->variables = world;
}

/* 1B473 restore_save_image, the reverse of 1B427. */
static void restore_image(const SaveImage *image)
{
    for (unsigned i = 0; i < MAP_BYTES; ++i) {
        unsigned bits = image->map[i / 4] >> (6 - 2*(i & 3));
        world_map[i] = (uint8_t)((world_map[i] & 0xcf) | ((bits & 3) << 4));
    }
    memcpy(story_history, image->history, HISTORY);
    memcpy(script_data, image->script, sizeof script_data);
    world = image->variables;
}

/* 1B4EA. The second header byte retains DH, the final run length. */
static size_t pack_save_rle(uint8_t *out, const uint8_t *image)
{
    size_t n = 4;
    unsigned run = 0;
    for (unsigned i = 0; i < IMAGE; i += run) {
        uint8_t value = image[i];
        run = 1;
        while (run < 255 && i + run < IMAGE && image[i + run] == value)
            ++run;
        if (value == 0xf7 || run >= 3) {
            out[n++] = 0xf7;
            out[n++] = (uint8_t)run;
        } else if (run == 2) {
            out[n++] = value;
        }
        out[n++] = value;
    }
    out[0] = 0xf7;
    out[1] = (uint8_t)run;
    put_word(out + 2, (unsigned)n);
    return n;
}

/* 1B4BB. Check the complete stream before replacing any live state. */
static int unpack_save_rle(uint8_t *image, const uint8_t *data, size_t n)
{
    if (n < 4 || word(data + 2) != n)
        return 0;
    size_t used = 0;
    for (size_t i = 4; i < n;) {
        unsigned run = 1;
        uint8_t value = data[i++];
        if (value == data[0]) {
            if (n - i < 2)
                return 0;
            run = data[i++];
            value = data[i++];
        }
        if (!run || run > IMAGE - used)
            return 0;
        memset(image + used, value, run);
        used += run;
    }
    return used == IMAGE;
}

int state_time(const char *path, uint16_t *ticks)
{
    FILE *file = path && ticks ? fopen(path, "rb") : NULL;
    if (!file)
        return 0;
    uint8_t buf[2];
    int ok = fread(buf, 1, 2, file) == 2;
    if (ok)
        *ticks = word(buf);
    fclose(file);
    return ok;
}

int state_save(const char *path)
{
    SaveImage image;
    uint8_t data[MAX_FILE];
    if (!ready || !world_map || !path)
        return 0;
    assemble_image(&image);
    put_word(data, world.ticks);
    size_t n = 2 + pack_save_rle(data + 2, (const uint8_t *)&image);
    return save_file_replace(path, data, n);
}

int state_load(const char *path)
{
    SaveImage image;
    uint8_t data[MAX_FILE];
    if (!ready || !world_map || !path)
        return 0;
    FILE *file = fopen(path, "rb");
    if (!file)
        return 0;
    size_t n = fread(data, 1, sizeof(data), file);
    int ok = fgetc(file) == EOF && !ferror(file);
    fclose(file);
    if (!ok || n < 6 || !unpack_save_rle((uint8_t *)&image, data + 2, n - 2))
        return 0;
    /* Reject invalid player coordinates before replacing the live world. */
    const World *saved = &image.variables;
    if (saved->mode == 0x80) {
        if (!saved->site || saved->site > 70 || saved->type > 48 || !saved->room ||
            saved->location != site_offset(&world.sites[saved->site - 1]))
            return 0;
    } else {
        const Site *home = site_at(saved->last_site);
        if (abs((int8_t)saved->mode) > 97 || !home || home == &world.retired_troop_site)
            return 0;
    }
    uint8_t view = world.current_view;     /* 1B3CD */
    restore_image(&image);                 /* 1B3ED */
    memset(session.anchors, 0xff, sizeof session.anchors); /* 1B3F1 */
    clear_timed_callbacks();               /* 1B3F4 1DA53, also clears sky_delay */
    ui.portrait_id = 0xffff;               /* 1B3F7 */
    reset_game_pause();                    /* 1B3FD */
    world.current_view = view;             /* 1B401 */
    /* 477A is outside the image and 1B3F1 leaves it, so a Continue
       after the load reads the scene byte of before. */
    session.defeat = 0;
    return 1;
}
