#include "actors.h"
#include "events.h"
#include "play.h"
#include "dispatch.h"
#include "hud.h"
#include "game.h"
#include "archive.h"
#include "init.h"
#include "slots.h"
#include "state.h"
#include "text.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#define make_folder(p) _mkdir(p)
#define remove_folder(p) _rmdir(p)
#else
#include <sys/stat.h>
#include <unistd.h>
#define make_folder(p) mkdir(p, 0700)
#define remove_folder(p) rmdir(p)
#endif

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

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "Failed at line %d: %s\n", __LINE__, #expr); \
        return 1; \
    } \
} while (0)

int main(void)
{
    DialogueLine line;
    uint16_t ticks;
    char label[64], path[128], base[64];
    CHECK(archive_open("data/DUNE.DAT") && game_init(42) && text_init());
    CHECK(state_init());
    dialogue_bootstrap();
    CHECK(!slot_save(0));
    CHECK(!make_folder("build") || errno == EEXIST);
    unsigned i;
    for (i = 0; i < 1000; ++i) {
        sprintf(base, "build/slots-test-%u", i);
        if (!make_folder(base))
            break;
        CHECK(errno == EEXIST);
    }
    CHECK(i < 1000);
    char exe[128];
    /* The saves lie beside DUNE.DAT, in a folder that must exist. */
    sprintf(exe, "%s/missing/DUNE.DAT", base);
    CHECK(!slots_open(exe) && !slot_save(SLOT_INITIAL));
    sprintf(exe, "%s/DUNE.DAT", base);
    CHECK(slots_open(exe));
    CHECK(!slot_status(0, NULL) && !slot_load(0) && !slot_save(5));
    CHECK(slot_save(SLOT_INITIAL) && slot_status(0, &ticks) && ticks == 2);
    CHECK(!slot_label(1, label, sizeof label) && strstr(label, "Log 1"));
    world.ticks = 13;
    CHECK(slot_save(SLOT_LOG1));
    CHECK(slot_label(1, label, sizeof label) && !strcmp(label, "Log 1: DAY  2 / 12.00 a.m."));
    /* An existing .tmp belongs to another writer. Preserve both files. */
    sprintf(path, "%s/dune37s1.sav.tmp", base);
    FILE *pending = fopen(path, "wbx");
    CHECK(pending && fputc(42, pending) == 42 && !fclose(pending));
    world.ticks = 31;
    CHECK(!slot_save(SLOT_LOG1) && slot_status(SLOT_LOG1, &ticks) && ticks == 13);
    pending = fopen(path, "rb");
    CHECK(pending && fgetc(pending) == 42 && fgetc(pending) == EOF && !fclose(pending));
    CHECK(!remove(path));
    CHECK(!slots_open("wrong.exe") && !slot_status(SLOT_LOG1, NULL));
    CHECK(slots_open(exe) && slot_status(SLOT_LOG1, &ticks) && ticks == 13);
    CHECK(play_room()==1 && open_globe_screen(0)==1);
    /* 204A rows B4h (B29E), B3h (B28C) and BBh (0E3E) through 1D445. */
    CHECK(get_active_menu_table()==MENU_GLOBE && (menu[2]&COMMAND_ID)==180 && (menu[3]&COMMAND_ID)==179);
    CHECK((menu[4]&COMMAND_ID)==187 && call_near(NEAR_ROW(4),1)==DISPATCH_REDRAW && get_active_menu_table()==MENU_EXIT);
    CHECK(call_near(NEAR_ROW(1),1)==1 && get_active_menu_table()==MENU_GLOBE && (globe_open() && !globe_results_shown()));
    static uint8_t parent[64000];
    memcpy(parent,page,sizeof parent);
    unsigned pause=ui.time_paused;
    /* 1B28C: 207A with B2B3, 1B30F highlights the logs that exist. */
    CHECK(call_near(NEAR_ROW(3),1)==DISPATCH_REDRAW && get_active_menu_table()==MENU_SAVE);
    CHECK((globe_open() && !globe_results_shown()) && ui.time_paused==pause+1);
    CHECK(menu[0]==(271|COMMAND_SELECTED) && menu[1]==272 && menu[2]==163 && !menu[4]);
    /* B35A dates and draws the row from the clock before 1B36D writes, so
       a failed write still shows the new date beside 114h and stays. */
    sprintf(path, "%s/dune37s2.sav.tmp", base);
    pending = fopen(path, "wbx");
    CHECK(pending && !fclose(pending));
    CHECK(call_near(NEAR_ROW(1),1)==DISPATCH_REDRAW && slot_notice_pending());
    CHECK(finish_slot_notice(0x12c)==DISPATCH_REDRAW && get_active_menu_table()==MENU_SAVE);
    CHECK(!slot_status(SLOT_LOG2,NULL) && !remove(path));
    {
        static uint8_t drawn[64000];
        memcpy(drawn,page,sizeof drawn);
        hud_command_label(drawn,1,272,"Log 2: DAY  3 /  3.00 a.m.");
        hud_command_label(drawn,4,0x114,NULL);
        CHECK(!memcmp(drawn,page,sizeof drawn));
    }
    /* B35A writes Log 2, then 1B37C waits 12Ch ticks before 1D2E2. */
    CHECK(call_near(NEAR_ROW(1),1)==DISPATCH_REDRAW && slot_notice_pending());
    CHECK(!finish_slot_notice(0x12b) && finish_slot_notice(1)==1 && !slot_notice_pending());
    CHECK(get_active_menu_table()==MENU_GLOBE && ui.time_paused==pause);
    CHECK(slot_status(SLOT_LOG2,&ticks) && ticks==31);
    /* 1B29E: 208A disables the missing logs; Cancel resumes the clock. */
    CHECK(call_near(NEAR_ROW(2),1)==DISPATCH_REDRAW && get_active_menu_table()==MENU_LOAD);
    CHECK(menu[0]==271 && menu[1]==272 && menu[2]==(273|COMMAND_DISABLED) && menu[4]==163);
    CHECK(ui.time_paused==pause+1 && !call_near(NEAR_ROW(2),1));
    CHECK(call_near(NEAR_ROW(4),1)==1 && get_active_menu_table()==MENU_GLOBE && ui.time_paused==pause);
    CHECK(!memcmp(page,parent,sizeof parent));
    /* B3B0 reads Log 1 and enters its location with the clock running. */
    CHECK(call_near(NEAR_ROW(2),1)==DISPATCH_REDRAW && get_active_menu_table()==MENU_LOAD);
    CHECK(call_near(NEAR_ROW(0),1)==DISPATCH_ENTER_LOCATION && world.ticks==13);
    CHECK(!ui.time_paused && get_active_menu_table()!=MENU_LOAD);
    world.ticks = 32;
    CHECK(slot_save(SLOT_LOG2));
    CHECK(slot_label(2, label, sizeof label) && !strcmp(label, "Log 2: DAY  3 /  4.30 a.m."));
    CHECK(slot_load(1) && world.ticks == 13);
    CHECK(slot_load(0) && world.ticks == 2);
    CHECK(play_room()==1);
    session.defeat=4;
    CHECK(event_defeat()==1);
    CHECK(defeat_open() && session.defeat==128);
    CHECK(!event_restore_slot(SLOT_DISCOVERY));
    /* 10E47 plays the reverse film to its end before the load. */
    CHECK(event_restore_slot(SLOT_LOG1)==1 && room_mode() && world.ticks==13 && !session.defeat);
    session.defeat=6;
    CHECK(event_defeat()==1 && defeat_open());
    /* 1B30F checks just the clock for menu eligibility. A bad body
       discovered after the reverse movie must leave the menu usable. */
    sprintf(path,"%s/dune37s2.sav",base);
    FILE *bad=fopen(path,"wb");
    CHECK(bad && fwrite("XX",1,2,bad)==2 && !fclose(bad));
    static uint8_t original[64000];
    memcpy(original,page,sizeof original);
    CHECK(event_restore_slot(SLOT_LOG2)==-1);
    CHECK(defeat_open() && session.defeat==128 && menu[0]==186);
    CHECK(!memcmp(original,page,sizeof original));
    CHECK(event_restore_slot(SLOT_INITIAL)==1 && world.ticks==2);

    /* Gurney's sietch, first interior exit from the entrance. */
    Site *site=&world.sites[12];
    actors_relocate(1, 0x0d80);
    site->flags &= 0xef;
    world.visits = 6;
    world.discovery = 255;
    CHECK(!actors_move(2, &line));
    CHECK(!slot_status(3, NULL) && !slot_status(4, NULL));
    CHECK(actors_move(0, &line) == 1);
    CHECK(slot_load(3) && world.room == 1 && world.visits == 6 && !world.discovery);
    CHECK(!(site->flags & 16));
    CHECK(slot_load(4) && world.room == 1 && world.visits == 7 && world.discovery == 255);
    CHECK(site->flags & 16);
    world.ticks = 36;
    CHECK(actors_move(0, &line) == 1);
    CHECK(slot_status(3, &ticks) && ticks == 36);
    CHECK(slot_status(4, &ticks) && ticks == 2);
    slots_close();
    CHECK(!slot_save(3) && !slot_status(4, NULL));
    for (i = 0; i < SLOT_COUNT; ++i) {
        sprintf(path, "%s/dune37s%u.sav", base, i);
        CHECK(!remove(path));
    }
    CHECK(!remove_folder(base));
    text_close();
    game_shutdown();
    archive_close();
    return 0;
}
