#include "transmission.h"
#include "console.h"
#include "dispatch.h"
#include "effects.h"
#include "game.h"
#include "hud.h"
#include "location.h"
#include "messages.h"
#include "play.h"
#include "portrait.h"
#include "state.h"
#include "transition.h"
#include <string.h>

enum { IDLE, SIGNAL, CONNECT, SHOW, CANCEL };
static int phase;
static unsigned sender, frame, delay, cue, sound;
/* Port: 1ABA9 begins after the signal frames, not when speech starts. */
static unsigned voice_wait;

static int waiting_for_voice(unsigned ticks,int speaking)
{
    if (!speaking || ticks>=1000-voice_wait) return 0;
    voice_wait+=ticks;
    return 1;
}
static uint8_t connected[64000], destination[64000];
static unsigned connected_colors[256], destination_colors[256];

void transmission_reset(void)
{
    /* Port: a reset can interrupt 128A1 before play_message_line. */
    if (phase==CONNECT || phase==SHOW) message_close();
    if (phase==CANCEL) session.skip_reactions=0;
    phase=IDLE;
    cue=sound=0;
}

int transmission_busy(void)
{
    return phase!=IDLE;
}

unsigned transmission_voice(void)
{
    unsigned id=cue;
    cue=0;
    return id;
}

unsigned transmission_effect(void)
{
    unsigned id=sound;
    sound=0;
    return id;
}

/* 1285C..1289E: 1FC3 (the page) starts at 0 and 1FC4 takes 78h plus the
   actor of each message of the kind (DB), newest first, with 1290B; then
   Cancel (A3h, 129D4) and the end word, and show_command_menu (1FC2,
   0F66). Port: the list goes up once the signal has played. */
static void list_senders(void)
{
    MenuEntry *di=ui.transmission_list;
    unsigned n=message_count(world.read_transmission);   /* at most ten */
    ui.transmission_list_header.page=0;
    for (unsigned i=0;i<n;++i) {
        di[i].text=(uint16_t)(120+message_actor(world.read_transmission,i));
        di[i].handler=NEAR_READ_TRANSMISSION;
    }
    di[n].text=163;
    di[n].handler=NEAR_CANCEL_TRANSMISSIONS;
    if (n+1<11) di[n+1].text=0;
    else ui.transmission_list_end=0;
    show_command_menu(MENU_TRANSMISSION_LIST,CLOSE_NONE);
}

/* 1283A, 1283E. The prompt and twenty signal frames overlap. */
int play_messages(int read)
{
    if (!message_count(read)) return play_room();
    world.read_transmission=read ? 255 : 0;
    cue=0x2a+(world.read_transmission!=0);      /* 12848 */
    erase_current_portrait();                   /* 1284B */
    phase=SIGNAL;
    frame=delay=voice_wait=0;
    return console_draw(page,palette) && console_indicator(page,palette,2) &&
           console_signal(page,palette,0) ? 1 : -1;
}

/* 128A1 show_message_sender. Store 47A9 before 12795 starts. */
static int show_message_sender(void)
{
    cue=0x1a+sender;                             /* 12967 */
    session.interruption=(uint8_t)sender;
    phase=CONNECT;
    frame=delay=voice_wait=0;
    return console_connect(page,palette,0) ? 1 : -1;
}

static int hide_message_sender(void);

/* 1290B, the handler of the senders of 1FC2: row CX plus the page
   (1FC3/4) counts the messages of the kind from the newest. */
int play_read(unsigned row)
{
    if (phase!=IDLE || !transmissions_open()) return 0;
    unsigned selected=(unsigned)(uint8_t)ui.transmission_list_header.page/4+row;
    int actor=message_select(world.read_transmission,selected);
    if (actor<0) return 0;
    sender=(unsigned)actor;
    if (sender==session.interruption) return play_message_line(); /* 1295C */
    if (!hide_message_sender()) return -1;                       /* 1295F */
    return show_message_sender();                                 /* 12962 */
}

int transmission_cancel(void)
{
    phase=CANCEL;
    cue=0x29;
    session.skip_reactions=0xff;               /* 129DA */
    voice_wait=0;
    return 1;
}

/* 128A1's transition 08h from the connected console to the sender. */
static void scatter(unsigned ticks)
{
    memcpy(page,destination,sizeof destination);
    memcpy(palette,destination_colors,sizeof destination_colors);
    transition_draw(8,ticks*5,0,connected,connected_colors,page,palette);
}

/* 128B5: effect 0Ah, then the sender (47A9) over the console on the
   front page 129AF selects. */
static int draw_sender(unsigned actor)
{
    play_effect(EFFECT_CONNECT);                          /* 128BB AL 0Ah */
    return console_sender(page,palette,actor);            /* 128C0..128DE */
}

/* 127B6 with D816 as 12773 counts it down. */
static unsigned connection_step;
static int connection_ok;
static void disconnect_frame(void)
{
    if (!console_disconnect(page,palette,CONSOLE_DISCONNECT_FRAMES-1-connection_step))
        connection_ok=0;
}

/* 12773: effect 9, the frames D816 4..0 through 1E353 (127B6, nine
   ticks each), then 1274E redraws the idle console. */
static int disconnect_console(void)
{
    play_effect(EFFECT_DISCONNECT);                       /* 12779 */
    connection_ok=1;
    connection_step=CONSOLE_DISCONNECT_FRAMES-1;          /* 1277E */
    for (;;) {
        call_with_minimum_delay(disconnect_frame,CONSOLE_FRAME_TICKS); /* 12784 */
        if (!connection_step--) break;                    /* 1278D DEC, JNS */
    }
    return connection_ok && console_draw(page,palette);  /* 12793 */
}

/* 1C108 with AL 8 and BP 12DD3: the communications room drawn while
   47A9 still holds the sender, scattered over the front page. 12DD3's
   137B2 draws the location only: the panel keeps the room's arrows,
   which the transmission left alone. */
static int scatter_to_room(void)
{
    memcpy(connected,page,sizeof connected);
    memcpy(connected_colors,palette,sizeof connected_colors);
    if (!location_draw(page,palette,world.site,world.room,-2)) return 0;
    memcpy(destination,page,sizeof destination);
    memcpy(destination_colors,palette,sizeof destination_colors);
    for (unsigned t=0;t<FAST_SCATTER_MS;t+=5) {
        memcpy(page,destination,sizeof destination);
        memcpy(palette,destination_colors,sizeof destination_colors);
        transition_draw(8,t,0,connected,connected_colors,page,palette);
        wait_irq();
    }
    memcpy(page,destination,sizeof destination);
    memcpy(palette,destination_colors,sizeof destination_colors);
    return 1;
}

/* 128E1: 1215F for type 0Ch, then only with a sender in 47A9: 1C49A,
   47A6 FFh, the transition to 12DD3, 47A9 0 and 12773. */
static int hide_message_sender(void)
{
    if (!message_hide_sender()) return 1;                 /* 128E1..128F0 */
    session.skip_reactions=0xff;                          /* 128F5 */
    if (!scatter_to_room()) return 0;                     /* 128FA..128FF */
    session.skip_reactions=0;                             /* 12DD3's 135AD takes 47A6 */
    session.interruption=0;                               /* 12902 */
    return disconnect_console();                          /* 12907 */
}

/* 12999 (12993 with AL 6, 12997 with AL 0). The unread snapshot is
   taken even for a redundant close; the event AL is only written at
   129BE, after 128E1 returns. The back page's direction panel is the
   line's when 12DD3 shows it at 129C7 (12EB2's items go to the front
   page, 1D200); the port's 197CF and 12EB2 redraw it. */
int transmission_disconnect(int event)
{
    uint8_t panel[PANEL_HEIGHT][PANEL_WIDTH];
    world.previous_unread_count=world.unread_transmissions; /* 12999 */
    if (!session.interruption) return 0;                  /* 129A1 */
    for (int y=0;y<PANEL_HEIGHT;++y)
        memcpy(panel[y],page+320*(PANEL_TOP+y)+PANEL_LEFT,PANEL_WIDTH);
    /* Port: 197CF takes the sender from 47C4 (and 47A2), which the
       port's speaker leaves unset through the line. */
    if (session.speaker<16) speaker=session.speaker;
    if (close_conversation()<0) return -1;                /* 129A9 197CF */
    clear_dialogue_rect_markers();                        /* 129AC 198F5 */
    if (!draw_sender(session.interruption)) return -1;    /* 129AF 1C08E, 128B5 */
    if (!hide_message_sender()) return -1;                /* 129B5 */
    world.transmission_type=0;                            /* 129B8 */
    world.event=(uint8_t)event;                           /* 129BE */
    return finish_transmission(panel);                         /* 129C1..129D1 */
}

/* Consume every nine-tick signal update even if presentation is late.
   Each call to console_signal advances the shared random stream. */
int transmission_tick(unsigned ticks,int speaking)
{
    while (phase!=IDLE) {
        if (phase==CANCEL) return waiting_for_voice(ticks,speaking) ? 0 : play_room();
        unsigned interval=phase==SHOW ? FAST_SCATTER_MS/5 : CONSOLE_FRAME_TICKS;
        unsigned step=ticks<interval-delay ? ticks : interval-delay;
        ticks-=step;
        delay+=step;
        if (phase==SHOW) scatter(delay);
        if (delay<interval) return 0;
        if (phase==SIGNAL || phase==CONNECT) {
            unsigned end=phase==SIGNAL ? CONSOLE_SIGNAL_FRAMES : CONSOLE_CONNECT_FRAMES;
            if (frame+1<end) {
                ++frame;
                if (!(phase==SIGNAL ? console_signal(page,palette,frame) :
                                     console_connect(page,palette,frame))) return -1;
            } else {
                if (waiting_for_voice(ticks,speaking)) return 0; /* 12814 / 128AA */
                if (phase==SIGNAL) {
                    phase=IDLE;
                    if (!console_indicator(page,palette,1)) return -1;
                    message_clear_reminders();                /* 12851 */
                    memset(session.anchors,0xff,sizeof session.anchors); /* 12854 */
                    world.message_actor=0;                    /* 12857 */
                    list_senders();
                    return 1;
                }
                memcpy(connected,page,sizeof connected);
                memcpy(connected_colors,palette,sizeof connected_colors);
                memcpy(destination,page,sizeof destination);
                memcpy(destination_colors,palette,sizeof destination_colors);
                if (!console_sender(destination,destination_colors,sender)) return -1;
                sound=EFFECT_CONNECT;
                phase=SHOW;
                scatter(0);
            }
        } else if (phase==SHOW) {
            phase=IDLE;
            return play_message_line();
        }
        delay=0;
        if (!ticks) return 0;
    }
    return 0;
}
