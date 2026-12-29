/* battle.c with entry points for simcall_probe.c. The live attack keeps
   its launch state in the DS:4856 record (next shot, salvo, origin,
   direction, explosion delay word, explosions, flash) and its projectiles
   in the 11h-byte moving sprite entries at 3CC0. */
#include "../src/battle.c"
#include "simcall.h"
#include <stddef.h>

_Static_assert(offsetof(Session, combat_active) == 0x473a - 0x46d6 &&
               offsetof(Session, battle_effect) == 0x485d - 0x46d6, "attack record");

enum { RECORD = 0x4856 - 0x46d6, ENTRY = 17 };

const uint8_t *call_attack_sheet(size_t *n)
{
    if (!sheet)
        sheet = sprite_select_sheet(43, &size, palette);
    detached = 0;
    *n = size;
    return sheet;
}

void call_attack_import(const uint8_t *list, unsigned n)
{
    const uint8_t *r = (const uint8_t *)&session + RECORD;
    next_shot = r[0];
    salvo = r[1];
    origin = r[2];
    direction = r[3];
    explosion_delay = (unsigned)(r[4] | r[5] << 8);
    explosions = r[6];
    flash = r[7];
    count = n;
    for (unsigned i = 0; i < n; ++i, list += ENTRY)
        objects[i] = (Projectile){ (int16_t)word(list), (int16_t)word(list + 2),
                                   (int16_t)word(list + 4), (int16_t)word(list + 6),
                                   (int8_t)list[10], (int8_t)list[11], list[13], list[14],
                                   word(list + 8) };
}

unsigned call_attack_export(uint8_t *list)
{
    uint8_t *r = (uint8_t *)&session + RECORD;
    r[0] = (uint8_t)next_shot;
    r[1] = (uint8_t)salvo;
    r[2] = (uint8_t)origin;
    r[3] = (uint8_t)direction;
    r[4] = (uint8_t)explosion_delay;
    r[5] = (uint8_t)(explosion_delay >> 8);
    r[6] = (uint8_t)explosions;
    r[7] = (uint8_t)flash;
    for (unsigned i = 0; i < count; ++i, list += ENTRY) {
        const Projectile *p = &objects[i];
        const int16_t v[] = { (int16_t)p->x, (int16_t)p->y, (int16_t)p->right,
                              (int16_t)p->bottom, (int16_t)p->id };
        memcpy(list, v, sizeof v);
        list[10] = (uint8_t)p->dx;
        list[11] = (uint8_t)p->dy;
        list[12] = 0;
        list[13] = (uint8_t)p->rx;
        list[14] = (uint8_t)p->ry;
        list[15] = list[16] = 0;
    }
    return count;
}

/* start_attack enters afresh, after 10B21 closed any earlier attack. */
int call_attack_fresh(void)
{
    return !sheet || world.battle_sprites[0] != backdrop || scene_rows != 137 || detached;
}

void call_launch(void) { launch(); }
int call_start_attack(void) { return start_attack(page, palette, 0); }
