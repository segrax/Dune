#include "map.h"
#include "portrait.h"
#include "archive.h"
#include "combat.h"
#include "economy.h"
#include "sprite.h"
#include "init.h"
#include "messages.h"
#include "timegame.h"
#include "state.h"
#include "dos_fixture.h"
#include "text.h"
#include "hud.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static uint8_t screen[64000];
static unsigned int palette[256];

/* 1D9D2 steps 16B34 (every 15 ticks of 5 ms) before the map presents
   what it moved, as the window does. */
static int step_map(uint8_t *page,unsigned *pal,unsigned ms)
{
    static unsigned remainder;
    remainder+=ms;
    time_callbacks_tick(remainder/5);
    remainder%=5;
    return map_tick(page,pal,ms);
}

/* A selected site does not move the detail centre (197C, 197E), so the
   fixture puts it on the site first, as 15B55 would. */
static void centre_on(int id)
{
    if (id<1 || id>70) return;
    ui.globe_longitude=world.sites[id-1].longitude;
    ui.globe_latitude=world.sites[id-1].latitude;
}

static int strategy(uint8_t *page,unsigned *pal,int id,int overlay,unsigned commands[5])
{
    centre_on(id);
    return map_strategy(page,pal,id,overlay,commands);
}

static int draw(uint8_t *page,unsigned *pal,int id)
{
    centre_on(id);
    return map_draw(page,pal,id);
}

static int map_colours(void)
{
    return !palette[0] && palette[12]==0xe30000 && !palette[16] &&
           palette[20]==0xfbe76d && palette[26]==0xe36128 &&
           palette[31]==0x49003c && palette[226]==0x450000 &&
           palette[234]==0xcb6920 && palette[255]==0xffffff;
}

/* Binary input for tools/check_map.py. Run the room signal and the
   selected troop animation with deterministic backgrounds. */
/* 15C76 with the count tests of 17E97 and 17EB8. */
static int equipment_at(const uint8_t assigned[7],int x,int y)
{
    int i=map_carried_column(x,y);
    if (i>=0) return i;
    i=map_stored_column(x,y);
    return i>=0 && !assigned[i] ? i : -1;
}

/* 17CBB with 17CF1's panels over the given gear and stock. */
static int equipment(uint8_t *page,unsigned *pal,unsigned id,const uint8_t assigned[7],const uint8_t stock[7])
{
    memcpy(session.assigned_gear,assigned,7);
    memcpy(session.available_equipment,stock,7);
    if (!map_equipment(page,pal,id,"")) return 0;
    position_equipment_panels();
    ui.caption.flags=0;
    return show_equipment_inventory(page,pal);
}

static int trace(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    const char *names[]={"DNVGA.HSQ","ONMAP.HSQ"};
    for (int i=0;i<2;++i) {
        size_t size;
        uint8_t *p=archive_load(names[i],&size);
        if (!p || size>65535) return 1;
        putchar((int)(size&255));
        putchar((int)(size>>8));
        fwrite(p,1,size,stdout);
        free(p);
    }
    world.stage=21;
    world.story_flags|=1;
    world.current_view=0;
    time_location_message(0xf08,(uint16_t)site_offset(&world.sites[12]));
    runtime.message_time=0;
    static unsigned pixels[320*152];
    for (unsigned age=50;age<450;++age) {
        DialogueLine line;
        runtime.ticks=age;
        if (message_poll(&line)) return 1;
        for (unsigned i=0;i<320*152;++i) pixels[i]=i&255;
        message_mosaic(pixels);
        for (unsigned i=0;i<320*152;++i) screen[i]=(uint8_t)pixels[i];
        fwrite(screen,1,320*152,stdout);
    }
    for (int i=0;i<70;++i) world.sites[i].first_troop=0;
    memset(world.troops,0,sizeof world.troops);
    world.sites[12].first_troop=1;
    world.troops[0].id=1;
    world.troops[0].slot=1;
    world.troops[0].task=16;
    world.troops[0].gear=128;
    world.troops[0].location=(uint16_t)site_offset(&world.sites[12]);
    world.troops[0].latitude=world.sites[12].latitude;
    world.troops[0].longitude=world.sites[12].longitude;
    unsigned menu[5];
    const uint8_t *at=state_address(0x1672);
    int x=160+(int8_t)at[0],y=76+(int8_t)at[1];
    putchar(x);
    putchar(y);
    for (int distant=1;distant>=0;--distant) {
        world.telepathy_range=distant ? 2 : 65535;
        if (map_troop_in_range(1)==distant || !strategy(screen,palette,13,0,menu)) return 1;
        fwrite(screen,1,320*152,stdout);
        if (!map_focus_at(screen,palette,x,y)) return 1;
        for (int tick=0;tick<=16;++tick) {
            if (tick && !step_map(screen,palette,75)) return 1;
            fwrite(screen,1,320*152,stdout);
        }
    }
    uint8_t assigned[7]={1,0,1,0,0,0,1},stock[7]={2,1,1,3,12,1,1};
    if (!equipment(screen,palette,1,assigned,stock)) return 1;
    fwrite(screen,1,320*152,stdout);
    for (int i=0;i<320*152;++i) screen[i]=(uint8_t)(1+equipment_at(assigned,i%320,i/320));
    fwrite(screen,1,320*152,stdout);
    for (int closing=0;closing<2;++closing) {
        for (unsigned ms=0;ms<REPORT_DURATION;ms+=REPORT_STEP_MS) {
            const uint8_t *frame=map_report_frame(ms,closing);
            if (!frame) return 1;
            fwrite(frame,1,320*152,stdout);
        }
        if (map_report_frame(REPORT_DURATION,closing)) return 1;
    }
    fwrite(latitude,1,sizeof latitude,stdout);
    putchar((int)(world_map_size&255));
    putchar((int)(world_map_size>>8));
    fwrite(world_map,1,world_map_size,stdout);
    const uint16_t meridians[]={0,1,65535,32768,47271};
    const int parallels[]={0,18,-18,55,-55,68,-68,75,-75};
    for (int i=0;i<5;++i)
        for (int j=0;j<9;++j) {
            memset(screen,0,sizeof screen);
            map_terrain(screen,meridians[i],parallels[j]);
            fwrite(screen,1,320*152,stdout);
        }
    size_t size;
    uint8_t *art=archive_load("ONMAP.HSQ",&size);
    if (!art) return 1;
    for (size_t k=0;k<world_map_size;++k)
        world_map[k]=(uint8_t)(k%13<2 || k%23==4 ? 16 : 0);
    for (int i=0;i<5;++i)
        for (int j=0;j<9;++j) {
            memset(screen,0,sizeof screen);
            if (!map_vegetation(screen,palette,art,size,meridians[i],parallels[j])) return 1;
            fwrite(screen,1,320*152,stdout);
        }
    free(art);
    if (!strategy(screen,palette,1,0,menu)) return 1;
    fwrite(screen,1,320*152,stdout);
    unsigned rows[5];
    if (open_map_site_menu(screen,palette,map_pick(160,76),rows)<1) return 1;
    int height=0;
    while (height<144 && screen[(76+height/2)*320+175]==248) height+=2;
    putchar(height);
    for (int closing=0;closing<2;++closing) {
        if (closing) close_site_popup(screen);
        for (int step=0;step<15;++step) {
            const uint8_t *frame=map_popup_frame();
            if (!frame) return 1;
            fwrite(frame,1,320*152,stdout);
            step_map(screen,palette,15);
        }
        if (map_popup_frame()) return 1;
    }
    /* Route through both sides of the longitude seam and the clip frame. */
    session.route_count=3;
    for (int i=0;i<3;++i) session.route[i]=(uint16_t)site_offset(&world.sites[i+1]);
    for (int n=0;n<96;++n) {
        world.sites[0].longitude=(uint16_t)(n*1777);
        world.sites[0].latitude=0;
        world.troops[2].longitude=(uint16_t)(n*733);
        world.troops[2].latitude=(int16_t)(n%41-20);
        for (int i=1;i<=3;++i) {
            Site *p=&world.sites[i];
            p->longitude=(uint16_t)(n*733+(n%4==0 ? 0 : i*17129));
            p->latitude=(int16_t)(n%4==1 ? n%41-20 : (n+i*13)%51-25);
        }
        memset(screen,0,sizeof screen);
        map_route(screen,1,3);
        fwrite(screen,1,320*152,stdout);
    }
    return ferror(stdout)!=0;
}

/* Feed the same sheet resources, troop and location to DOS 17A6A. */
static int trace_reports(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    const char *files[]={"DNVGA.HSQ","HARK.HSQ","FRM1.HSQ","FRM2.HSQ","FRM3.HSQ"};
    for (unsigned i=0;i<sizeof files/sizeof *files;++i) {
        size_t n;
        uint8_t *data=archive_load(files[i],&n);
        if (!data || n>65535) return 1;
        uint16_t length=(uint16_t)n;
        fwrite(&length,2,1,stdout);
        fwrite(data,1,n,stdout);
        free(data);
    }
    /* Only the type 5 synchronization cues are needed by the DOS timer. */
    size_t size;
    uint8_t *clip=archive_load("PO\\PO001I.VOC",&size);
    if (!clip || size<97 || clip[26]!=5) {
        free(clip);
        return 1;
    }
    fwrite(clip+32,1,65,stdout);
    free(clip);
    /* No map markers. 179EE leaves rect 18E9 where it was, which starts
       at (5,5). The DOS fixture enters at 17A6A with the face at row 84,
       so read the native face from four rows below the panel's top. */
    for (unsigned id=1;id<=67;++id) {
        Site *site=&world.sites[0];
        Troop *unit=&world.troops[id-1];
        unit->id=(uint8_t)id;
        unit->location=(uint16_t)site_offset(site);
        for (int test=0;test<6;++test) {
            unit->task=test ? 0x22 : 2;
            site->type=test<3 ? 39 : 40;
            site->flags=(uint8_t[]){2,0,2,0,8,10}[test];
            if (!map_chief_report(screen,palette,id,"",0,0)) return 1;
            fwrite(unit,1,sizeof *unit,stdout);
            fwrite(site,1,sizeof *site,stdout);
            putchar(ui.portrait_id);
            for (int j=0;j<59;++j) fwrite(screen+(map_report_top()+4+j)*320+10,1,59,stdout);
            for (int i=0;i<256;++i)
                for (int shift=18;shift>=2;shift-=8)
                    putchar((palette[i]>>shift)&63);
            /* One voiced example per sheet, plus the next appearance
               on FRM2 and FRM3. Use the map path including later crops. */
            if ((id<=5 && test==0) || (id==1 && test==2)) {
                if (!game_init(42) || !map_chief_report(screen,palette,id,"",1,0)) return 1;
                for (unsigned step=0;step<65;++step) {
                    time_callbacks_tick(step ? 8 : 0); /* 40 ms of CE7A */
                    map_chief_step(screen,palette);
                    uint16_t seed=random_masked_state();
                    fwrite(&seed,2,1,stdout);
                    for (int j=0;j<59;++j) fwrite(screen+(map_report_top()+4+j)*320+10,1,59,stdout);
                }
            }
        }
    }
    return ferror(stdout);
}

static int resource(const char *name)
{
    size_t n;
    uint8_t *data=archive_load(name,&n);
    if (!data || n>65535) { free(data); return 0; }
    uint16_t length=(uint16_t)n;
    fwrite(&length,2,1,stdout);
    fwrite(data,1,n,stdout);
    free(data);
    return 1;
}

/* 15584 takes the pending mask only when an overview is drawn. Exercise
   both kinds of overview, varying occupancy independently of visibility. */
static int liberation_trace(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!resource("MAP2.HSQ") || world_map_size!=0xc5f9) return 1;
    const World initial=world;
    unsigned commands[5];
    for (unsigned n=0;n<28;++n) {
        world=initial;
        unsigned region=1+n%12;
        for (int i=0;i<70;++i) {
            Site *site=&world.sites[i];
            if (site->type>=40) site->flags|=8;
            if (n==27) site->map_region=0;
        }
        if (n<24) {
            /* Put the last, hidden fort at the end of the site table. */
            Site *fort=&world.sites[69];
            fort->region=(uint8_t)region;
            fort->type=40;
            fort->flags=(uint8_t)(n<12 ? 128 : 136);
            world.liberation_mask=(uint16_t)(1u<<(region-1));
        } else {
            static const uint16_t masks[]={0,0xf000,0xffff,0x40};
            world.liberation_mask=masks[n-24];
        }
        for (size_t i=0;i<world_map_size;++i)
            world_map[i]=(uint8_t)((world_map[i]&0xcf) | (((i+n)&3)<<4));
        fwrite(&world,1,sizeof world,stdout);
        fwrite(world_map,1,world_map_size,stdout);
        uint16_t pending=world.liberation_mask;
        if (!strategy(screen,palette,1,0,commands) || world.liberation_mask!=pending ||
            !strategy(screen,palette,1,1+(n&1),commands) || world.liberation_mask)
            return 1;
        fwrite(&world,1,sizeof world,stdout);
        fwrite(world_map,1,world_map_size,stdout);
    }
    return ferror(stdout);
}

static int summaries(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!resource("DNVGA.HSQ") || !resource("ONMAP.HSQ") ||
        !resource("DNCHAR.BIN") || !resource("DNCHAR2.BIN")) return 1;
    for (int j=0;j<70;++j) world.sites[j].first_troop=0;
    memset(world.troops,0,sizeof world.troops);
    Site *site=&world.sites[12];
    site->first_troop=1;
    Troop *t=world.troops;
    t->id=1;
    t->slot=1;
    t->task=16;
    t->population=153;
    t->location=(uint16_t)site_offset(site);
    t->latitude=site->latitude;
    t->longitude=site->longitude;
    world.telepathy_range=65535;
    unsigned menu[5];
    if (!strategy(screen,palette,13,0,menu)) return 1;
    int left=320,top=152;
    for (int y=4;y<148;++y) for (int x=4;x<316;++x)
        if (map_troop_at(x,y)==1) {
            if (x<=left) left=x-1;
            if (y<=top) top=y-1;
        }
    if (left>=320 || top>=152) return 1;
    fwrite(reciprocal,sizeof reciprocal,1,stdout);
    putchar(left);
    putchar(top);
    static const unsigned tasks[]={0,1,2,4,6,8,16,32,34,64,0,0};
    for (unsigned lang=0;lang<7;++lang) {
        char name[24];
        sprintf(name,"COMMAND%u.HSQ",lang+1);
        if (!text_language(lang) || !resource(name)) return 1;
        for (unsigned i=0;i<sizeof tasks/sizeof *tasks;++i) {
            t->task=(uint8_t)tasks[i];
            t->gear=(uint8_t)(i*22);
            t->progress=i==10 ? 2 : i==11 ? 0 : 1;
            fwrite(&world,1,sizeof world,stdout);
            memset(screen,37,sizeof screen);
            if (!map_summary(screen,palette,1)) return 1;
            fwrite(screen,1,64000,stdout);
            if (map_summary(screen,palette,1) || map_summary_troop()) return 1;
        }
    }
    return ferror(stdout);
}

/* 15C03. Give the DOS mouse handler the same marker and sampled
   spice pixels. Check the whole 170-wide strip, including its border. */
static void write_legend(void)
{
    for (int j=97;j<108;++j)
        fwrite(screen+(world.overview_y+j)*320+world.overview_x,1,170,stdout);
}

/* 15944, 1599F, 159C1. Exercise release with and without movement,
   hitting every clamp and dropping the pointer into the command panel. */
static int overview_drag_trace(void)
{
    static const uint16_t events[][3]={
        {1,85,16},{0,85,16},
        {1,170,21},{2,1,1},{2,3,4},{2,319,151},{2,315,144},
        {2,200,144},{2,200,152},
        {1,150,18},{2,175,18},{2,150,18},{0,150,18},
        {1,150,17},{2,172,18},{0,172,18}
    };
    world.overview_x=75;
    world.overview_y=15;
    unsigned commands[5];
    if (!strategy(screen,palette,13,1,commands)) return 0;
    if (map_overview_press(75,18) || map_overview_press(85,22) ||
        map_overview_press(84,21)!=OVERVIEW_CLOSE || map_summary(screen,palette,1))
        return 0;
    putchar(sizeof events/sizeof *events);
    for (unsigned i=0;i<sizeof events/sizeof *events;++i) {
        int kind=events[i][0],x=events[i][1],y=events[i][2];
        if (kind==1) {
            world.overview_x=75;
            world.overview_y=15;
            if (!strategy(screen,palette,13,1,commands)) return 0;
            /* 1554A zooms the reopened inset synchronously before the
               press; check_map.py starts from the finished page. */
            map_inset_zoom_tick((unsigned)-1);
            if (map_popup_frame()) return 0;
        }
        putchar(kind);
        uint16_t point[]={(uint16_t)x,(uint16_t)y};
        fwrite(point,1,sizeof point,stdout);
        if (kind==1) fwrite(screen,1,320*152,stdout);
        int result=kind==1 ? map_overview_press(x,y) :
                   kind==2 ? map_overview_move(x,y) : map_overview_release();
        const uint8_t *outline=map_popup_frame();
        putchar(result);
        putchar(world.overview_x);
        putchar(world.overview_y);
        putchar(outline!=NULL);
        fwrite(outline ? outline : screen,1,320*152,stdout);
        if (result==OVERVIEW_MOVED) {
            int left=world.overview_x,top=world.overview_y;
            if (!strategy(screen,palette,13,1,commands) ||
                !map_overview_legend_at(left+20,top+101) ||
                map_overview_press(left+5,top+4)!=OVERVIEW_CLOSE) return 0;
        }
    }
    return !map_overview_release();
}

static int overview_trace(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!resource("DNVGA.HSQ") || !resource("ONMAP.HSQ") ||
        !resource("DNCHAR.BIN") || !resource("DNCHAR2.BIN")) return 1;
    for (unsigned lang=0;lang<7;++lang) {
        char name[24];
        sprintf(name,"COMMAND%u.HSQ",lang+1);
        if (!text_language(lang) || !resource(name)) return 1;
        for (int mode=1;mode<=2;++mode) for (int test=0;test<6;++test) {
            if (!state_init()) return 1;
            unsigned id=test==0 ? 1 : 13;
            Site *site=&world.sites[id-1];
            for (int i=0;i<70;++i) world.sites[i].flags|=128;
            site->flags=64;
            site->latitude=1;
            site->first_troop=0;
            if (test==2) site->type=33;
            if (test==5) site->type=40;
            memset(world.troops,0,sizeof world.troops);
            if (test>=3) {
                static const uint8_t jobs[]={0,2,4,8,128,64,71,75};
                site->first_troop=1;
                for (unsigned j=0;j<8;++j) {
                    Troop *t=&world.troops[j];
                    t->id=(uint8_t)(j+1);
                    t->next=j<4 ? (uint8_t)(j+2) : 0;
                    t->task=jobs[j];
                    t->slot=(uint8_t)(j+1);
                    t->location=(uint16_t)(j<6 ? site_offset(site) : 0x100);
                    if (test==4) t->destination=(uint16_t)site_offset(site);
                    if (test==5 && j!=3) t->task|=128;
                    t->longitude=site->longitude;
                    t->latitude=site->latitude;
                }
            }
            int x=25+test*20, y=8+test*5;
            world.overview_x=(uint16_t)x;
            world.overview_y=(uint16_t)y;
            unsigned commands[5];
            /* Enter the map with 46EB clear, then open the inset centred
               on the site (153F1, 1541F) as check_map.py's A5C0 assumes.
               The zoom of 1554A only touches the front buffer. */
            if (!strategy(screen,palette,id,0,commands) ||
                !strategy(screen,palette,id,mode,commands)) return 1;
            map_inset_zoom_tick((unsigned)-1);
            putchar(id);
            putchar(x);
            putchar(y);
            fwrite(&world,1,sizeof world,stdout);
            write_legend();
            static const uint8_t moves[][2]={{85,51},{93,51},{94,51},{100,100},{80,20},{80,21},{85,51},{2,2}};
            for (unsigned k=0;k<sizeof moves/sizeof *moves;++k) {
                int px=x+moves[k][0],py=y+moves[k][1];
                if (moves[k][1]<97) screen[py*320+px]=(uint8_t)(k==4 ? 80 : k==5 ? 95 : 112);
                putchar(moves[k][0]);
                putchar(moves[k][1]);
                putchar(screen[py*320+px]);
                if (!!map_overview_legend_at(px,py)!=(k==3)) return 1;
                check_map_instructions_and_inset(screen,palette,px,py);
                write_legend();
            }
        }
    }
    if (!overview_drag_trace()) return 1;
    return ferror(stdout);
}

/* 1881F, 18824, 18829 and 1882E through 18831. For each map arrow with
   and without the strategy inset, write whether the inset alone is
   redrawn and how far the detail centre moved. */
static int arrow_trace(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    unsigned commands[5];
    for (int inset=0;inset<2;++inset) for (int d=0;d<4;++d) {
        if (!strategy(screen,palette,12,inset,commands)) return 1;
        uint16_t lon=ui.globe_longitude;
        int16_t lat=ui.globe_latitude;
        int16_t out[3];
        out[0]=(int16_t)scroll_strategy_map(screen,d);
        out[1]=(int16_t)(ui.globe_longitude-lon);
        out[2]=(int16_t)(ui.globe_latitude-lat);
        ui.globe_longitude=lon;
        ui.globe_latitude=lat;
        putchar(inset);
        putchar(d);
        fwrite(out,sizeof out,1,stdout);
    }
    return ferror(stdout);
}

int main(int argc,char **argv)
{
    static const int sites[] = {1,2,12,13,14};
    if (!archive_open("data/DUNE.DAT") || !game_init(1) ||
        !state_init() || !text_init())
        return 1;
    if (argc==2 && !strcmp(argv[1],"--dos")) return trace();
    if (argc==2 && !strcmp(argv[1],"--overview")) return overview_trace();
    if (argc==2 && !strcmp(argv[1],"--liberation")) return liberation_trace();
    if (argc==2 && !strcmp(argv[1],"--summaries")) return summaries();
    if (argc==2 && !strcmp(argv[1],"--reports")) return trace_reports();
    if (argc==2 && !strcmp(argv[1],"--arrows")) return arrow_trace();
    int ok = map_next(1,-1) == 14 && map_next(14,1) == 1;
    for (int i = 0; i < 5; ++i) {
        int id = sites[i];
        /* 15A56 keeps the session DAC, which starts from DNVGA. */
        if (!vga_initial_palette(palette)) return 1;
        if (!draw(screen, palette, id) || !map_colours() || map_pick(160,76) != id ||
            map_next(id,1) != sites[(i+1)%5] || map_pick(320,152) || !palette[25])
            ok = 0;
    }
    if (!draw(screen, palette, 1) || map_pick(236,76) != 12 ||
        draw(screen,palette,3) || draw(screen,palette,0))
        ok = 0;
    unsigned menu[5];
    static uint8_t density[64000];
    unsigned place=site_offset(&world.sites[12]);
    memset(screen,0x7f,sizeof screen);
    memcpy(density,screen,sizeof screen);
    if (map_place_voice(place)!=0x2d1 ||
        !map_dialogue(screen,palette,place,1) ||
        !map_dialogue(screen,palette,world.location,0) ||
        memcmp(screen,density,sizeof screen) ||
        !map_dialogue(screen,palette,place,0) ||
        !memcmp(screen,density,sizeof screen)) ok=0;
    for (int y=0;y<200;++y)
        for (int x=0;x<320;++x)
            if ((x<168 || x>=298 || y<23 || y>=97) && screen[y*320+x]!=0x7f) ok=0;
    if (!map_contact(1) || map_contact(12) || map_prospectors() ||
        !strategy(screen,palette,12,0,menu)) ok=0;
    {
        unsigned expect[5];
        configure_strategy_map_commands(expect);
        if (memcmp(menu,expect,sizeof expect)) ok=0;
    }
    memcpy(density,screen,sizeof screen);
    map_instructions(screen);
    if (screen[3210]!=245 || screen[3531]!=251) ok=0;
    uint8_t number[320*9];
    memcpy(number,screen+48*320,sizeof number);
    world.troops_recruited=37;
    map_instructions(screen);
    if (!memcmp(number,screen+48*320,sizeof number)) ok=0;
    step_map(screen,palette,4999);
    if (screen[3210]!=245 || !step_map(screen,palette,1) ||
        screen[3210]!=density[3210] || screen[3531]!=density[3531]) ok=0;
    world.troops_recruited=1;
    (*state_address(0x1176))=100;
    world.troops[2].task=2;
    if (!map_contact(12) || !map_troop_contact(3) || map_prospectors()!=12 ||
        !strategy(density,palette,12,1,menu) || map_pick(160,66)!=12 ||
        menu[0]!=99 || menu[1]!=98 ||
        menu[2]!=(100u | (world.stage>=5 ? 0 : COMMAND_DISABLED)) ||
        menu[4]!=(world.stage>=5 ? 103u : 0) ||
        !strategy(screen,palette,12,2,menu) || !memcmp(screen,density,320*152))
        ok=0;
    {
        /* 181EC and 15944. 153F1 copies the saved position to 4710.
           Without a chief marker 179EE leaves it there. With one, it
           moves the corner to (92,30). */
        static uint8_t first[64000];
        Troop saved=world.troops[2];
        uint16_t ox=world.overview_x, oy=world.overview_y;
        world.overview_x=75;
        world.overview_y=15;
        world.troops[2].latitude=120;
        if (!strategy(screen,palette,12,1,menu) || !draw(screen,palette,12) ||
            !map_chief_report(screen,palette,3,"",0,0) ||
            !center_overview_on_detail_map(screen,palette) ||
            map_dispatch_click(75+85,15+51)!=12 || map_dispatch_click(75+85,15+50)!=12 ||
            map_dispatch_click(40,40)!=MAP_DISPATCH_CANCEL ||
            map_dispatch_click(75,15+51)!=MAP_DISPATCH_CANCEL ||
            map_dispatch_click(75+5,15+3)!=MAP_DISPATCH_CANCEL ||
            map_dispatch_click(75+50,15+3))
            ok=0;
        memcpy(first,screen,sizeof first);
        /* 1596D toggles 4722 and 1542F redraws with the other overlay. */
        if (map_dispatch_click(75+50,15+100)!=MAP_DISPATCH_LEGEND ||
            !redraw_region_overview(screen,palette) || !memcmp(first,screen,320*152) ||
            map_dispatch_click(75+50,15+100)!=MAP_DISPATCH_LEGEND ||
            !redraw_region_overview(screen,palette) || memcmp(first,screen,320*152))
            ok=0;
        world.troops[2]=saved;
        unsigned marked=0;
        if (!strategy(screen,palette,12,0,menu) || map_dispatch_click(160,76) ||
            !(marked=map_next_troop(0)) ||
            !map_chief_report(screen,palette,marked,"",0,0) ||
            !draw(screen,palette,12) ||
            !show_march_prompt(screen,palette,marked))
            ok=0;
        int corner=map_report_top()==80 ? 14 : 30;
        if (map_dispatch_click(92+85,corner+51)!=12 || map_dispatch_click(75+85,15+51)==12 ||
            map_dispatch_click(92,corner+51)!=MAP_DISPATCH_CANCEL ||
            world.overview_x!=75 || world.overview_y!=15)
            ok=0;
        world.troops[2]=saved;
        /* 18858 and 1542F. A map arrow with the strategy inset open moves
           its centre and presents rect 4710 alone. The troops, the
           selection ring around it stay, and the inset stays a strategy
           inset at its corner. */
        static uint8_t ring[64000];
        unsigned focus=0;
        map_drop_report_panel();
        if (!strategy(screen,palette,12,1,menu) || !(focus=map_next_troop(0)) ||
            !map_focus_troop(screen,palette,focus))
            ok=0;
        memcpy(ring,screen,sizeof ring);
        if (scroll_strategy_map(screen,1)!=1 || !redraw_region_overview(screen,palette) ||
            test_dispatch_overview() || map_focused_troop()!=focus ||
            world.overview_x!=75 || world.overview_y!=15)
            ok=0;
        {
            int changed=0;
            for (int y=0;y<200;++y) for (int x=0;x<320;++x) {
                int inside=x>=75 && x<245 && y>=15 && y<123;
                if (screen[y*320+x]!=ring[y*320+x]) {
                    if (!inside) ok=0;
                    changed=1;
                }
            }
            if (!changed) ok=0;
        }
        /* 1C6AD restores the DBE0 report panel, so 15A9A leaves a report
           on the new map with its palette. 17B58 end_troop_contact then
           invalidates rect 18E9 and the map comes back under it. */
        static uint8_t plain[64000];
        static unsigned face[256];
        map_drop_report_panel();
        if (!strategy(screen,palette,12,0,menu)) ok=0;
        memcpy(plain,screen,sizeof plain);
        if (!map_chief_report(screen,palette,focus,"",0,0)) ok=0;
        memcpy(ring,screen,sizeof ring);
        memcpy(face,palette,sizeof face);
        int top=map_report_top();
        if (!strategy(screen,palette,12,0,menu) || memcmp(face,palette,sizeof face)) ok=0;
        for (int y=0;y<152;++y) for (int x=0;x<320;++x) {
            int inside=x>=5 && x<232 && y>=top && y<top+67;
            if (screen[y*320+x]!=(inside ? ring : plain)[y*320+x]) ok=0;
        }
        session.contact_troop=(uint16_t)troop_offset(&world.troops[focus-1]);
        if (!end_troop_contact(screen) || memcmp(screen,plain,320*152)) ok=0;
        map_drop_report_panel();
        world.overview_x=ox;
        world.overview_y=oy;
    }
    {
        /* 1878C. */
        static World saved;
        saved=world;
        unsigned c[5];
        uint16_t *range=(uint16_t *)state_address(0x1176);
        world.location=(uint16_t)site_offset(&world.sites[0]);
        world.sites[0].first_troop=3;
        world.troops[2].task=0x10;
        world.stage=4;
        *range=1;
        world.current_type=0xff;
        configure_strategy_map_commands(c);
        if (c[0]!=99 || c[1]!=147 || c[2]!=(100|COMMAND_DISABLED) ||
            c[3]!=(167|COMMAND_DISABLED) || c[4]) ok=0;
        world.troops[2].task=0x80;
        configure_strategy_map_commands(c);
        if (c[1]!=(147|COMMAND_DISABLED)) ok=0;
        world.sites[0].first_troop=0;
        world.troops[2].task=0x10;
        configure_strategy_map_commands(c);
        if (c[1]!=(147|COMMAND_DISABLED)) ok=0;
        world.location=0;
        world.sites[0].first_troop=3;
        configure_strategy_map_commands(c);
        if (c[1]!=(147|COMMAND_DISABLED) || c[3]!=(167|COMMAND_DISABLED)) ok=0;
        world.location=(uint16_t)site_offset(&world.sites[0]);
        *range=2;
        world.stage=5;
        world.current_type=0x20;
        world.last_room=3;
        configure_strategy_map_commands(c);
        if ((c[1]&COMMAND_ID)!=98 || c[2]!=100 || c[3]!=(167|COMMAND_DISABLED) || c[4]!=103) ok=0;
        world=saved;
    }
    for (int id=1; id<=70; ++id) {
        (*state_address(0xe4+28*id+10))&=127;
        if (!strategy(screen,palette,id,id%3,menu) || !map_colours()) ok=0;
    }
    /* Site 13, one fighter on either side. The popup is 106 by 60 at
       (175,46), with the gauge at the DOS offset (51,31). */
    unsigned site=0xe4+28*13, ally=0x8aa, enemy=ally+27;
    (*state_address(site+9))=1;
    (*state_address(ally+1))=2;
    (*state_address(enemy+1))=0;
    (*state_address(ally+3))=(*state_address(enemy+3))=6;
    (*state_address(enemy+16))=128;
    (*state_address(ally+26))=(*state_address(enemy+26))=40;
    (*state_address(site+10))|=2;
    world.battle_balance=73;
    size_t size;
    uint8_t *art=archive_load("ONMAP.HSQ",&size);
    if (!art) return 1;
    for (int n=0;n<3;++n) {
        (*state_address(ally+12))=n==2 ? 40 : 0;
        (*state_address(ally+13))=0;
        (*state_address(ally+14))=n==0 ? 40 : 0;
        (*state_address(ally+15))=0;
        if (combat_balance(site)!=64+n*64 ||
            !strategy(screen,palette,13,0,menu) ||
            open_map_site_menu(screen,palette,map_pick(160,76),menu)<1 || world.battle_balance!=73) ok=0;
        memcpy(density,screen,sizeof screen);
        for (int y=77;y<101;++y) memset(density+y*320+226,16,35);
        if (!sprite_draw(art,size,144+2*n,density,palette,226,77) ||
            memcmp(screen,density,sizeof screen)) ok=0;
    }
    free(art);
    (*state_address(site+10))&=0xfd;
    if (combat_balance(site)!=-1) ok=0;
    world.sites[12].flags|=16;
    world.sites[12].equipment[0]=3;
    world.troops[0].task=0;
    world.troops[0].next=0;
    world.troops[0].gear=0;
    if (!strategy(screen,palette,13,0,menu)) ok=0;
    memcpy(density,screen,sizeof screen);
    if (open_map_site_menu(screen,palette,map_pick(160,76),menu)<1 || !memcmp(screen,density,sizeof screen)) ok=0;
    close_site_popup(screen);
    /* The closing outline needs paint events until 225 ms. The troop
       marker still waits the full 300 ms before changing its frame. */
    if (memcmp(screen,density,sizeof screen) || !map_popup_frame() ||
        !step_map(screen,palette,224) || !map_popup_frame() ||
        !step_map(screen,palette,1) || map_popup_frame() ||
        step_map(screen,palette,74) || memcmp(screen,density,sizeof screen)) ok=0;
    {
        /* 15FB0. The player's own site shows its details alone. Elsewhere
           20DA offers 89 (flag 40h without an ornithopter at 114E) and
           163; in flight only the worm (story flag 40h) adds 20E6. */
        static World saved;
        saved=world;
        unsigned rows[5]={0};
        uint8_t stock[7]={0};
        world.location=(uint16_t)site;
        world.current_type=0;
        if (open_map_site_menu(screen,palette,13,rows)!=1) ok=0;
        close_site_popup(screen);
        world.location=(uint16_t)(0xe4+28*1);
        economy_equipment(&world.sites[0],stock);
        if (open_map_site_menu(screen,palette,13,rows)!=2 || (rows[0]&COMMAND_ID)!=89 ||
            !(rows[0]&COMMAND_DISABLED)!=!!stock[1] || rows[1]!=163 || rows[2]) ok=0;
        close_site_popup(screen);
        world.current_type=0x20;
        world.last_room=3;
        if (open_map_site_menu(screen,palette,13,rows)!=1) ok=0;
        close_site_popup(screen);
        world.current_type=0xff;
        world.story_flags&=~0x40;
        if (open_map_site_menu(screen,palette,13,rows)!=1) ok=0;
        close_site_popup(screen);
        world.story_flags|=0x40;
        if (open_map_site_menu(screen,palette,13,rows)!=2 || rows[0]!=90 || rows[1]!=163) ok=0;
        close_site_popup(screen);
        world=saved;
        memcpy(screen,density,sizeof screen);
    }
    int moved=0;
    for (int i=0;i<5;++i) {
        /* 1D9D2 calls 16B34 at most once a pass; four passes of 75 ms
           reach the whole-list step. */
        int stepped=0;
        for (int j=0;j<(i ? 4 : 1);++j) stepped|=step_map(screen,palette,i ? 75 : 1);
        if (!stepped) ok=0;
        moved|=memcmp(screen,density,152*320)!=0;
        if (memcmp(screen+152*320,density+152*320,48*320)) ok=0;
    }
    if (!moved) ok=0;
    /* 16946 uses an open rectangle. The extra focus sprite advances
       every 75 ms without changing the command panel. 16B34 keeps its
       phase across the redraw, so any 15 ticks hold exactly one step. */
    const uint8_t *slot=state_address(0x1672+2*((world.troops[0].slot-1)&15));
    int tx=160+(int8_t)slot[0],ty=76+(int8_t)slot[1];
    if (map_focused_troop() || map_focus_at(screen,palette,tx,160) ||
        !map_focus_at(screen,palette,tx,ty) || map_focused_troop()!=1) ok=0;
    int ring_steps=0;
    for (int j=0;j<15;++j) ring_steps+=step_map(screen,palette,5)!=0;
    if (ring_steps!=1) ok=0;
    memcpy(density,screen,sizeof screen);
    if (!step_map(screen,palette,75) || !memcmp(screen,density,152*320) ||
        memcmp(screen+152*320,density+152*320,48*320)) ok=0;
    if (!strategy(screen,palette,13,0,menu) || map_focused_troop()) ok=0;
    uint8_t assigned[7]={1},stock[7]={2,1,1,1,1,1,1};
    if (!equipment(screen,palette,1,assigned,stock)) ok=0;
    /* Two extra harvesters do not permit double assignment. */
    int carried_y=equipment_at(assigned,133,50)==0 ? 50 : 125;
    int stock_y=carried_y==50 ? 77 : 43;
    if (equipment_at(assigned,133,carried_y)!=0 || equipment_at(assigned,133,stock_y)!=-1) ok=0;
    unsigned seen=0;
    for (int x=0;x<320;++x) {
        int item=equipment_at(assigned,x,stock_y);
        if (item>=0) seen|=1u<<item;
    }
    if (seen!=126) ok=0;
    assigned[0]=0;
    ++stock[0];
    if (!equipment(screen,palette,1,assigned,stock) ||
        equipment_at(assigned,133,carried_y)!=-1 || equipment_at(assigned,133,stock_y)!=0) ok=0;
    /* 17A6A. Switching the same troop from an occupied to a converted
       fort must also switch the sheet and the inset coordinates. */
    world.troops[0].location=(uint16_t)site_offset(&world.sites[12]);
    world.troops[0].task=0x22;
    world.sites[12].type=40;
    world.sites[12].flags=0;
    if (!map_chief_report(screen,palette,1,"",0,0) || ui.portrait_id!=12) ok=0;
    memcpy(density,screen,sizeof screen);
    world.sites[12].flags=8;
    if (!map_chief_report(screen,palette,1,"",0,0) || ui.portrait_id!=15 ||
        !memcmp(density,screen,sizeof screen)) ok=0;
    text_close();
    game_shutdown();
    archive_close();
    if (!ok) puts("Map rendering or location selection failed.");
    return !ok;
}
