#include "location.h"
#include "archive.h"
#include "economy.h"
#include "room.h"
#include "sprite.h"
#include "state.h"
#include "timegame.h"
#include "travel.h"

#include <stdlib.h>
#include <string.h>

static int location_type(int id)
{
    if (id < 1 || id > 70 || !world.sites[id-1].region)
        return -1;
    return world.sites[id-1].type;
}

/* 13EFE. Several site types share a graph. Infer its extent from the
   next physical table, rather than assuming type order equals address order. */
int location_rooms(int id)
{
    int type = location_type(id);
    if (type < 0 || type > 48) return 0;
    int start = room_graphs[type], end = 0x13c4;
    if (start < 0x1225 || start >= end) return 0;
    for (int i = 0; i <= 48; ++i) {
        int p = room_graphs[i];
        if (p > start && p < end) end = p;
    }
    return (end - start)/5;
}

static int background(int number, uint8_t *screen, unsigned *palette)
{
    size_t size;
    uint8_t *data = archive_load(resource_name(number), &size);
    int ok = sprite_draw(data, size, 0, screen, palette, 0, 0);
    free(data);
    return ok;
}

/* 1388D sets 46DFh and, unless a fade toward the same bank is
   running, 46D6h to the current sky bank. */
static void outdoor_lighting(void)
{
    unsigned bank = game_sky();
    session.animate_sky = 1;
    if (session.sky_delay) {
        if (session.sky == bank) return;
        session.sky_delay = 48;
    }
    session.sky = (uint8_t)bank;
}

/* 138B4. Repeat the first four 40-pixel sky strips behind the scenery. */
int location_sky(uint8_t *screen, unsigned *palette, int desert)
{
    outdoor_lighting();                                  /* 1388D */
    if (!room_sky(palette, (int)game_sky(), desert)) return 0;
    size_t size;
    uint8_t *data = archive_load("SKY.HSQ", &size);
    if (!data) return 0;
    int ok = 1;
    for (int y = 0; y < 4 && ok; ++y)
        for (int x = 0; x < 320 && ok; x += 40)
            ok = sprite_draw(data, size, y, screen, palette, x, 20*y);
    free(data);
    return ok;
}

/* 1094A. The transparent dune crests overlap the fourth sky strip. */
int location_desert(uint8_t *screen, unsigned *palette)
{
    if (!location_sky(screen,palette,1)) return 0;
    size_t size;
    uint8_t *data=archive_load("INTDS.HSQ",&size);
    int ok=data && sprite_draw(data,size,0,screen,palette,0,60);
    free(data);
    return ok;
}

int location_draw(uint8_t *screen, unsigned *palette, int id, int room, int actor)
{
    if (!room) room = 1;
    if (!screen || !palette || room < 1 || room > location_rooms(id) ||
        actor < ROOM_BACKDROP || actor >= 16)
        return 0;
    int type = location_type(id);
    const RoomLink *link=room_link(type,room);
    if (!link) return 0;
    int scene=link->variant;
    int kind = (type >= 32) + (type >= 33) + (type >= 40) + (type >= 48);
    static const char *const layouts[] = {
        "SIET.SAL", "PALACE.SAL", "VILG.SAL", "HARK.SAL", "HARK.SAL"
    };
    memset(screen, 0, 320*152);
    if (room == 1) {
        /* 1380C and 13A06. Villages use their region as the SAL index. */
        int sheet = exteriors[kind];
        if (type == 33) {
            scene = world.sites[id-1].region;
            sheet += scene / 2 - 5;
        }
        if (!room_sky(palette, (int)game_sky(), 1) ||
            !background(sheet, screen, palette))
            return 0;
    } else if ((type == 32 && room == 5) || (type == 16 && room == 5)) {
        if (!location_sky(screen, palette, type == 32)) return 0;
    }
    if (!scene) return 0;
    int bank = (scene - 1) >> 4;
    const char *sheet = bank ? resource_name(0x13 + bank) : "PERS.HSQ";
    if (!room_draw_sal(layouts[kind], sheet, (scene-1) & 15, actor, screen, palette))
        return 0;
    /* 13A24..13A4F: room 1, the aircraft not lifting or landing (4731 FF),
       one available and neither 47A4 bit 0 nor the close-up's 80h. DOS
       has no cast test: load_portrait's redraw without a close-up keeps
       the aircraft, as DOS's page does. */
    if (room == 1 && world.site == id && session.aircraft_pose != 0xff &&
        !(session.room_flags & 0x81)) {
        int count = travel_available();
        if (count > 0) return room_park_aircraft(screen,palette,type,count);
    }
    return 1;
}

/* 147CE. The moving aircraft is still in stock until 14789.
   Exclude it and all aircraft assigned to troops from the parked row. */
int location_launch(uint8_t *screen,unsigned *palette,unsigned frame)
{
    const Site *origin=site_at(world.last_site);
    if (!screen || !palette || !origin || origin==&world.retired_troop_site || frame>32)
        return 0;
    int id=(int)(origin-world.sites)+1;
    /* 147E6..147E9 save the exterior once, then 14822 restores it
       before ORNYTK is drawn on every pose, starting at zero. */
    static uint8_t backdrop[320*200];
    if (!frame) {
        session.aircraft_pose=0xff;                  /* 147DE, 13A32 */
        session.aircraft_x=0;                       /* 137B8 */
        economy_equipment(origin,session.available_equipment);
        /* 13895..138A0 leaves a running sky fade in the DAC. */
        unsigned previous[256];
        int fading=session.animate_sky && session.sky_delay;
        int desert=room_desert_sky();
        if (fading) memcpy(previous,palette,sizeof previous);
        int ok=location_draw(backdrop,palette,id,1,ROOM_BACKDROP);
        session.aircraft_pose=0;                     /* 147EF */
        if (!ok) return 0;
        if (fading && desert==room_desert_sky())
            room_fade_sky(palette,previous,desert,1,1);
    }
    /* 14822 restores pixels only. Keep the DAC changes from 14885. */
    uint8_t page[320*200];
    memcpy(page,backdrop,sizeof page);
    int count=session.available_equipment[1];       /* 14863, 46FF */
    if (!room_launch_aircraft(page,palette,origin->type,count ? count-1 : 0,frame)) return 0;
    /* 1487B clips the view at the HUD. */
    memcpy(screen,page,320*152);
    if (session.sky_delay) step_sky_transition(); /* 14885 after 1487B */
    return 1;
}
