/* Emit native cases for tools/check_waits.py: the waits 1E387
   wait_ticks, 1E3A0 wait_ticks_with_updates, 1DD63 check_skip_input,
   1DDB0 wait_for_ticks_or_input, 1E353 call_with_minimum_delay, 1ABA9
   wait_special_voice and 1ABD5 wait_for_voice, then 11AE7
   idle_portrait_poll (and its shared RET 11B0C), 1DF1E
   poll_pointer_input, 1AC90/1AC97 set_music_order and 11B0D
   poll_game_clock.

   The window's tick advances CE7A by one and applies the case's scripted
   make code and voice end at the same count, as the DOS check does at
   each spin read. Timed callbacks log their firing and some move CE7A
   themselves. The probe includes play.c and dispatch.c for their static
   routines. Records start with a tag byte; 0 ends the trace.

   1A7C2 update_dialogue_voice is a RET here, as in the DOS check
   (check_voicecall compares it), so only the scripted DC2B end stops
   1ABD5. */
#include "../src/portrait.h"
static void probe_update_dialogue_voice(void) {}
#define update_dialogue_voice probe_update_dialogue_voice
#include "../src/play.c"
#include "../src/dispatch.c"
#undef update_dialogue_voice
#include "dos_image.h"
#include "state.h"
#include "archive.h"
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static uint32_t seed=0x3a91c5u;

static unsigned rnd(unsigned n)
{
    seed=seed*1103515245u+12345u;
    return (seed>>8)%n;
}

static void put_word(unsigned value)
{
    putchar(value&255);
    putchar(value>>8&255);
}

static void put_bytes(const void *data,size_t n)
{
    fwrite(data,1,n,stdout);
}

/* The scripted IRQ: COUNT ticks since the case began. */
static unsigned count, key_tick, key, voice_end, voice_on, voice_mode;

static void probe_tick(void)
{
    ++runtime.ticks;
    ++count;
    if (count==key_tick) runtime.scan_code=(uint8_t)key;
    if (count==voice_end) {
        voice_on=0;
        if (voice_mode) clear_voice_active();
    }
}

static int probe_voice_active(void)
{
    return (int)voice_on;
}

static int probe_skip_input(void)
{
    return 0;
}

static uint8_t log_fired[1024];
static unsigned log_count, bumps, bp_ticks;

static void fire(unsigned i)
{
    if (log_count<sizeof log_fired) log_fired[log_count++]=(uint8_t)i;
    if (bumps>>i&1) ++runtime.ticks;
}

static void fire0(void) { fire(0); }
static void fire1(void) { fire(1); }
static void fire2(void) { fire(2); }
static void fire3(void) { fire(3); }
static void fire4(void) { fire(4); }
static const TimerCallback loggers[5]={fire0,fire1,fire2,fire3,fire4};

static void probe_bp(void)
{
    runtime.ticks+=bp_ticks;
}

/* Make codes other than P (19h), which 1DE7B would act on. */
static unsigned random_key(void)
{
    static const uint8_t keys[]={1,0x1c,0x39,0x10,0x2c,0x48,0x50};
    if (rnd(2)) return keys[rnd(sizeof keys)];
    unsigned k;
    do k=1+rnd(255); while (k==0x19);
    return k;
}

static void setup_case(void)
{
    uint16_t ticks=(uint16_t)(rnd(4) ? rnd(65536) : 0xffe0+rnd(32));
    runtime.ticks=ticks;
    runtime.callbacks.count=0;
    runtime.callbacks.frame=0;
    unsigned n=rnd(6);
    bumps=0;
    for (unsigned i=0;i<n && i<5;++i) {
        uint16_t period=(uint16_t)rnd(9);
        add_timed_callback(period,(uint16_t)(0xf420+2*i),loggers[i]);
        runtime.callbacks.entries[i].elapsed=(uint16_t)rnd(period+2u);
        if (!rnd(4)) bumps|=1u<<i;
    }
    runtime.callbacks.last_tick=(uint16_t)(ticks-rnd(10));
    ui.opening=(uint8_t)rnd(2);
    runtime.scan_code=(uint8_t)(rnd(3) ? 0 : random_key());
    runtime.escape_key=(uint8_t)rnd(2);
    key_tick=rnd(2) ? 1+rnd(40) : 0;
    key=random_key();
    voice_end=0;
    voice_on=0;
    voice_mode=0;
    count=0;
    log_count=0;
    bp_ticks=0;
    world.combat_cycle=(uint16_t)rnd(65536);
}

static void put_state(void)
{
    put_word((uint16_t)runtime.ticks);
    putchar(runtime.scan_code);
    putchar(runtime.escape_key);
    put_bytes(&runtime.callbacks,sizeof runtime.callbacks);
    put_word(random_word_state());
    put_word(world.combat_cycle);
    putchar(test_voice_active());
}

/* Tag, AX, the extra word (BP ticks or voice end), voice flags, the
   scripted key, the callback bumps, the state before, the result, the
   state after and the callbacks that ran. */
static void put_head(unsigned tag,unsigned ax,unsigned extra,unsigned flags)
{
    putchar((int)tag);
    put_word(ax);
    put_word(extra);
    putchar((int)flags);
    put_word(key_tick);
    putchar((int)key);
    putchar((int)bumps);
    putchar(ui.opening);
    put_state();
}

static void put_tail(int result)
{
    putchar(result);
    put_state();
    put_word(log_count);
    put_bytes(log_fired,log_count);
}

static void run_wait(unsigned tag)
{
    setup_case();
    unsigned ax=0, extra=0, flags=0;
    int result=0;
    switch (tag) {
    case 1: ax=rnd(40); break;
    case 2: ax=1+rnd(40); break;
    case 4: ax=rnd(60); break;
    case 5: ax=rnd(40); extra=bp_ticks=rnd(4) ? rnd(12) : rnd(60); break;
    case 6: /* bit 0 the device (DBC8), 1 DC2B, 2 the voice (3821) */
        voice_on=rnd(5)!=0;
        flags=(rnd(4)!=0)|(rnd(4)!=0)<<1|voice_on<<2;
        extra=voice_end=rnd(3) ? 1+rnd(60) : rnd(2) ? 990+rnd(20) : 0;
        break;
    case 7: /* bit 1 DC2B, cleared at the voice end */
        voice_mode=1;
        flags=(rnd(5)!=0)<<1;
        extra=voice_end=1+rnd(60);
        break;
    }
    if (tag==6 || tag==7) {
        if (flags&2) begin_film_voice();
        else clear_voice_active();
        mixer_devices(flags&1 ? MIXER_DEVICE : 0,0);
    }
    put_head(tag,ax,extra,flags);
    switch (tag) {
    case 1: wait_ticks(ax); break;
    case 2: wait_ticks_with_updates(ax); break;
    case 3: result=check_skip_input(); break;
    case 4: result=wait_for_ticks_or_input(ax); break;
    case 5: result=call_with_minimum_delay(probe_bp,ax); break;
    case 6: wait_special_voice(); break;
    case 7: wait_for_voice(); break;
    }
    put_tail(result);
    clear_voice_active();
}

static uint8_t image[0x3cbc];

static void put_image(void)
{
    dos_data_segment(image,&world,&ui);
    put_bytes(image,sizeof image);
    put_bytes(&session,sizeof session);
}

/* 11AE7: the active menu, CE7A and the 476E..4772 timer. */
static void run_idle(void)
{
    static const uint16_t tables[]={MENU_CONVERSATION,MENU_CONVERSATION,MENU_ROOM,MENU_CHOICE,MENU_GEAR};
    uint16_t ticks=(uint16_t)rnd(65536);
    runtime.ticks=ticks;
    unsigned depth=rnd(7);
    ui.menu_top=(uint16_t)(MENU_STACK+MENU_STACK_ENTRY*depth);
    ui.menu_stack[depth].table=tables[rnd(5)];
    session.idle_poll=(uint16_t)(rnd(3) ? rnd(65536) : ticks);
    session.idle_period=(uint16_t)(rnd(2) ? 0x1770 : rnd(200));
    session.idle_start=(uint16_t)(ticks-(rnd(2) ? rnd(2u*session.idle_period+2) : rnd(65536)));
    putchar(8);
    put_word(ticks);
    put_word(ui.menu_top);
    put_word(ui.menu_stack[depth].table);
    put_word(session.idle_start);
    put_word(session.idle_poll);
    put_word(session.idle_period);
    int status=idle_portrait_poll();
    putchar(status!=0);
    put_word(session.idle_start);
    put_word(session.idle_poll);
    put_word(session.idle_period);
}

/* 11B0D with 12B2A taking no action: a gate, Emperor timing short of
   12BB8 or no location message at 12B53. Only gates that 12B2A tests
   before 1F0E run the pending update, which DOS cuts at 11B40. */
static void run_clock(void)
{
    uint16_t ticks=(uint16_t)rnd(65536);
    runtime.ticks=ticks;
    runtime.message_time=(uint16_t)(ticks-rnd(2000));
    clear_voice_active();
    unsigned kind=rnd(6);
    int display=1;
    world.stage=(uint8_t)rnd(200);
    ui.time_paused=0;
    session.defeat=session.scripted_scene=world.flight=0;
    world.current_view&=0x7f;
    session.phase_pending=0;
    world.desert_exposure=(uint8_t)rnd(256);
    world.desert_warning=(uint8_t)rnd(256);
    unsigned depth=rnd(7);
    ui.menu_top=(uint16_t)(MENU_STACK+MENU_STACK_ENTRY*depth);
    ui.menu_stack[depth].table=rnd(3) ? MENU_ROOM : MENU_CONVERSATION;
    switch (kind) {
    case 0: begin_film_voice(); session.phase_pending=(uint8_t)rnd(3); break;
    case 1: ui.time_paused=(uint8_t)(1+rnd(255)); session.phase_pending=(uint8_t)rnd(3); break;
    case 2: world.stage=(uint8_t)(200+rnd(56)); session.phase_pending=(uint8_t)rnd(3); break;
    case 3:
        display=0;
        session.phase_pending=(uint8_t)rnd(3);
        switch (rnd(5)) {
        case 0: world.stage=(uint8_t)rnd(20); break;
        case 1: session.defeat=(uint8_t)(1+rnd(255)); break;
        case 2: session.scripted_scene=(uint8_t)(1+rnd(255)); break;
        case 3: world.flight=(uint8_t)(1+rnd(255)); break;
        default: world.current_view|=0x80; break;
        }
        break;
    case 4:
        world.stage=20;
        world.followers=0;
        world.current_type=255;
        switch (rnd(3)) {
        case 0: world.followers=(uint16_t)(1+rnd(65535)); break;
        case 1: world.current_type=(uint8_t)rnd(255); break;
        default: runtime.message_time=(uint16_t)(ticks-rnd(1000)); break;
        }
        break;
    default:
        world.stage=(uint8_t)(21+rnd(179));
        world.location_message_count=0;
        break;
    }
    putchar(9);
    putchar(display);
    put_word(ticks);
    put_word(runtime.message_time);
    putchar(test_voice_active());
    put_image();
    poll_game_clock(display);
    putchar(session.phase_pending);
    putchar(world.desert_exposure);
    putchar(world.desert_warning);
    putchar(test_voice_active());
    clear_voice_active();
}

/* 1DF1E with the int 33h function 3 sample of the window and no
   direction key down: random fire keys, DC57 and DC35. */
static void run_pointer(void)
{
    int x=(int)rnd(320), y=(int)rnd(200);
    uint8_t buttons=(uint8_t)rnd(256);
    static const uint8_t held[]={0,0,1,0x80,0x81};
    runtime.space_key=held[rnd(5)];
    runtime.enter_key=held[rnd(5)];
    runtime.keypad_enter=held[rnd(5)];
    runtime.fire_keys=(uint8_t)(rnd(4) ? rnd(2) : rnd(256));
    runtime.buttons=(uint16_t)(rnd(65536));
    runtime.pointer_x=(int16_t)rnd(65536);
    runtime.pointer_y=(int16_t)rnd(65536);
    putchar(10);
    put_word((unsigned)x);
    put_word((unsigned)y);
    putchar(buttons);
    putchar(runtime.space_key);
    putchar(runtime.enter_key);
    putchar(runtime.keypad_enter);
    putchar(runtime.fire_keys);
    put_word(runtime.buttons);
    put_word((uint16_t)runtime.pointer_x);
    put_word((uint16_t)runtime.pointer_y);
    set_pointer_input(x,y,buttons);
    poll_pointer_input();
    put_word(runtime.buttons);
    put_word((uint16_t)runtime.pointer_x);
    put_word((uint16_t)runtime.pointer_y);
    putchar(runtime.fire_keys);
}

/* 1AC90 and 1AC97 on a random command menu stack, playlist, 3810 and
   seeds, then the window's start_music (music_mode) with the music
   device present: DS:0000..3CBB, DCE4..DCE8, the drawn rows, CE7A and
   the 1E3DF seed before; the tables and stack 1F0E..21DB, DCE4..DCE8,
   the rows, 2943, 3810, 2788, the slide, the playlist 37FA..3803, the
   1E3DF seed and the track started after. */
static void put_menus(void)
{
    putchar((uint8_t)runtime.menu_page);
    putchar(runtime.more_row);
    putchar(runtime.menu_transition);
    putchar(runtime.hover_row);
    putchar(runtime.menu_rows);
    for (unsigned i=0;i<5;++i) put_word(menu[i]);
}

static void ignore_music(uint32_t message)
{
    (void)message;
}

static void run_music_order(void)
{
    static const uint16_t tables[]={MENU_MUSIC_ORDER,MENU_OPTIONS,MENU_ROOM,MENU_CONVERSATION,
                                    MENU_GEAR,MENU_SAVE,MENU_EXIT,MENU_CHOICE};
    static const uint8_t modes[]={0,1,3};
    unsigned depth=1+rnd(7);
    ui.menu_stack[0].table=MENU_ROOM;
    ui.menu_stack[0].close=CLOSE_NONE;
    for (unsigned i=1;i<7;++i) {
        ui.menu_stack[i].table=tables[rnd(sizeof tables/sizeof *tables)];
        ui.menu_stack[i].close=rnd(2) ? CLOSE_NONE : NEAR_RETN;
    }
    ui.menu_top=(uint16_t)(MENU_STACK+MENU_STACK_ENTRY*(depth-1));
    static const uint8_t transitions[]={0,1,0x80,0x81,0x7f};
    runtime.menu_transition=transitions[rnd(5)];
    runtime.menu_page=(int8_t)(rnd(3)==0 ? 0 : rnd(2) ? 0x10 : 0x90);
    runtime.more_row=(uint8_t)(rnd(2) ? 0xff : rnd(5));
    runtime.hover_row=(uint8_t)rnd(256);
    runtime.menu_rows=(uint8_t)rnd(6);
    runtime.pointer_x=runtime.pointer_y=0;
    for (unsigned i=0;i<5;++i) menu[i]=(uint16_t)rnd(65536);
    motion_pending=0;
    ui.audio_flags=(uint8_t)rnd(256);
    ui.music_mode=modes[rnd(3)];
    ui.time_paused=(uint8_t)rnd(3);
    for (unsigned i=0;i<9;++i) ui.playlist[i]=(uint8_t)(1+i);
    for (unsigned i=8;i;--i) {
        unsigned j=rnd(i+1);
        uint8_t t=ui.playlist[i]; ui.playlist[i]=ui.playlist[j]; ui.playlist[j]=t;
    }
    ui.playlist[9]=0xff;
    runtime.ticks=(uint16_t)rnd(65536);
    int shuffle=(int)rnd(2);
    mixer_devices(0,MIXER_DEVICE);
    allocate_music_buffer();
    putchar(11);
    putchar(shuffle);
    put_word((uint16_t)runtime.ticks);
    put_word(random_range_state());
    dos_data_segment(image,&world,&ui);
    put_bytes(image,sizeof image);
    put_menus();
    int status=set_music_order(shuffle);
    music_mode((unsigned)(status-DISPATCH_MUSIC),ignore_music);  /* win32 start_music */
    dos_data_segment(image,&world,&ui);
    put_bytes(image+0x1f0e,0x21dc-0x1f0e);
    put_menus();
    putchar(image[0x2943]);
    putchar(image[0x3810]);
    putchar(image[0x2788]);
    putchar(motion_pending);
    put_bytes(image+0x37fa,10);
    put_word(random_range_state());
    putchar((uint8_t)music_track());
    music_stop();
    mixer_devices(0,0);
}

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init()) return 1;
    static const PlayWaits probe_waits={
        .tick=probe_tick,.voice_active=probe_voice_active,.skip_input=probe_skip_input
    };
    play_set_waits(&probe_waits);
    static World saved_world;
    static Interface saved_ui;
    static Session saved_session;
    saved_world=world;
    saved_ui=ui;
    saved_session=session;
    for (unsigned tag=1;tag<=7;++tag)
        for (unsigned i=0;i<300;++i) run_wait(tag);
    for (unsigned i=0;i<600;++i) run_idle();
    for (unsigned i=0;i<600;++i) run_pointer();
    for (unsigned i=0;i<600;++i) run_music_order();
    for (unsigned i=0;i<600;++i) {
        world=saved_world;
        ui=saved_ui;
        session=saved_session;
        run_clock();
    }
    putchar(0);
    game_shutdown();
    archive_close();
    return ferror(stdout);
}
