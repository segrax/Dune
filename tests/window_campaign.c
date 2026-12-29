#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "game.h"
#include "hud.h"
#include "finale.h"
#include "dispatch.h"
#include "play.h"
#include "transmission.h"
#include "messages.h"
#include "map.h"
#include "portrait.h"
#include <stdlib.h>
#include "state.h"
#include "actions.h"
#include "picker.h"
#include "flight.h"
#include "timegame.h"
#include "intro.h"
#include <stdio.h>

/* The retired PLAY_ACTOR: 1F7E or a chief's report up, and the inset
   dispatched over a report. */
static int actor_mode(void)
{
    return play_actor_menu() || (dispatch_open() && menu_stack_holds_close(CLOSE_CHIEF));
}

/* The room, with neither a sequence, a phrase nor the actor
   menu up. */
static int room_mode(void)
{
    return !play_in_flight() && !play_sequence() && !play_speaking() && !actor_mode();
}

void window_elapse(HWND window,unsigned ticks);
void window_real_waits(int on);
static HWND window;
static unsigned steps, sightings, spoken;
static int summary_checked;
#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr,"%d: %s at input %u, stage %u, site %u room %u, flight %d, menu %u %u %u %u %u defeat %u\n", \
        __LINE__,#expr,steps,world.stage,world.site,world.room,world.flight,menu[0],menu[1],menu[2],menu[3],menu[4],session.defeat); \
    return 0; } } while (0)

static void press(int key)
{
    SendMessageA(window,WM_KEYDOWN,key,0);
    SendMessageA(window,WM_KEYUP,key,0);
}

/* 1DF1E makes Space and Enter fire buttons at the pointer, so advance
   with a left click at a fixed game point instead. */
static void tap_once(int x,int y)
{
    RECT r;
    GetClientRect(window,&r);
    int w=r.right,h=r.bottom;
    if (w*240>h*320) w=h*320/240;
    else h=w*240/320;
    LPARAM p=MAKELPARAM((r.right-w)/2+((2*x+1)*w)/640,
                        (r.bottom-h)/2+((2*y+1)*h)/400);
    SendMessageA(window,WM_LBUTTONDOWN,MK_LBUTTON,p);
    SendMessageA(window,WM_LBUTTONUP,0,p);
}

static int spoken_page(void);
static void advance(void);

/* 1D83B can deliver a queued report before a panel press reaches
   1D90E. Read its pages, then retry the same control in the room. */
static void tap(int x,int y)
{
    unsigned location=world.site, previous=world.room;
    for (int attempt=0;attempt<16;++attempt) {
        int in_room=play_in_room() && !message_active();
        tap_once(x,y);
        if (!in_room || !message_active()) return;
        if (world.site!=location || world.room!=previous) break;
        for (int n=0;n<16 && message_active();++n) {
            if (!play_speaking() || !spoken_page()) break;
            advance();
        }
        if (!room_mode() || message_active()) break;
    }
    fprintf(stderr,"Could not finish queued report at input %u\n",steps);
    exit(1);
}

/* A press on command row N (1D445), as a DOS player clicks it. */
static void tap_row(int n)
{
    tap(160,163+8*n);
}

/* A press on the room panel's exit arrow (0 up .. 3 left). */
static int exit_toward(int direction)
{
    for (int y=152;y<200;++y)
        for (int x=0;x<320;++x)
            if (command_row(x,y)<0 && arrow_at(x,y)==direction) {
                tap(x,y);
                return 1;
            }
    return 0;
}

static void advance(void)
{
    /* A phrase marks the view 1BFE, whose press (1941D) closes the
       conversation: the player clicks the speaker's face (1BF0, 945B). */
    const PanelBounds *face=&ui.portrait.bounds;
    if (play_speaking() && (ui.portrait.flags&0x80) && session.phrase_shown)
        tap((face->left+face->right)/2,(face->top+face->bottom)/2);
    else tap(160,60);
}

/* 768 ticks of flight in timer messages of three ticks, until a remark. */
static void cruise(void)
{
    for (int k=0;k<256 && play_in_flight() && !play_flight_remark();++k)
        window_elapse(window,3);
}

static int pan_destination(int direction)
{
    /* The ground selection pans only through its panel controls. */
    for (int y=152;y<200;++y)
        for (int x=0;x<320;++x)
            if (command_row(x,y)<0 && destination_control_at(x,y)==direction) {
                tap(x,y);
                return destination_open();
            }
    return 0;
}

static int choose(unsigned cmd)
{
    for (int i=0;i<6;++i) {
        for (int row=0;row<5;++row)
            if (menu[row]==cmd) { tap_row(row); return 1; }
        int more=0;
        while (more<5 && menu[more]!=160) ++more;
        if (more==5) break;
        tap_row(more);
    }
    return 0;
}

/* One press of a panel map arrow, as the player taps it. */
static int scroll_map(int direction)
{
    int x,y;
    if (!find_map_arrow(direction,&x,&y)) return 0;
    tap(x,y);
    return play_map_screen();
}

static int scroll_inset(int direction)
{
    int x,y;
    if (!find_map_arrow(direction,&x,&y)) return 0;
    tap(x,y);
    return dispatch_open();
}

/* The map opens on the player (15A22), so the arrows bring the site into
   view. DOS has no key that selects a site (1DF1E only moves the pointer),
   so the walk then selects it directly, as a click on its marker would. */
static int site(int target)
{
    if (!play_map_screen() || !find_map_site(target,scroll_map)) return 0;
    if (selected_site!=target) {
        play_map(target);
        InvalidateRect(window,NULL,FALSE);
    }
    return selected_site==target;
}

static int click_map(int item,int dispatch)
{
    RECT r;
    GetClientRect(window,&r);
    int w=r.right,h=r.bottom;
    if (w*240>h*320) w=h*320/240;
    else h=w*240/320;
    /* 15C76 tries the carried panel (17E97) before the stored one (17EB8),
       and 17EB8 ignores an item the chief already carries. */
    for (int pass=0;pass<(dispatch ? 1 : 2);++pass)
    for (int y=0;y<152;++y) {
        for (int x=0;x<320;++x) {
            if (dispatch>=2) {
                /* 15C76 gives the popup, report and summary panels the
                   click before the markers under them (1872C). */
                if (map_troop_at(x,y)!=(unsigned)item || map_in_site_popup(x,y) ||
                    map_in_report(x,y) || map_in_summary(x,y)) continue;
            } else if ((dispatch ? map_dispatch_click(x,y) :
                        pass ? map_stored_column(x,y) : map_carried_column(x,y))!=item) continue;
            int px=(r.right-w)/2+((2*x+1)*w)/640;
            int py=(r.bottom-h)/2+((2*y+1)*h)/400;
            LPARAM point=MAKELPARAM(px,py);
            if (dispatch==3) {
                SendMessageA(window,WM_RBUTTONDOWN,MK_RBUTTON,point);
                SendMessageA(window,WM_RBUTTONUP,0,point);
                CHECK(play_map_screen() && map_summary_troop()==(unsigned)item);
                SendMessageA(window,WM_RBUTTONDOWN,MK_RBUTTON,point);
                SendMessageA(window,WM_RBUTTONUP,0,point);
                CHECK(play_map_screen() && !map_summary_troop());
                return 1;
            }
            SendMessageA(window,WM_LBUTTONDOWN,MK_LBUTTON,point);
            SendMessageA(window,WM_LBUTTONUP,0,point);
            return dispatch || session.inventory_open;
        }
    }
    return 0;
}

/* Every pixel of the troop's marker lies under a panel. */
static int marker_hidden(int troop)
{
    int drawn=0;
    for (int y=0;y<152;++y)
        for (int x=0;x<320;++x)
            if (map_troop_at(x,y)==(unsigned)troop) {
                if (!map_in_site_popup(x,y) && !map_in_report(x,y) && !map_in_summary(x,y)) return 0;
                drawn=1;
            }
    return drawn;
}

/* 1D89B passes the click to 11707 while 4774 is set; Escape advances
   the pages that follow. */
static int click_through_scene(void)
{
    RECT r;
    GetClientRect(window,&r);
    LPARAM center=MAKELPARAM(r.right/2,r.bottom/2);
    SendMessageA(window,WM_LBUTTONDOWN,MK_LBUTTON,center);
    SendMessageA(window,WM_LBUTTONUP,0,center);
    for (int i=0;finale_running() && i<64;++i) press(VK_ESCAPE);
    CHECK(!finale_running() && !session.scripted_scene);
    return 1;
}

/* The ending (116FC): the finale plays its pages on the timer
   (finale_tick, 11707); Escape advances a page as in the smoke test,
   through the credits and back to the opening (state_init), left
   with Escape. */
void window_opening_keys(unsigned char scan,unsigned count);
void window_play_opening(HWND window,unsigned char scan,unsigned count);

static int ending(void)
{
    int credits=0;
    window_opening_keys(1,1);           /* Escape leaves 10580 for 1002C. */
    for (int i=0;i<400 && finale_running();++i) {
        window_elapse(window,64);
        if (finale_running() && finale_credits()) credits=1;
        if (finale_running()) press(VK_ESCAPE);
    }
    CHECK(!finale_running() && credits);
    CHECK(playing() && !intro_active() && world.stage==0);
    return 1;
}

static int room(void)
{
    /* A line that started its scene (1A216) holds it until the click. */
    if (finale_running() && world.stage!=200) CHECK(click_through_scene());
    if (play_reporting()) {
        CHECK(choose(83) || choose(82) || choose(163));
        /* 20F2's row 99 (1186B) returns to the location. */
        if (play_map_screen()) CHECK(choose(99));
    } else if (play_map_screen()) {
        /* 18253 leaves a sent troop's chief on the strategy map (1878C). */
        CHECK(choose(99));
    } else if (actor_mode()) {
        /* A press in the view beside the face: with no phrase shown it
           does nothing on 1F7E (19215 misses); after one the view item
           1BFE takes it (1941D close_menu). Leave (94h, D2E2) runs 197CF
           close_conversation. */
        unsigned location=world.site, previous=world.room;
        const PanelBounds *face=&ui.portrait.bounds;
        int x=(ui.portrait.flags&0x80) && face->right<300 ? (face->right+320)/2 :
              (ui.portrait.flags&0x80) ? face->left/2 : 160;
        int phrase=session.phrase_shown;
        tap(x,76);
        if (phrase) CHECK(room_mode());
        else {
            CHECK(actor_mode());
            CHECK(choose(148));
        }
        CHECK(speaker==-1 && world.site==location && world.room==previous);
    }
    CHECK(room_mode() && !session.defeat);
    if (session.scripted_scene && world.stage!=200) {
        /* 11771 marked the scene; 1D89B passes the next click to 11707. */
        CHECK(click_through_scene() && room_mode());
    }
    return 1;
}

static int spoken_page(void)
{
    CHECK(ui.volume[0].level);
    /* Phrase 91Bh's second page has no recording (PO049IB and PO049OB
       are absent from the archive), so DOS shows it silent. */
    if (!test_voice_active()) return session.phrase==0x91b;
    ++spoken;
    return 1;
}

/* The talk command of the last conversation. */
static unsigned last_talk;

/* 194C0 ends a conversation once its lines run out; a DOS player clicks
   the figure again (193AA) to bring 1F7E back before using its rows. */
static int talk_again(int a)
{
    int rows=a==FOLLOW || a==RECRUIT || a==SEARCH || a==REPORT || a==OVERPOWER || a==NEXT ||
             a>=DISPATCH || (a>=ORDERS && a<=INSPECT_MODULES);
    if (!rows || (a>=PHASES && a<DISPATCH) || !room_mode() ||
        play_reporting() || !last_talk) return 1;
    CHECK(choose(last_talk));
    return 1;
}

static int step(int a)
{
    ++steps;
    unsigned original=palette[page[0]], backdrop=0;
    if (a>=POLLS) {
        CHECK(room());
        /* Leaving a remote report via the map starts a view transition.
           Its timer updates do not count as room input polls. */
        unsigned before=runtime.ticks;
        for (int n=0;n<100 && hud_view_frame(NULL);++n)
            window_elapse(window,3);
        CHECK(!hud_view_frame(NULL) && runtime.ticks==before);
        /* Input resets the message timer in window_proc. Allow the first
           queued report to appear at the 12B2A threshold before resuming
           three-tick polls. Battle reports bypass the remote lead-in. */
        for (int i=POLLS;i<a;++i) {
            window_elapse(window,i==POLLS ? (world.battle ? 50 : 450) : 3);
            if (play_speaking()) advance();
            CHECK(room_mode());
        }
        return 1;
    }
    if (a<FOLLOW || (a!=REPORT && a!=OVERPOWER && a>=READ && a<DISPATCH)) CHECK(room());
    CHECK(talk_again(a));
    if ((a==ORDERS || a==SEARCH || a>=DISPATCH ||
         (a>=HARVESTER && a<=INSPECT_MODULES)) && !play_reporting()) {
        CHECK(choose(147));
        CHECK(play_reporting());
    }
    if (a==SEARCH) {
        CHECK(choose(79));
    }
    if (a>=DISPATCH) {
        unsigned departing=world.troop_id;
        CHECK(departing && departing<=67);
        int x,y;
        CHECK(choose(80) && dispatch_open());
        /* 180DF centres the inset on the detail map. A distant site is
           brought into it with the map arrows first. */
        CHECK(find_dispatch_site(a-DISPATCH,&x,&y,scroll_inset));
        int prospecting=(menu[1]&COMMAND_ID)==92; /* 180AC may select it. */
        CHECK(prospecting || (menu[0]==163 && !menu[1]));
        CHECK(click_map(a-DISPATCH,1));
        if (prospecting && dispatch_open()) CHECK(choose(161));
        CHECK(!dispatch_open());
        /* depart advances seven steps immediately. A nearby unit may
           already be at the site with the marching flag cleared. Event
           11 lets the chief refuse (182DA); MARCH asks again later. */
        CHECK(site_at(world.troops[departing-1].location)==&world.sites[a-DISPATCH-1] ||
              play_speaking());
    } else if (a>=PHASES) {
        /* The player waits in the room while the loop runs its passes
           (15 ms apart) until each phase ends (11B23). */
        for (int i=PHASES;i<a;++i) {
            uint16_t phase=world.ticks;
            while (world.ticks==phase) {
                window_elapse(window,3);
                if (play_speaking()) advance();
                CHECK(room_mode());
            }
        }
    } else if (a>=CONTACT) {
        /* Row 152 (1186B) opens the strategy map. */
        CHECK(choose(152) && play_map_screen());
        CHECK(site(a-CONTACT));
        if (!summary_checked && world.telepathy_range>60000) {
            int id=world.sites[a-CONTACT-1].first_troop;
            if (id && id<=67 && map_troop_contact(id)) {
                CHECK(click_map(id,3));
                summary_checked=1;
            }
        }
        CHECK(choose(98) && actor_mode());
    } else if (a>=FLY) {
        if (a>=EXPLORE) {
            /* 20F2's Take an ornithopter (167, 142E9) opens the picker; a
               press away from every site sets that course (1450E). */
            CHECK(choose(152) && choose(167) && destination_open());
            int explored=0;
            for (int py=45;py<134 && !explored;++py)
                for (int px=81;px<241 && !explored;++px)
                    if (!flight_pick(px,py) && flight_course(px,py)==a-EXPLORE) {
                        tap(px,py);
                        explored=1;
                    }
            CHECK(explored && heading==a-EXPLORE && !destination_open());
        } else {
            /* 142D9 and the worm both open destination selection. */
            if (a>=RIDE) CHECK(choose(168) && destination_open() && world.flight==8);
            else CHECK(choose(152) && choose(167) && destination_open());
            int target=a-(a>=RIDE ? RIDE : FLY), x,y;
            CHECK(find_destination(target,&x,&y,pan_destination));
            /* Aim at the middle of the cell, not at its first pixel, which
               can lie on the panel's edge. */
            long sx=0,sy=0,count=0;
            for (int py=45;py<134;++py)
                for (int px=81;px<241;++px)
                    if (flight_pick(px,py)==target) { sx+=px; sy+=py; ++count; }
            if (count && flight_pick((int)(sx/count),(int)(sy/count))==target) { x=(int)(sx/count); y=(int)(sy/count); }
            tap(x,y);
            /* 1450E ran to its end inside the click. */
            CHECK(selected_site==target && !destination_open());
        }
        if (play_sequence()) advance();
        CHECK(play_in_flight());
        /* The waits within a pass (1361C's 75 ticks before a remark) move
           the window clock on, as on a host whose timer steps a few ms. */
        window_real_waits(1);
        for (int i=0;i<100 && (play_flight_remark() || play_in_flight());++i) {
            if (play_flight_remark() && menu[0]==173) ++sightings;
            /* Skip with command 169 once it is offered and enabled. */
            if (play_in_flight() && !play_flight_remark() && menu[0]!=169) cruise();
            else if (play_in_flight() && !play_flight_remark() && (menu[0]&0x4000)) cruise();
            else tap_row(play_flight_remark() && menu[0]!=173 ? 1 : 0);
        }
        window_real_waits(0);
        CHECK(!play_in_flight() && !play_flight_remark());
        if (a<EXPLORE) CHECK(world.site==a-(a>=RIDE ? RIDE : FLY));
    } else if (a>=TALK) {
        last_talk=120+a-TALK;
        if (!choose(last_talk)) {
            last_talk=143;
            CHECK(a==CHIEF && choose(last_talk));
        }
        if (steps==1 && a==LETO) {
            backdrop=palette[page[0]];
            CHECK(backdrop!=original && page[0]==page[3+3*320]);
            /* Leto's left shoulder covers the room crop on the left. */
            CHECK(palette[page[110*320+12]]==0x0c0c0c && palette[page[110*320+212]]!=0x0c0c0c);
        }
    } else if (a<FOLLOW) {
        unsigned pending=world.pending_shipment;
        CHECK(exit_toward(a));
        if (pending && !world.pending_shipment) window_elapse(window,5000);
    } else if (a==FOLLOW) {
        CHECK(choose(145) || choose(146));
    } else if (a==REPORT) {
        CHECK(choose(77));
    } else if (a==NEXT) {
        unsigned current=world.troop_id, location=world.troop_site;
        int next=0;
        for (int n=1;n<67;++n) {
            int i=1+((int)current+n-1)%67;
            if (world.troops[i-1].location!=location || !map_troop_contact(i)) continue;
            /* The report panel can cover the next marker (179EE puts it
               on the half away from the current one). An arrow ends the
               report (18850); then select the site again and click. */
            if (marker_hidden(i)) {
                int at=(int)(site_at(location)-world.sites)+1;
                int dy=site_at(location)->latitude-ui.globe_latitude;
                int direction=map_arrow_toward(1,0,dy ? dy : 1);
                CHECK(direction>=0 && scroll_map(direction) && site(at));
            }
            if (click_map(i,2)) { next=i; break; }
        }
        CHECK(next && world.troop_id==next);
    } else if (a==INSPECT_MODULES) {
        CHECK(choose(78) && session.inventory_open);
        CHECK(play_equipment_frame());
        window_elapse(window,REPORT_DURATION/5);
        CHECK(!play_equipment_frame() && modules_in_use() && choose(161));
        window_elapse(window,REPORT_DURATION/5);
        CHECK(!session.inventory_open);
    } else if (a>=HARVESTER && a<=ATOMICS) {
        CHECK(choose(78) && session.inventory_open);
        CHECK(world.troop_id && world.troop_id<=67);
        const Troop *chief=&world.troops[world.troop_id-1];
        unsigned gear=chief->gear;
        window_elapse(window,REPORT_DURATION/5);
        CHECK(click_map(a-HARVESTER,0) && choose(161) && !session.inventory_open);
        window_elapse(window,REPORT_DURATION/5-1);
        window_elapse(window,1);
        CHECK((chief->gear^gear)==(128u>>(a-HARVESTER)));
    } else if (a==SHIP) {
        /* Wait in the communications room until a demand arrives. */
        for (int n=0;n<115 && !(world.shipment_flags&16);++n) CHECK(step(PHASES+1));
        CHECK(world.shipment_flags&16);
        /* Read through any newer warnings to the Emperor's demand. */
        for (int n=0;n<10 && !(world.shipment_flags&32);++n) CHECK(step(READ));
        /* 1218A returns Duncan to his office when Paul comes home.
           Agree the quantity there, then take him to the transmitter. */
        int office=world.actors[3].room==4;
        if (office) CHECK(step(EAST) && step(NORTH));
        CHECK(step(DUNCAN));
        CHECK(world.pending_shipment && world.selected_shipment);
        unsigned expected=world.spice_stockpile-world.selected_shipment;
        unsigned displaced=office && world.companions[1]!=255 ? world.companions[0] : 255;
        if (office) {
            CHECK(step(FOLLOW) && step(SOUTH) && step(WEST));
        } else {
            CHECK(step(EAST) && step(WEST));
        }
        CHECK(world.room==8 && !world.pending_shipment && world.spice_stockpile==expected);
        if (displaced!=255) {
            CHECK(step(EAST) && step(NORTH) && step(TALK+displaced) && step(FOLLOW));
            CHECK(step(SOUTH) && step(WEST));
            CHECK(world.actors[displaced].flags&64);
        }
    } else if (a==READ) {
        CHECK(choose(215));
        window_elapse(window,179);
        CHECK(transmission_busy());
        window_elapse(window,1);
        CHECK(transmissions_open() && !transmission_busy());
        tap_row(0);
        window_elapse(window,117);
        CHECK(transmission_busy());
        window_elapse(window,218);
        CHECK(play_speaking());
    } else if (a==WAIT_OUTSIDE) {
        window_elapse(window,1001);
    } else if (a==EVENING) {
        CHECK(choose(165));
    } else if (a==OVERPOWER) {
        CHECK(choose(156));
    } else if (a==BATTLE) {
        CHECK(choose(154));
        window_elapse(window,900);
    } else if (a==WAIT) {
        /* Until evening, or at night until morning: 12EFB shows the row
           (0F48 or 0F67) outdoors only. */
        CHECK(choose(game_phase()<11 ? 165 : 166));
    } else {
        static const unsigned orders[]={150,147,117,118,95,96,93};
        CHECK(a>=RECRUIT && a<=SEARCH);
        CHECK((a==ORDERS && play_reporting() && (choose(79) || choose(86))) || choose(orders[a-RECRUIT]) || (a==RECRUIT && choose(151)));
    }
    for (int i=0;i<64 && play_speaking();++i) {
        if (play_choice_pending()) {
            CHECK(choose(239));
            if (a==MERCHANT) {
                /* Read both pages of the sale receipt before leaving. */
                CHECK(world.smuggler_debt && !world.trade_price);
                CHECK(play_speaking() && session.phrase==0x8cd && spoken_page());
                advance();
                CHECK(play_speaking() && session.phrase==0x8cd && spoken_page());
                advance();
                /* The merchant offers again; the player leaves by the
                   conversation's last row (148), as with Leto. */
                CHECK(play_speaking() && choose(148));
            }
        } else {
            CHECK(spoken_page());
            advance();
        }
    }
    if (a==READ && transmission_busy()) {
        window_elapse(window,263);
        /* 19424 closes the sender through 12993. Event 6 reaches
           Hawat at 129C7 if he is in the communications room. */
        if (play_speaking()) {
            CHECK(session.reaction && speaker==2 && (world.present&4));
            CHECK((world.message_actor==10 && session.phrase==0x8ba) ||
                  (world.message_actor==11 && session.phrase==0x8bb));
            CHECK(spoken_page() && choose(148));
        }
    }
    CHECK(!play_speaking() && !session.defeat);
    if (steps==1 && a==LETO) {
        /* 194C0: Leto's lines are spent; 197CF (close_menu's handler)
           clears 1C06 and 479E and restores the room view. */
        CHECK(backdrop && room_mode() && !session.phrase_shown);
        CHECK(room() && palette[page[0]]==original);
    }
    return 1;
}

static int journey(unsigned stage,const int *actions,size_t count)
{
    for (size_t i=0;i<count;++i) {
        if (!step(actions[i])) {
            fprintf(stderr,"step %zu action %d toward stage %u\n",i,actions[i],stage);
            return 0;
        }
    }
    CHECK(stage==ANY_STAGE || world.stage==stage);
    return 1;
}

#define ROUTE(stage,...) do { static const int route[]={__VA_ARGS__}; \
    CHECK(journey(stage,route,sizeof route/sizeof route[0])); } while (0)

int window_campaign(HWND handle)
{
    window=handle;
    CHECK(ui.opening && !playing());
    window_play_opening(window,1,1);    /* Escape at the first wait */
    CHECK(playing());
    /* DUNE_IDLE_PASSES inserts idle room passes before the route, as a
       player who waits a moment before the first move. The route must
       not depend on the exact random stream this shifts. */
    const char *idle=getenv("DUNE_IDLE_PASSES");
    for (int n=idle ? atoi(idle) : 0;n>0;--n) {
        window_elapse(window,3);
        CHECK(room_mode());
    }
#include "journey.inc"
    /* The map troop summary needs full telepathy (story_flags&2). */
    CHECK(world.stage==200 && summary_checked && sightings);
    CHECK(ending());
    printf("%u campaign actions, %u spoken pages, %u sightings\n",steps,spoken,sightings);
    return 1;
}

int main(void)
{
    return WinMain(GetModuleHandleA(NULL),NULL,"--smoke-test",SW_HIDE);
}

