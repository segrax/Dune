/* map.c with entry points for uicall_probe.c: the detail map's marker
   table and moving sprite list in their DOS layout. */
#include "../src/map.c"
#include "uicall.h"

static uint8_t *onmap;
static size_t onmap_size;

const uint8_t *ui_onmap(size_t *n)
{
    if (!onmap)
        onmap = archive_load("ONMAP.HSQ", &onmap_size);
    *n = onmap_size;
    return onmap;
}

void ui_map_open(uint16_t lon, int lat)
{
    draw_order = next_map_sprite; /* 15A86 */
    centre_lon = lon;
    centre_lat = lat;
    map_sprite_count = 0;
    focus_sprite = -1;
    markers[0].site = 0;
}

void ui_map_close(void)
{
    draw_order = first_map_sprite; /* 15AF9 */
    map_sprite_count = 0;
    focus_sprite = -1;
    markers[0].site = 0;
}

void ui_set_marker(unsigned i, unsigned site, int x, unsigned y, unsigned view)
{
    markers[i] = (struct marker){ (uint16_t)site, (int16_t)x, (uint8_t)y, (uint8_t)view };
    markers[i + 1].site = 0;
}

size_t ui_markers(uint8_t *out)
{
    size_t n = 0;
    while (markers[n].site)
        ++n;
    memcpy(out, markers, (n + 1) * sizeof *markers);
    return (n + 1) * sizeof *markers;
}

/* The troop's own sequence, or its first frame as the focus ring. */
int ui_add_sprite(unsigned id, int x, int y, int focus)
{
    size_t size;
    const uint8_t *art = ui_onmap(&size);
    unsigned seq = troop_marker_animation(get_troop_record(id));
    const uint8_t *frames = seq ? marker_sequence(seq) : NULL;
    if (!art || !frames)
        return 0;
    MapSprite *m = focus ? spawn_moving_sprite(art, size, frames[0], x, y, id)
                         : spawn_sprite_sequence(art, size, frames, x, y, id);
    if (!m)
        return 0;
    if (focus) {
        m->flags |= SPRITE_FOCUS;
        focus_sprite = (int)(m - map_sprites);
    }
    return 1;
}

static uint8_t *put16(uint8_t *p, unsigned v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    return p + 2;
}

static unsigned pointer(const uint8_t *p)
{
    return p ? 0x1692u + (unsigned)(p - marker_data) : 0;
}

/* EXTRA more slots past the count: 1C58A leaves the last entry behind
   and 1C60B keeps a slot's frame pointers. */
size_t ui_sprite_list(uint8_t *out, unsigned extra)
{
    uint8_t *p = put16(out, map_sprite_count);
    for (unsigned i = 0; i < map_sprite_count + extra && i < MAP_SPRITES; ++i) {
        const MapSprite *m = &map_sprites[i];
        p = put16(p, (unsigned)m->left);
        p = put16(p, (unsigned)m->top);
        p = put16(p, (unsigned)m->right);
        p = put16(p, (unsigned)m->bottom);
        p = put16(p, m->sprite);
        p = put16(p, m->troop ? 0x8aau + (m->troop - 1) * 0x1bu : 0);
        *p++ = m->flags;
        p = put16(p, pointer(m->next));
        p = put16(p, pointer(m->start));
    }
    return (size_t)(p - out);
}

uint16_t ui_focus_entry(void)
{
    return (uint16_t)(0x3cc0 + 0x11 * focus_sprite);
}
