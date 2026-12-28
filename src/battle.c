#include "battle.h"
#include "game.h"
#include "combat.h"
#include "timegame.h"

#include "panel.h"
#include "archive.h"
#include "init.h"
#include "sprite.h"
#include "state.h"
#include "travel.h"
#include <stdlib.h>
#include <string.h>

/* ATTACK.HSQ. Records at DS:3CC0 have a bounding rectangle, sprite,
   signed velocity and a pair of fractional remainders. */
typedef struct {
    int x,y,right,bottom,dx,dy,rx,ry;
    unsigned id;
} Projectile;

static Projectile objects[48];
static uint8_t background[64000];
static const uint8_t *sheet;
static size_t size;
static unsigned count, remainder, backdrop, next_shot, salvo, direction, origin;
static unsigned explosion_delay, explosions, flash;
static unsigned scene_rows;
static uint8_t sky[28*3];
static unsigned event,wait;
static PanelBounds damage;
static int dirty;
/* Port: the montage and detached render surfaces run on their own
   clocks. They must not advance the live campaign's random streams. */
static int detached;
static uint16_t word_seed, masked_seed, cycle;

static unsigned sample(uint16_t *seed,unsigned multiplier)
{
    unsigned product=*seed*multiplier;
    *seed=(uint16_t)(product+1);
    return ((product>>8)&0xff00)|(*seed>>8);
}

static unsigned attack_random(void)
{
    return detached ? sample(&word_seed,0xcbd1) : random_word();
}

/* 1C661 and 1C6AD. Keep the union of every old and new bounding box
   until the next native presentation. */
static void invalidate_projectile(const Projectile *p)
{
    int left=p->x<0 ? 0 : p->x,top=p->y<0 ? 0 : p->y;
    int right=p->right>320 ? 320 : p->right;
    int bottom=p->bottom>(int)scene_rows ? (int)scene_rows : p->bottom;
    if (right<=left || bottom<=top) return;
    if (!dirty || left<damage.left) damage.left=(uint16_t)left;
    if (!dirty || top<damage.top) damage.top=(uint16_t)top;
    if (!dirty || right>damage.right) damage.right=(uint16_t)right;
    if (!dirty || bottom>damage.bottom) damage.bottom=(uint16_t)bottom;
    dirty=1;
}


static unsigned word(const uint8_t *p)
{
    return p[0]+p[1]*256u;
}

void battle_close(void)
{
    remove_timed_callback(TIMED_ATTACK); /* 10B2D */
    sprite_release_sheet(43); /* 10B24. Map draws select slot 37 again. */
    sheet=NULL;
    /* 10B21. The map has its own sprite list, so an active map
       survives cancellation of the three-tick attack animation. */
    if (ui.opening || !(world.current_view&128)) count=0;
    dirty=0;
    remainder=next_shot=salvo=flash=0;
    explosion_delay=explosions=wait=0;
    event=20;
}

static unsigned rotate(unsigned n)
{
    unsigned bits=detached ? cycle : world.combat_cycle;
    cycle=(uint16_t)((bits<<n)|(bits>>(16-n)));
    if (!detached) world.combat_cycle=cycle;
    return cycle & ((1u<<n)-1);
}

static const uint8_t *part(unsigned id,unsigned length)
{
    if (size<2) return NULL;
    unsigned table=word(sheet);
    if (table+2*id+2>size) return NULL;
    unsigned pos=table+word(sheet+table+2*id);
    return pos+length<=size ? sheet+pos : NULL;
}

static void spawn(unsigned id,int x,int y,int dx,int dy)
{
    const uint8_t *p=part(id,4);
    if (!p || count>=sizeof objects/sizeof *objects) return;
    /* 1C202, 1C60B. Subsequent animation IDs leave the extents alone. */
    int width=word(p)&0xfff,height=p[2];
    x-=width/2;
    y-=height/2;
    objects[count++]=(Projectile){x,y,x+width,y+height,dx,dy,0,0,id};
    invalidate_projectile(&objects[count-1]);
}

/* 10C3B. A burst uses the same origin and direction for up to eight
   projectiles. During a direct assault only the four fast paths fire. */
static void launch(void)
{
    if (!salvo) {
        unsigned bits=detached ? cycle : world.combat_cycle;
        if (!(bits&3)) {
            flash=(bits&12) ? 11 : 17;
            if (!detached) session.battle_effect=(uint8_t)flash;
        }
        unsigned r=attack_random();
        if (detached ? event<20 : session.combat_active) r&=~16u;
        origin=r&255; /* 10C76 keeps the whole low byte at 4858 */
        direction=r>>8;
        salvo=1+(detached ? sample(&masked_seed,0xe56d)&7 : random_masked(7));
        if (salvo>4) direction|=64;
    }
    --salvo;
    const uint8_t *start=attack_origins+(origin&12);
    int x=word(start), y=word(start+2);
    if (!(origin&16)) {
        unsigned path=direction&6;
        const uint8_t *d=attack_paths+path;
        spawn(4+2*path,x,y,(int8_t)d[0],(int8_t)d[1]);
    } else {
        int angle=direction&63, dx,dy;
        if ((direction&64) && rotate(1)) {
            angle+=(direction&128) ? -10 : 10;
            if (angle<0 || angle>63) {
                angle=angle<0 ? 0 : 63;
                direction^=128;
            }
            direction=(direction&192)+angle;
        }
        travel_vector((uint8_t)(angle-32),&dx,&dy);
        spawn(20,x,y,dx,dy);
    }
    next_shot=8;
}

static int fractional(int speed,int *fraction)
{
    int step=abs(speed)+*fraction;
    *fraction=step&31;
    return speed<0 ? -(step>>5) : step>>5;
}

/* 10D0D calls DNVGA 08E2 on either peak. Other ticks use 09D7,
   adding the signed difference divided by the remaining frame count. */
static void illuminate(void)
{
    flash=(uint8_t)(flash-1);
    if (!detached) session.battle_effect=(uint8_t)flash;
    if ((int8_t)world.contact_mode>0 || flash>16) return; /* 10B4B */
    const uint8_t *rgb=part(flash==16 ? 55 : flash==10 ? 54 : 53,90);
    if (!rgb) return;
    rgb+=6;
    if (flash==16 || flash==10) memcpy(sky,rgb,sizeof sky);
    else {
        int steps=flash ? (int)flash : 1;
        for (size_t k=0;k<sizeof sky;++k)
            sky[k]=(uint8_t)(sky[k]+(rgb[k]-sky[k])/steps);
    }
}

/* 10B45, called once every three 200 Hz ticks. */
static void advance(void)
{
    illuminate();
    if (session.phrase_shown || session.display_flags) return; /* 10B5F */
    if (explosion_delay) --explosion_delay;
    else if (!explosions) {
        unsigned r=attack_random();
        explosions=r&127;
        explosion_delay=r>>8;
    } else {
        --explosions;
        unsigned r=attack_random();
        int y=r&127, x=(r>>8)+((r&128)<<1);
        if (y>=48 && y<96 && x<320) spawn(28+(y&7),x,y,0,0);
    }
    if (next_shot) --next_shot;
    else launch();
    /* 1C58A compacts the array immediately. 10C35 then moves on to
       the next slot, leaving the shifted projectile for the next tick. */
    unsigned iterations=count;
    for (unsigned i=0;i<iterations;++i) {
        Projectile p=objects[i];
        if (i<count) invalidate_projectile(&p);
        if (p.id>=28) {
            if (++p.id>45) goto remove;
        } else if (p.id>=20) {
            p.id=20+rotate(3);
            p.x+=fractional(p.dx,&p.rx);
            p.y+=fractional(p.dy,&p.ry);
        } else {
            p.id=(p.id&~3u)+rotate(2);
            p.x+=p.dx;
            p.y+=p.dy;
        }
        p.right+=p.x-objects[i].x;
        p.bottom+=p.y-objects[i].y;
        if (i<count) invalidate_projectile(&p);
        if ((unsigned)p.x<320 && p.right>=0 && p.bottom>=0) {
            objects[i]=p;
            continue;
        }
remove:
        if (i<count) {
            --count;
            memmove(objects+i,objects+i+1,(count-i)*sizeof *objects);
        }
    }
}

static int paint(uint8_t *screen,unsigned *pal)
{
    /* Preserve the panel and its overhanging clock during animation. */
    unsigned work[256]={0};
    if (dirty) {
        if (!restore_clip_from_backdrop(screen,background,&damage)) return 0;
        for (unsigned i=0;i<count;++i) {
            const Projectile *p=&objects[i];
            if (p->right<=damage.left || p->bottom<=damage.top ||
                p->x>=damage.right || p->y>=damage.bottom) continue;
            if (!sprite_draw_clipped(sheet,size,p->id,screen,work,p->x,p->y,
                                     damage.left,damage.top,damage.right,damage.bottom)) return 0;
        }
        dirty=0;
    }
    for (int i=0;i<28;++i) {
        const uint8_t *p=sky+3*i;
        unsigned rgb=(p[0]<<16)|(p[1]<<8)|p[2];
        pal[128+i]=(rgb<<2)|((rgb>>4)&0x030303);
    }
    return 1;
}

/* 10B45. The live page takes the ordinary DC66 callback. Port:
   montage and offscreen pages supply their own elapsed ticks. */
static void attack_callback(void)
{
    if (!sheet) return;
    advance();
    paint(page,palette);
}

/* 10ACD */
static int start_attack(uint8_t *screen,unsigned *pal,int intro)
{
    if (!screen || !pal) return 0;
    unsigned site=world.battle_sprites[0];
    if (site<47 || site>52) return 0;
    int independent=intro || screen!=page;
    if (intro || !sheet || site!=backdrop || scene_rows!=137 || detached!=independent) {
        battle_close();
        count=0;
        scene_rows=intro ? 152 : 137;
        sheet=sprite_select_sheet(43,&size,pal); /* 10AD3 */
        if (!sheet) return 0;
        backdrop=site;
        detached=independent;
        if (detached) {
            cycle=world.combat_cycle;
            word_seed=random_word_state();
            masked_seed=random_masked_state();
        }
        const uint8_t *base=part(53,90);
        if (!base) return 0;
        memcpy(sky,base+6,sizeof sky);
    }
    memset(background,0,sizeof background);
    /* 10AE9..10AF2. Rectangles 1582, 158A end at 81 and 134. */
    if (!sprite_tile(sheet,size,2,background,pal,0,0,320,81) ||
        !sprite_tile(sheet,size,3,background,pal,0,81,320,134)) return 0;
    for (unsigned i=0;i<sizeof world.battle_sprites;i+=6)
        if (!sprite_draw(sheet,size,word(world.battle_sprites+i),background,pal,
                         word(world.battle_sprites+i+2),word(world.battle_sprites+i+4))) return 0;
    if (!restore_view_from_backdrop(screen,background)) return 0;
    reset_secondary_clip_rect(&damage); /* 10AFB */
    if (!detached) {
        /* 10AFE clears the launch record at 4856 on every live entry,
           including a redraw of the attack already showing. */
        next_shot=salvo=origin=direction=explosions=flash=0;
        explosion_delay=0;
        session.battle_effect=0;
    }
    if (!intro && screen==page) {
        remove_timed_callback(TIMED_ATTACK); /* 10B0D */
        if (!add_timed_callback(3,TIMED_ATTACK,attack_callback)) return 0;
    }
    damage.bottom=(uint16_t)scene_rows;
    dirty=1;
    return paint(screen,pal);
}

int battle_draw(uint8_t *screen,unsigned *pal)
{
    return start_attack(screen,pal,0);
}

/* 1C43E restore_view_from_backdrop in an attack: the view as 10B19
   save_scene_backdrop kept it, sprites drawn and no projectiles. */
int battle_backdrop(uint8_t *screen)
{
    if (!screen || !sheet) return 0;
    if (scene_rows==152) return restore_view_from_backdrop(screen,background);
    PanelBounds clip={0,0,320,(uint16_t)scene_rows};
    return restore_clip_from_backdrop(screen,background,&clip);
}

int battle_intro(uint8_t *screen,unsigned *pal)
{
    return start_attack(screen,pal,1);
}

static void begin_flash(void)
{
    if (detached) {
        unsigned r=combat_flash_draw(event);
        flash=(r&1) ? 17 : 11;
        wait=(40+(r>>8))*5;
        return;
    }
    wait=combat_flash()*5; /* 1738B */
    flash=session.battle_effect;
}

int battle_begin(void)
{
    if (!sheet || (!detached && !session.combat_active)) return 0;
    remainder=0;
    event=0;
    begin_flash();
    return 1;
}

int battle_tick(unsigned delta_ms,uint8_t *screen,unsigned *pal)
{
    if (!sheet || !screen || !pal) return -1;
    if (delta_ms>6000) delta_ms=6000;
    while (delta_ms) {
        unsigned step=15-remainder;
        if (step>delta_ms) step=delta_ms;
        if (event<20 && step>wait) step=wait;
        delta_ms-=step;
        remainder+=step;
        if (event<20 && screen==page && timed_callback_installed(TIMED_ATTACK)) {
            time_callbacks_tick(remainder/5);
            remainder%=5;
        } else if (remainder==15) {
            advance();
            remainder=0;
        }
        if (event<20) {
            wait-=step;
            if (!wait) {
                if (++event==20) break;
                begin_flash();
            }
        }
    }
    return paint(screen,pal) ? event<20 : -1;
}
