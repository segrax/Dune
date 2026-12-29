#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "audio_win.h"
#include "speech.h"
#include "game.h"
#include "globe.h"
#include "hud.h"
#include "dispatch.h"
#include "effects.h"
#include "events.h"
#include "finale.h"
#include "travel.h"
#include "actors.h"
#include "intro.h"
#include "map.h"
#include "mixer.h"
#include "music.h"
#include "play.h"
#include "portrait.h"
#include "state.h"
#include "flight.h"

/* 1186E: opening the map from the game view negates a positive FB
   before 15A1A, and 15A9A leaves it. The tests reach the map through
   play_map, so they make that step here. */
static int open_map(int site)
{
    if (!(world.current_view&128)) world.current_view=(uint8_t)-world.current_view;
    return play_map(site);
}

/* The retired PLAY_ACTOR: 1F7E or a chief's report up, and the inset
   dispatched over a report. */
static int actor_mode(void)
{
    return play_actor_menu() || (dispatch_open() && menu_stack_holds_close(CLOSE_CHIEF));
}

/* The room, with neither a sequence, the options panel, a phrase
   nor the actor menu up. */
static int room_mode(void)
{
    return !play_in_flight() && !play_sequence() && !options_open() && !play_speaking() &&
           !actor_mode();
}

void window_elapse(HWND window,unsigned ticks);

/* A recording driver for speech.h. It holds each audible line in flight,
   its first block queued, until the game stops or replaces it; a silent
   one drains at once. */
static unsigned lines, queued;
static uint32_t voice_hash;
static unsigned active_effect, releases, worm_effects;
static int draining;
int audio_probe(void) { return 1; }
static void drain(VoiceBlock *block)
{
    block->state=block->tag&0x80 ? 3 : 0;
}
/* The whole line: both blocks read so far and the rest of the stream. */
static unsigned char *whole_line(size_t *length)
{
    const SpeechState *s=&speech_state;
    size_t rest=s->stream && s->position<s->recording_size ? s->recording_size-s->position : 0;
    size_t first=s->block[0].length, second=s->block[1].state==1 ? s->block[1].length : 0;
    unsigned char *pcm=malloc(first+second+rest+1);
    if (!pcm) return NULL;
    memcpy(pcm,s->buffer+s->block[0].offset,first);
    if (second) memcpy(pcm+first,s->buffer+s->block[1].offset+VOICE_HEADER,second);
    if (rest) memcpy(pcm+first+second,s->recording+s->position,rest);
    *length=first+second+rest;
    return pcm;
}
static void fake_play(VoiceBlock *block)
{
    unsigned id=speech_state.resident;
    if (id && id<=10) {
        active_effect=id;
        worm_effects+=id==EFFECT_WORM;
        return;
    }
    if (!block->state) return;
    size_t length=0;
    unsigned char *pcm=whole_line(&length);
    unsigned char *out=malloc(2*length+1);
    if (!pcm || !out) { free(pcm); free(out); return; }
    mixer_pcm(out,pcm,(unsigned)length,0);
    size_t i=0;
    while (i<2*length && out[i]==128) ++i;
    free(out);
    draining=i==2*length;
    if (draining) {
        free(pcm);
        drain(&speech_state.block[0]);
        drain(&speech_state.block[1]);
        return;
    }
    voice_hash=2166136261u;
    for (i=0;i<length;++i) voice_hash=(voice_hash^pcm[i])*16777619u;
    free(pcm);
    queued=++lines;
}
static void fake_stop(void)
{
    queued=0;
    active_effect=0;
    draining=0;
    drain(&speech_state.block[0]);
    drain(&speech_state.block[1]);
}
static void fake_release(void) { if (active_effect) ++releases; }
static void fake_queue(VoiceBlock *block) { if (draining) drain(block); }
static void fake_volume(uint8_t level,uint8_t pan) { (void)level,(void)pan; }
static const SpeechDriver fake_driver={ fake_play,fake_stop,fake_release,fake_queue,fake_volume };
const SpeechDriver *audio_speech_driver(void) { return &fake_driver; }
/* 1C868 runs synchronously. Observe the actual images on the same
   IRQ boundaries that the window driver uses for presentation. */
static unsigned zoom_ticks, zoom_changed;
void observe_audio_wait(void)
{
    const uint8_t *view=portrait_zoom_view();
    if (view) {
        if (memcmp(view,page,320*152)) ++zoom_changed;
        ++zoom_ticks;
    }
}
void window_start_ride(HWND window);
void audio_pause(int paused) { (void)paused; }
void audio_close(void) { }

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr,"%d: %s (flight %d, queued %u)\n", \
    __LINE__,#expr,world.flight,queued); return 0; } } while (0)
#define PRESS(k) (SendMessageA(window,WM_KEYDOWN,k,0),SendMessageA(window,WM_KEYUP,k,0))
/* 1DF1E makes Space and Enter fire buttons at the pointer, so advance
   with a left click at a fixed game point instead. */
static void tap(HWND window,int x,int y)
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

/* A press on command row N (1D445). */
static void tap_row(HWND window,int n)
{
    tap(window,160,163+8*n);
}

/* A press on the row that shows CMD; 0 if no row does. */
static int choose(HWND window,unsigned cmd)
{
    for (int i=0;i<5;++i)
        if ((menu[i]&0x3fff)==cmd) { tap_row(window,i); return 1; }
    return 0;
}

/* A press on a room character's row (78h plus its id, 12EDA). */
static int talk_row(HWND window)
{
    for (int i=0;i<5;++i)
        if ((menu[i]&0x3fff)>=120 && (menu[i]&0x3fff)<=143) { tap_row(window,i); return 1; }
    return 0;
}

/* A press on the room panel's exit arrow (0 up .. 3 left). */
static int exit_toward(HWND window,int direction)
{
    for (int y=152;y<200;++y)
        for (int x=0;x<320;++x)
            if (command_row(x,y)<0 && arrow_at(x,y)==direction) {
                tap(window,x,y);
                return 1;
            }
    return 0;
}

/* The row 1D36D selected (8000h), -1 for none. */
static int selected_row(void)
{
    for (int i=0;i<5;++i) if (menu[i]&0x8000) return i;
    return -1;
}

static int open_mixer(HWND window)
{
    CHECK(room_mode());
    for (int i=0;i<5;++i) if (menu[i]==158) { tap_row(window,i); break; }
    CHECK(options_open() && (menu[0]&0x3fff)==270 && (menu[1]&0x3fff)==267 &&
          (menu[2]&0x3fff)==266 && menu[3]==187 && menu[4]==161);
    return 1;
}

void window_play_opening(HWND window,unsigned char scan,unsigned count);

int window_campaign(HWND window)
{
    CHECK(ui.opening && !playing());
    /* Enter leaves the montage (10580) and then the credits (10309);
       1021C runs to the end: each 1AB4F narration is stopped by 1AC14
       after its 4,000-tick wait. */
    window_play_opening(window,0x1c,2);
    CHECK(playing() && !queued && lines==8 && !intro_active() && !ui.opening);
    /* 1AC3A. A missing music endpoint leaves speech and Done usable. */
    mixer_devices(MIXER_DEVICE|MIXER_GAIN|MIXER_PAN,0);
    /* 1D48A leaves a disabled row out of the panel items, so the press
       is 1A576's, below 2886: close_menu. */
    for (int row=0;row<3;++row) {
        play_options();
        CHECK(selected_row()==-1 && menu[3]==187 && menu[4]==161);
        CHECK(menu[row]&0x4000);
        tap_row(window,row);
        CHECK(room_mode() && !(ui.audio_flags&16));
    }
    play_options();
    CHECK(!(ui.audio_flags&16));
    tap_row(window,4);
    mixer_devices(MIXER_DEVICE|MIXER_GAIN|MIXER_PAN,MIXER_DEVICE|MIXER_GAIN);
    CHECK(open_mixer(window));
    CHECK(selected_row()==1);
    for (int row=0;row<5;++row) {
        CHECK(page[(159+8*row)*320+93]==242);
        CHECK(page[(160+8*row)*320+93]==(row==1 ? 250 : 243));
    }
    tap_row(window,3);
    CHECK(menu[0]==184 && menu[1]==185 && !menu[2]);
    tap_row(window,1);
    CHECK(options_open() && (menu[0]&0x3fff)==270);
    tap_row(window,2);
    CHECK((menu[0]&0x3fff)==269 && (menu[1]&0x3fff)==268 && menu[2]==163 && !menu[3] && !menu[4]);
    tap_row(window,2);
    CHECK(room_mode());
    CHECK(open_mixer(window));
    tap_row(window,2);
    tap_row(window,1);
    CHECK(room_mode() && music_active() && ui.music_mode==MUSIC_SHUFFLE);
    CHECK(open_mixer(window) && selected_row()==2);
    tap_row(window,2);
    CHECK(selected_row()==1);
    tap_row(window,0);
    CHECK(room_mode() && music_active() && ui.music_mode==MUSIC_SEQUENTIAL);
    CHECK(open_mixer(window));
    tap_row(window,1);
    CHECK(room_mode() && music_active() && ui.music_mode==MUSIC_RELATIVE);
    CHECK(open_mixer(window) && selected_row()==1);
    tap_row(window,4);
    CHECK(open_mixer(window));
    RECT r;
    GetClientRect(window,&r);
    /* Click the track, then grab the handle and drag it down and back. */
    LPARAM top=MAKELPARAM(60*r.right/320,37*r.bottom/200);
    LPARAM lower=MAKELPARAM(60*r.right/320,57*r.bottom/200);
    SendMessageA(window,WM_LBUTTONDOWN,MK_LBUTTON,lower);
    CHECK(ui.volume[0].level==255);
    SendMessageA(window,WM_LBUTTONUP,0,lower);
    SendMessageA(window,WM_LBUTTONDOWN,MK_LBUTTON,top);
    SendMessageA(window,WM_MOUSEMOVE,MK_LBUTTON,lower);
    CHECK(ui.volume[0].level==175);
    SendMessageA(window,WM_MOUSEMOVE,MK_LBUTTON,top);
    SendMessageA(window,WM_LBUTTONUP,0,top);
    CHECK(ui.volume[0].level==255);
    /* Exercise real mixer clicks and a fresh line in each display mode. */
    for (int i=0;i<3;++i) {
        int setting=(i+2)%3;
        SendMessageA(window,WM_LBUTTONDOWN,MK_LBUTTON,
            MAKELPARAM(190*r.right/320,(113+7*setting)*r.bottom/200));
        SendMessageA(window,WM_LBUTTONUP,0,0);
        CHECK(ui.captions==setting);
        tap_row(window,4);
        CHECK(ui.saved_captions==setting);
        unsigned before=lines;
        CHECK(talk_row(window));
        CHECK(play_speaking() && queued==before+1);
        /* 11803 returns at once for nonzero 28E7. */
        CHECK(world.panel_frame==(setting==MIXER_SUBTITLES ? 0 : 10));
        /* 149 (19ED5) repeats the line; 148 (197CF) closes the menu. */
        CHECK(choose(window,149));
        CHECK(queued==before+2);
        CHECK(choose(window,148));
        CHECK(open_mixer(window));
    }
    SendMessageA(window,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(90*r.right/320,126*r.bottom/200));
    unsigned preview=queued;
    CHECK(preview);
    for (int row=0;row<13;++row) {
        if (row>=7 && row<10) continue;
        SendMessageA(window,WM_LBUTTONDOWN,MK_LBUTTON,
                     MAKELPARAM(190*r.right/320,(43+7*row)*r.bottom/200));
        SendMessageA(window,WM_LBUTTONUP,0,0);
        CHECK(queued==preview && options_open());
        CHECK(row<7 ? runtime.language==language_rows[row] : ui.captions==row-10);
    }
    SendMessageA(window,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(190*r.right/320,43*r.bottom/200));
    SendMessageA(window,WM_LBUTTONUP,0,0);
    CHECK(queued==preview && runtime.language==0);
    unsigned gain=ui.volume[0].level;
    SendMessageA(window,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(r.right/2,163*r.bottom/200));
    SendMessageA(window,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(60*r.right/320,98*r.bottom/200));
    SendMessageA(window,WM_LBUTTONUP,0,0);
    CHECK(ui.volume[0].level==gain);
    CHECK(!music_active() && (ui.audio_flags&16) && queued==preview);
    CHECK(room_mode() && queued==preview);
    CHECK(talk_row(window));
    CHECK(play_speaking() && queued==preview+1 && !music_active());
    /* 1D42F: row 0 advances the line. */
    tap_row(window,0);
    CHECK(queued==preview+2 && !music_active());
    finale_enter();
    CHECK(finale_running() && queued==preview+2 && (ui.audio_flags&16));
    finale_leave();
    /* the phrase is still shown */
    unsigned cursor=session.next_line;
    /* The left exit is closed here (13020 draws it disabled). */
    CHECK(exit_toward(window,3));
    CHECK(queued==preview+2 && session.next_line==cursor && play_speaking());
    CHECK(exit_toward(window,1));
    CHECK(!queued && speaker==-1 && room_mode() && world.room==5);
    /* A reply menu leaves Duncan's panel up. Only answering it starts
       the closing gesture, and a second click cannot replace the reply. */
    DialogueLine offer={3,1,241,1,4,0,0x530};
    speaker=3;
    world.reply=0;
    portrait_action(0x800+offer.phrase);
    /* 193DF's 190BD has installed 1F7E under Duncan's lines. */
    play_actor_commands(3);
    /* 1A252: the line's action 4 puts 1FFE up before the line shows. */
    show_command_menu(MENU_CHOICE,CLOSE_NONE);
    CHECK(play_react(&offer)==1);
    /* 1A03F finish_dialogue_line, which the scanned offer passes through,
       restarts 11AE7's clock (1C85B). */
    reset_portrait_idle_timer();
    CHECK(choose(window,149));
    CHECK(queued);
    uint32_t offer_hash=voice_hash;
    window_elapse(window,500);
    CHECK(play_speaking() && play_choice_pending() && session.action==0xa80);
    /* 19468: no next line while 1FFE waits. */
    tap(window,160,60);
    CHECK(play_speaking() && play_choice_pending() && session.action==0xa80);
    /* 1FFE: Argue, Accept, Refuse, What?. */
    CHECK(menu[0]==241 && menu[1]==239 && menu[2]==240 && menu[3]==149);
    /* 12496 commits before 1949F waits for the closing gesture. */
    tap_row(window,1);
    CHECK(world.reply==1);
    tap_row(window,2);
    CHECK(play_speaking() && !play_choice_pending() && world.reply==1 && session.action==0xa81);
    window_elapse(window,300);
    CHECK(actor_mode() && world.reply==1 && !session.action);
    /* 11AE7 polls the local actor panel, with the HUD left in place, and
       zooms 1770h ticks after the offer: 800 have passed. */
    CHECK(ui.portrait_id==3 && !portrait_zoom_view());
    zoom_ticks=zoom_changed=0;
    window_elapse(window,5199);
    CHECK(!portrait_zoom_view() && !zoom_ticks);
    window_elapse(window,1);
    /* 300-tick hold plus two or three six-tick steps (2789/278E). */
    CHECK(zoom_changed && (zoom_ticks==312 || zoom_ticks==318));
    CHECK(!portrait_zoom_view());
    /* 19ED5 repeats Duncan's last recording without submitting another
       answer or re-entering the dialogue interpreter. */
    cursor=session.next_line;
    unsigned before=lines;
    /* 1A7A5 closed the stream at the FFh cue; the device keeps its
       last blocks until 1A83F's 1AC14 replaces them. */
    CHECK(menu[2]==149 && menu[3]==148 && !test_voice_active());
    tap_row(window,2);
    CHECK(queued==before+1 && voice_hash==offer_hash && actor_mode());
    window_elapse(window,6000);
    CHECK(!portrait_zoom_view() && queued==before+1);
    CHECK(session.next_line==cursor && world.reply==1 && !session.action);
    tap_row(window,2);
    CHECK(queued==before+2 && voice_hash==offer_hash && menu[2]==149);
    tap_row(window,3);
    /* 197CF runs 1A7A5 only: DC2B clears and the device drains. */
    CHECK(room_mode() && !test_voice_active() && !play_repeat());

    /* 10E1F starts narration while the four commands are available.
       Repeating it toggles the recording without redrawing the face. */
    /* 10D8E runs the flash and the film to their ends. */
    session.defeat=3;
    window_elapse(window,1);
    CHECK(defeat_open() && queued && menu[3]==149 && !world.panel_frame);
    uint32_t first=voice_hash;
    unsigned initial=lines;
    tap_row(window,3);
    CHECK(defeat_open() && queued==initial+1 && first!=voice_hash);
    tap_row(window,3);
    CHECK(defeat_open() && queued==initial+2 && first==voice_hash);
    play_reset();
    CHECK(state_init());
    play_new();
    actors_relocate(0x2001,0x180);
    world.sites[0].first_troop=1;
    world.sites[0].equipment[0]=1;
    world.troops[0].next=world.troops[0].task=0;
    world.troops[0].gear=128;
    CHECK(play_room());
    CHECK(exit_toward(window,2));
    CHECK(room_mode() && world.harvester_visible && active_effect==EFFECT_EXTERIOR);
    /* The desert sheets leave 224..239 to PERS from the palace, so the
       companion faces (ICONES 65+id, bases 223/224) are not black. */
    unsigned lit=0;
    for (int i=224;i<240;++i) lit|=palette[i];
    CHECK(world.mode!=128 && lit);
    static uint8_t parked[320*152];
    memcpy(parked,page,sizeof parked);
    window_elapse(window,15);
    CHECK(!memcmp(parked,page,sizeof parked));
    window_elapse(window,1);
    CHECK(memcmp(parked,page,sizeof parked));
    CHECK(exit_toward(window,2));
    CHECK(!world.harvester_visible && !active_effect);
    world.stage=79;
    session_tail.flight_film=1; /* 142AA */
    session.cockpit_picker=0;
    CHECK(travel_ride(13));
    /* 14913 plays the film to its end: the worm's effect starts with
       it and is released once at frame 11; the flight stops it (147CA). */
    window_start_ride(window);
    CHECK(worm_effects==1 && releases==1);
    CHECK(play_in_flight() && !active_effect);
    play_reset();
    CHECK(state_init());
    play_new();
    actors_relocate(0x2001,0x180);
    CHECK(play_room());
    /* Row 152 opens the map, whose 167 (142E9) opens the picker; a press
       away from every site sets that course (1450E). */
    CHECK(choose(window,152) && play_map_screen());
    while (hud_view_frame(NULL)) window_elapse(window,3);
    CHECK(choose(window,167) && destination_open());
    unsigned prior=lines;
    int explored=0;
    for (int py=45;py<134 && !explored;++py)
        for (int px=81;px<241 && !explored;++px)
            if (!flight_pick(px,py) && flight_course(px,py)==8) {
                tap(window,px,py);
                explored=1;
            }
    CHECK(explored && heading==8 && !destination_open());
    /* 14537 speaks the course's name; the takeoff adds no line. */
    CHECK(play_in_flight() && active_effect==EFFECT_TAKEOFF && lines==prior+1);
    releases=0;
    window_elapse(window,259);
    CHECK(!releases);
    window_elapse(window,1);
    CHECK(releases==1 && session.aircraft_pose==13);
    CHECK(!session.flight_updates && menu[0]!=172);
    tap(window,130,171);
    CHECK(flying() && !destination_open() && !session.flight_updates && !session.flight_progress);
    window_elapse(window,259);
    CHECK(releases==1);
    window_elapse(window,1);
    CHECK(releases==2 && session.aircraft_pose==26);
    window_elapse(window,140);
    CHECK(!active_effect && session.flight_progress==1);

    play_reset();
    CHECK(state_init());
    play_new();
    CHECK(play_room());
    unsigned map_time=world.ticks, room_colours[16];
    memcpy(room_colours,palette,sizeof room_colours);
    CHECK(choose(window,152));
    CHECK(play_map_screen() && hud_view_frame(NULL));
    /* 15A56 leaves the low registers the rooms installed, so Paul's
       marker (ICONES 76, base 3) is not drawn in EGA colours. */
    CHECK(!memcmp(room_colours,palette,sizeof room_colours));
    window_elapse(window,119);
    CHECK(hud_view_frame(NULL) && world.ticks==map_time);
    window_elapse(window,1);
    CHECK(!hud_view_frame(NULL) && world.ticks==map_time);
    window_elapse(window,session.phase_remaining+1);
    CHECK(play_map_screen() && world.ticks==map_time+1);
    tap(window,45,178);
    CHECK((globe_open() && !globe_results_shown()) && menu[1]==177);
    tap_row(window,1);
    CHECK(globe_results_shown());
    memcpy(parked,page,sizeof parked);
    window_elapse(window,11);
    CHECK(!memcmp(parked,page,sizeof parked));
    window_elapse(window,1);
    CHECK(memcmp(parked,page,sizeof parked));
    window_elapse(window,session.phase_remaining+1);
    CHECK(globe_results_shown() && world.ticks==map_time+2);
    tap_row(window,1);
    CHECK((globe_open() && !globe_results_shown()));
    int lon,lat,turned;
    CHECK(globe_point(160,79,&lon,&lat));
    LPARAM east=MAKELPARAM(63*r.right/320,175*r.bottom/200);
    SendMessageA(window,WM_LBUTTONDOWN,MK_LBUTTON,east);
    CHECK((globe_open() && !globe_results_shown()) && globe_point(160,79,&turned,&lat) && turned!=lon);
    LPARAM desert=MAKELPARAM(321*r.right/640,159*r.bottom/400);
    SendMessageA(window,WM_MOUSEMOVE,0,desert);
    CHECK(menu[0]==(182|COMMAND_SELECTED) && !menu[1]);
    {
        /* 1BC90 takes 80 ticks. 15A50 follows with DNVGA 2A68,
           two initial runs and 18 sets of four waits at 2ACA. */
        uint32_t zoom_start=runtime.ticks;
        SendMessageA(window,WM_LBUTTONDOWN,MK_LBUTTON,desert);
        SendMessageA(window,WM_LBUTTONUP,0,desert);
        CHECK(play_map_screen() && !selected_site && runtime.ticks-zoom_start==80+2+18*4);
    }
    CHECK(ui.globe_longitude==turned && ui.globe_latitude==lat);
    {
        /* 1D792 copies 1C66 into the panel items, so on the map the globe
           item 1AE6 (22,161)-(68,196) is enabled; a left press calls its
           handler 1B8C6 open_globe_screen, which starts the globe at the map
           centre 197C/197E with the globe commands (1B83B) and record 2562. */
        unsigned expect[5];
        /* 204A with Results (B1h) on row 1 (1B941). */
        for (int i=0;i<5;++i) expect[i]=ui.globe_menu[i].text&MENU_TEXT;
        expect[1]=0xb1;
        uint16_t lon0=ui.globe_longitude;
        int16_t lat0=ui.globe_latitude;
        CHECK(hud_control_handler(45,178)==0xb8c6);
        tap(window,45,178);
        CHECK((globe_open() && !globe_results_shown()) && play_input_record()==INPUT_GLOBE && !memcmp(menu,expect,sizeof expect));
        int glon=0,glat=0,klon=0,klat=0;
        CHECK(globe_point(160,79,&glon,&glat));
        /* The same globe as the port's G key from the map centre. */
        /* 1BC81 turns the globe to the player and zooms from A0h,4Fh. */
        tap_row(window,0);
        window_elapse(window,80);
        CHECK(play_map_screen());
        uint16_t lon1=ui.globe_longitude;
        int16_t lat1=ui.globe_latitude;
        ui.globe_longitude=lon0;
        ui.globe_latitude=lat0;
        tap(window,45,178);
        CHECK((globe_open() && !globe_results_shown()) && globe_point(160,79,&klon,&klat) && klon==glon && klat==glat);
        tap_row(window,0);
        window_elapse(window,80);
        CHECK(play_map_screen());
        ui.globe_longitude=lon1;
        ui.globe_latitude=lat1;
    }
    tap(window,45,178);
    CHECK((globe_open() && !globe_results_shown()));
    /* 1BC84 centres 197C/197E on the player; like a press on the disc,
       the zoom's 15A3D draws the map at those coordinates. */
    tap_row(window,0);
    window_elapse(window,80);
    CHECK(play_map_screen() && !selected_site && world.mode==128 &&
          ui.globe_longitude==world.sites[world.site-1].longitude &&
          ui.globe_latitude==world.sites[world.site-1].latitude);
    {
        /* 1CCA. The up and right arrows move the detail centre by the
           145E steps, a press on the map's left edge takes the left
           arrow through 1D694, and the centre button 15B05 returns to
           the player. */
        uint16_t lon0=ui.globe_longitude;
        int lat0=ui.globe_latitude, up=lat0-12<-75 ? -75 : lat0-12;
        tap(window,275,166);
        CHECK(play_map_screen() && ui.globe_longitude==lon0 && ui.globe_latitude==up);
        tap(window,291,178);
        CHECK(ui.globe_longitude==(uint16_t)(lon0+4098) && ui.globe_latitude==up);
        tap(window,2,80);
        CHECK(ui.globe_longitude==lon0 && ui.globe_latitude==up);
        tap(window,276,178);
        CHECK(play_map_screen() && ui.globe_longitude==lon0 && ui.globe_latitude==lat0);
        /* 1EFB0 drops the E0 prefix, so a grey arrow is keypad 6 and 1DF1E
           only moves the pointer; no key selects another site. */
        int here=selected_site;
        LPARAM grey=1|(0x4d<<16)|(1<<24);
        SendMessageA(window,WM_KEYDOWN,VK_RIGHT,grey);
        SendMessageA(window,WM_KEYUP,VK_RIGHT,grey|(3u<<30));
        PRESS(VK_RIGHT);
        CHECK(play_map_screen() && selected_site==here);
    }
    {
        /* 1D8FE hit-tests the active panel on every left press, and a
           chief report leaves 1CCA there. Without the inset 18850 is 17B36
           and 15A9A: the strategy map and its commands come back. 18685
           reports only on the troop in 1954, so 17B36's 18770 always runs
           1878C here, whose set_command_menu closes the chief menu through
           18751: 17B58 ends the contact and clears DBE0, so the new map
           covers the report rectangle. */
        int id=world.site;
        Site *site=&world.sites[id-1];
        Troop saved=world.troops[0];
        unsigned first_id=site->first_troop, range=world.telepathy_range,
                 recruited=world.troops_recruited;
        Troop *t=world.troops;
        memset(t,0,sizeof *t);
        t->id=1;
        t->slot=1;
        t->task=16;
        t->population=153;
        t->location=(uint16_t)site_offset(site);
        t->latitude=site->latitude;
        t->longitude=site->longitude;
        site->first_troop=1;
        world.telepathy_range=65535;
        world.troops_recruited=1;
        CHECK(open_map(id) && play_contact(0)>0 && play_reporting());
        window_elapse(window,REPORT_DURATION+15);
        CHECK(play_reporting());
        static uint8_t report[64000];
        memcpy(report,page,sizeof report);
        int report_row=map_report_top(), lat0=ui.globe_latitude;
        tap(window,275,166);
        CHECK(play_map_screen() && ui.globe_latitude!=lat0 && !session.local_orders);
        unsigned expect[5];
        configure_strategy_map_commands(expect);
        CHECK(!memcmp(menu,expect,sizeof expect));
        CHECK(!play_reporting() && !ui.selected_troop && !map_in_report(10,report_row+10));
        int covered=1;
        for (int y=report_row;y<report_row+67;++y)
            covered&=!memcmp(page+320*y+5,report+320*y+5,227);
        CHECK(!covered);
        /* 18685 closes an open inset (158FA) before the report opens. */
        CHECK(open_map(id) && play_overlay(0) && play_contact(0)>0 && play_reporting() &&
              !(session.display_flags&0x40));
        window_elapse(window,REPORT_DURATION+15);
        CHECK(play_reporting());
        /* The globe item stays enabled under the report: 1B8C6 unwinds the
           chief menu (18751 ends the contact) and 15ADF leaves the map,
           closing the inset (46EB), before the globe opens at 197C. */
        uint16_t lon1=ui.globe_longitude;
        int16_t lat1=ui.globe_latitude;
        tap(window,45,178);
        int glon=0,glat=0,klon=0,klat=0;
        CHECK((globe_open() && !globe_results_shown()) && !play_reporting() && !ui.selected_troop &&
              play_input_record()==INPUT_GLOBE && globe_point(160,79,&glon,&glat));
        play_reset();
        CHECK(open_map(id));
        ui.globe_longitude=lon1;
        ui.globe_latitude=lat1;
        CHECK(play_globe(0,-1)>0 && globe_point(160,79,&klon,&klat) && klon==glon && klat==glat);
        play_reset(); /* Closes the contact and the inset. */
        world.troops[0]=saved;
        site->first_troop=(uint8_t)first_id;
        world.telepathy_range=(uint16_t)range;
        world.troops_recruited=(uint8_t)recruited;
        CHECK(open_map(id) && play_map_screen());
    }
    {
        /* 15C03 leaves the sites alone on hover. 15C76 opens 15FB0 on a
           click, with 20DA (89, 163) where Paul can take off, and 163
           closes it through 5F91. A click on the open site closes it. */
        int id=0,sx=0,sy=0;
        for (int y=8;y<148 && !id;y+=2)
            for (int x=8;x<312 && !id;x+=2) {
                int at=map_pick(x,y);
                if (at && at!=world.site && !map_troop_at(x,y)) { id=at; sx=x; sy=y; }
            }
        CHECK(id);
        int n=0;
        sx=sy=0;
        for (int y=4;y<148;++y)
            for (int x=4;x<316;++x)
                if (map_pick(x,y)==id) { sx+=x; sy+=y; ++n; }
        sx/=n;
        sy/=n;
        CHECK(map_pick(sx,sy)==id && !map_troop_at(sx,sy));
        unsigned strategy[5];
        memcpy(strategy,menu,sizeof strategy);
        int w=r.right,h=r.bottom;
        if (w*240>h*320) w=h*320/240;
        else h=w*240/320;
        LPARAM marker=MAKELPARAM((r.right-w)/2+((2*sx+1)*w)/640,(r.bottom-h)/2+((2*sy+1)*h)/400);
        SendMessageA(window,WM_MOUSEMOVE,0,marker);
        CHECK(play_map_screen() && !map_site_popup());
        tap(window,sx,sy);
        CHECK(play_map_screen() && map_site_popup()==id);
        if (play_site_menu()) {
            CHECK((menu[0]&COMMAND_ID)==89 && menu[1]==163 && !menu[2]);
            window_elapse(window,500);
            CHECK(play_site_menu() && map_site_popup()==id);
            const PanelBounds *row=&ui.command_rows[1].bounds;
            tap(window,(row->left+row->right)/2,(row->top+row->bottom)/2);
            CHECK(play_map_screen() && !play_site_menu() && !map_site_popup() &&
                  (menu[0]&COMMAND_ID)==(strategy[0]&COMMAND_ID));
        } else {
            CHECK(!memcmp(strategy,menu,sizeof strategy));
            tap(window,sx,sy);
            CHECK(play_map_screen() && !map_site_popup());
        }
    }
    world.overview_x=75;
    world.overview_y=15;
    CHECK(play_overlay(0));
    /* 15400 grows the inset from its toggle (1C0E8 transition 6, fifteen
       steps of three ticks) before 1555B presents it and input resumes. */
    window_elapse(window,15*15+15);
    CHECK(!map_popup_frame());
    LPARAM grip=MAKELPARAM(100*r.right/320,18*r.bottom/200);
    SendMessageA(window,WM_LBUTTONDOWN,MK_LBUTTON,grip);
    CHECK(GetCapture()==window && map_popup_frame());
    SendMessageA(window,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(0,0));
    CHECK(world.overview_x==5 && world.overview_y==5);
    SendMessageA(window,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(0,r.bottom+3));
    CHECK(!map_popup_frame());
    SendMessageA(window,WM_LBUTTONUP,0,MAKELPARAM(0,r.bottom+3));
    CHECK(play_map_screen() && world.overview_x==5 && world.overview_y==5);
    /* 15CB9 matches neither marker list with 46EB=C0 outside the
       inset. The first click closes it at 15CD0, then 15FB0 can
       present the site menu on a second click. */
    CHECK(map_in_overview(10,10) && !map_in_overview(240,80));
    tap(window,240,80);
    CHECK(play_map_screen() && !map_in_overview(10,10) && !map_site_popup());
    {
        /* Outside a large building 20DA offers 89 and 150DB takes off. */
        world.last_room=1;
        int id=0,n=0,sx=0,sy=0;
        for (int y=4;y<148 && !id;y+=2)
            for (int x=4;x<316 && !id;x+=2) {
                int at=map_pick(x,y);
                if (at && at!=world.site && !map_in_overview(x,y) && choose_cursor_shape(x,y)==1 && !map_troop_at(x,y)) id=at;
            }
        CHECK(id);
        for (int y=4;y<148;++y)
            for (int x=4;x<316;++x)
                if (map_pick(x,y)==id && !map_in_overview(x,y) && choose_cursor_shape(x,y)==1) { sx+=x; sy+=y; ++n; }
        sx/=n;
        sy/=n;
        {
            /* The pickable point nearest the centre of the marker. */
            int best=-1,bx=0,by=0;
            for (int y=4;y<148;++y)
                for (int x=4;x<316;++x)
                    if (map_pick(x,y)==id && !map_in_overview(x,y) && choose_cursor_shape(x,y)==1 && !map_troop_at(x,y)) {
                        int d=(x-sx)*(x-sx)+(y-sy)*(y-sy);
                        if (best<0 || d<best) { best=d; bx=x; by=y; }
                    }
            sx=bx;
            sy=by;
        }
        CHECK(map_pick(sx,sy)==id && !map_troop_at(sx,sy) && choose_cursor_shape(sx,sy)==1);
        const PanelBounds *fly=&ui.command_rows[0].bounds,*cancel=&ui.command_rows[1].bounds;
        tap(window,sx,sy);
        CHECK(play_map_screen() && !map_in_overview(10,10) && map_site_popup()==id && play_site_menu() &&
              (menu[0]&COMMAND_ID)==89 && menu[1]==163 && !menu[2]);
        window_elapse(window,500);
        tap(window,(cancel->left+cancel->right)/2,(cancel->top+cancel->bottom)/2);
        CHECK(play_map_screen() && !play_site_menu() && !map_site_popup() && (menu[0]&COMMAND_ID)==99);
        window_elapse(window,500);
        tap(window,sx,sy);
        CHECK(play_map_screen() && play_site_menu() && map_site_popup()==id);
        int grounded=(menu[0]&COMMAND_DISABLED)!=0;
        window_elapse(window,500);
        tap(window,(fly->left+fly->right)/2,(fly->top+fly->bottom)/2);
        if (grounded) CHECK(play_map_screen() && play_site_menu());
        else CHECK(play_in_flight() && world.flight &&
                   world.travel_destination==0xe4+28*id && !map_site_popup());
    }
    return 1;
}

int main(void)
{
    return WinMain(GetModuleHandleA(NULL),NULL,"--smoke-test",SW_HIDE);
}
