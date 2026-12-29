#include "archive.h"
#include "flight.h"
#include "game.h"
#include "init.h"
#include "map.h"
#include "pointer.h"
#include "state.h"
#include "text.h"

#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

/* A single settlement, one stationary troop and no overlapping markers. */
static int prepare_map(int trace)
{
    unsigned commands[5];
    world.mode=128;
    world.site=1;
    world.location=0x100;
    for (int i=1;i<70;++i) world.sites[i].flags|=128;
    world.sites[0].flags=0;
    world.sites[0].latitude=0;
    world.sites[0].longitude=0;
    world.sites[0].first_troop=1;
    memset(world.troops,0,sizeof world.troops);
    world.troops[0]=(Troop){.id=1,.slot=1,.task=16,.location=0x100};
    ui.globe_longitude=ui.globe_latitude=0; /* 197C centre on site 1 */
    if (!map_strategy(page,palette,1,0,commands)) return 0;
    /* Recover the hit box independently of pointer_rectangle. */
    PanelBounds bounds={320,200,0,0};
    for (int y=0;y<152;++y)
        for (int x=0;x<320;++x)
            if (map_troop_at(x,y)) {
                if (x<bounds.left) bounds.left=(uint16_t)x;
                if (x>bounds.right) bounds.right=(uint16_t)x;
                if (y<bounds.top) bounds.top=(uint16_t)y;
                if (y>bounds.bottom) bounds.bottom=(uint16_t)y;
            }
    if (bounds.left>bounds.right) return 0;
    --bounds.left; ++bounds.right;
    --bounds.top; ++bounds.bottom;
    if (trace && !fwrite(&bounds,sizeof bounds,1,stdout)) return 0;
    session.cockpit_picker=1; /* 142F5 */
    if (!flight_panel(page,palette,FLIGHT_SELECT) || flight_pick(161,89)!=1) return 0;
    /* 1D48A marks the enabled command rows that 1DFFD visits. */
    for (int i=0;i<5;++i)
        if (trace && !fwrite(&ui.command_rows[i].flags,2,1,stdout)) return 0;
    return 1;
}

int main(int argc,char **argv)
{
    int trace=argc==2 && !strcmp(argv[1],"--trace");
#ifdef _WIN32
    if (trace && _setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) ||
        !state_init() || !text_init() || !prepare_map(trace)) return 1;
    for (int scene=0;scene<7;++scene) {
        world.current_view=scene==2 || scene==6 ? 255 : 0;
        world.book_enabled=scene==5;
        ui.book_clip_item.flags=scene==5 ? 128 : 0;
        int flags=scene==2 ? 128 : scene==3 || scene==4;
        ui.active_panel=flags ? destination_panel :
            scene==5 ? book_panel : scene==6 ? globe_panel : ui.room_panel;
        /* 1D72B and 1D795: the four left controls from DS:1C36.., the
           room's companion slots and the book clip. */
        static const int states[7]={0,0,3,0,0,2,1};
        for (int i=0;i<4;++i) {
            ui.hud_items[i].flags=panel_states[states[scene]][i].flags;
            ui.hud_items[i].sprite=panel_states[states[scene]][i].sprite;
        }
        int room=scene==0 || scene==1 || scene==3 || scene==4;
        for (int i=0;i<2;++i) ui.companion_slots[i].flags=room ? 128 : 0;
        for (int i=0;i<256;++i) {
            int x=(i*41)%320,y=(i*73)%200;
            for (int dy=-1;dy<=1;++dy)
                for (int dx=-1;dx<=1;++dx) {
                    if (!dx && !dy) continue;
                    int tx=-1,ty=-1;
                    int found=pointer_target(x,y,dx,dy,scene==1,flags,scene==3,&tx,&ty);
                    if (found && (tx<0 || tx>=320 || ty<0 || ty>=200)) return 1;
                    if (trace) {
                        int16_t result[2]={(int16_t)tx,(int16_t)ty};
                        if (!fwrite(result,sizeof result,1,stdout)) return 1;
                    }
                }
        }
    }
    int x=160,y=100;
    PointerMotion m={0};
    for (unsigned i=0;i<768;++i) {
        int dx=(int)(i/53%3)-1,dy=(int)(i/41%3)-1;
        pointer_move(&m,dx,dy,i*7+i/8,&x,&y);
        if (x<0 || y<0 || x>=320 || y>=200) return 1;
        if (trace) {
            int16_t result[7]={(int16_t)x,(int16_t)y,m.horizontal,m.vertical,m.carry_x,m.carry_y,m.tick};
            if (!fwrite(result,sizeof result,1,stdout)) return 1;
        }
    }
    flight_close();
    game_shutdown();
    text_close();
    archive_close();
    return 0;
}
