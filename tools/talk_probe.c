/* Emit native conversation and voice state for tools/check_talk.py: the
   voice bases of 1CFB9, the phrase bank of 1D00F, the voice file name
   of 1A8BC with 1A8B1, and the state changes of 198F5, 19901, 1C85B,
   1A7A5 (with 1ABC6), 19B8B and 198E6, and the mailbox selection of
   1290B (message_select as play_read calls it). Kind 6 runs 11071
   emperor_begin (with 12090 and 120D2) on a random world and the D824
   seed, and 19B09 install_portrait_digits (with 18A23) for random
   amounts.

   The probe includes portrait.c for its statics. Each state record
   carries DS:0000..3CBB, Session, the line voice at DC26 and the
   animation words before and after the native call. */
#include "phrase.h"
#include "../src/portrait.c"
#include "dos_image.h"
#include "messages.h"
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static uint32_t seed=0x13572468u;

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

/* 47CE remaining, 47D1 flags and 47C6 the running strip. */
static void emit_state(void)
{
    static uint8_t ds[0x3cbc];
    dos_data_segment(ds,&world,&ui);
    fwrite(ds,1,sizeof ds,stdout);
    fwrite(&session,1,sizeof session,stdout);
    fwrite(&line_voice,1,sizeof line_voice,stdout);
    put_word((unsigned)remaining);
    putchar(flags&255);
    put_word(next_frame ? 1 : 0);
    put_word((uint16_t)runtime.ticks);
}

static void randomize(void)
{
    ui.viewport.flags=(uint16_t)rnd(65536);
    ui.portrait.flags=(uint16_t)rnd(65536);
    ui.caption.flags=(uint16_t)rnd(65536);
    ui.conversation_menu[0].text=rnd(2) ? 0x90 : 0x9f;
    session.phrase_shown=(uint16_t)rnd(65536);
    session.first_room_actor=(uint16_t)rnd(65536);
    session.portrait_frame=(uint16_t)rnd(65536);
    session.mirror_portraits=(uint8_t)rnd(256);
    session.idle_start=(uint16_t)rnd(65536);
    session.idle_period=(uint16_t)rnd(65536);
    runtime.ticks=rnd(65536);
    line_voice.cue=(uint16_t)rnd(65536);
    line_voice.mouth_row=(uint16_t)rnd(65536);
    line_voice.last_cue=(uint8_t)rnd(256);
    line_voice.started=(uint8_t)(rnd(2) ? rnd(256) : 0);
    line_voice.start=(uint16_t)rnd(65536);
    line_voice.fraction=(uint16_t)rnd(65536);
    line_voice.place=(uint16_t)rnd(65536);
    remaining=(int)rnd(65536);
    flags=rnd(256);
    next_frame=rnd(2);
}

static void state_query(unsigned op)
{
    randomize();
    putchar(4);
    putchar(op);
    emit_state();
    switch (op) {
    case 0: clear_dialogue_rect_markers(); break;  /* 198F5 */
    case 1: clear_previous_phrase(); break;        /* 19901 */
    case 2: reset_portrait_idle_timer(); break;    /* 1C85B */
    case 3: stop_dialogue_voice(); break;          /* 1A7A5 */
    case 4: stop_portrait_animation(); break;      /* 19B8B */
    default: portrait_close(); break;              /* 198E6 */
    }
    emit_state();
}

/* 1290B: the senders list row CX plus 1FC3/4 picks the newest message
   of the kind DB. Rows stay below message_count, as the menu offers. */
static void mailbox_query(void)
{
    randomize();
    for (unsigned i=0;i<20;i+=2) {
        world.transmissions[i]=(uint8_t)(rnd(16)|(rnd(2) ? 0x80 : 0));
        world.transmissions[i+1]=(uint8_t)(rnd(3) ? rnd(16) : rnd(256));
    }
    if (!rnd(4)) world.transmissions[0]=(uint8_t)(11|(rnd(2) ? 0x80 : 0));
    world.transmission_count=(uint8_t)(1+rnd(10));
    world.unread_transmissions=(uint8_t)rnd(256);
    world.shipment_flags=(uint8_t)rnd(256);
    world.transmission_type=(uint8_t)rnd(256);
    world.read_transmission=rnd(2) ? 0xff : 0;
    unsigned n=message_count(world.read_transmission);
    if (!n) {
        world.transmissions[2*(world.transmission_count-1)]^=0x80;
        n=1;
    }
    unsigned index=rnd(n), page=rnd(index+1);
    ui.transmission_list_header.page=(uint8_t)(4*page+rnd(4));
    unsigned row=index-page;
    putchar(5);
    putchar(row);
    emit_state();
    int actor=message_select(world.read_transmission,
                             (unsigned)(uint8_t)ui.transmission_list_header.page/4+row);
    emit_state();
    putchar(actor&255);
}

static void poke(unsigned at,unsigned value)
{
    ((uint8_t *)&world)[at]=(uint8_t)value;
}

static void direct_query(unsigned op)
{
    randomize();
    for (unsigned i=0;i<0x2c;++i) poke(0x1190+i,rnd(256));
    poke(0x1190,rnd(11));
    poke(0x0a,rnd(256)); poke(0xbe,rnd(256)); poke(0xbf,rnd(256));
    poke(0xc3,rnd(4) ? rnd(8) : rnd(256));
    world.ticks=(uint16_t)(rnd(2) ? rnd(0x1000) : rnd(65536)); /* AH of 12090 */
    world.smuggler_debt=(uint16_t)(rnd(2) ? rnd(65536) : rnd(1000));
    world.trade_price=(uint8_t)rnd(256);
    session.action_detail=(uint16_t)rnd(28);
    putchar(6);
    putchar(op);
    emit_state();
    put_word(random_masked_state());
    if (op==0) {
        emperor_begin();
        emit_state();
        put_word(random_masked_state());
    } else if (op==2) {
        /* 188AF with AX zero returns at 188AE. */
        putchar(present_phrase(0));
        emit_state();
    } else {
        for (unsigned i=0;i<5;++i) digit_parts[i]=i;
        install_portrait_digits();
        put_word(session.action_detail);
        for (unsigned i=0;i<5;++i) putchar(digit_parts[i]);
    }
}

static void filename_query(void)
{
    unsigned bank=rnd(26), id=rnd(65536), mode=rnd(4) ? 0 : rnd(16);
    static const uint8_t contact[]={0,1,0x80,0xff}, view[]={0x80,0,0x40};
    world.contact_mode=contact[rnd(4)];
    world.room=(uint8_t)(rnd(2) ? 1 : rnd(8));
    world.mode=view[rnd(3)];
    session.phrase_mode=(uint8_t)mode;
    format_voice_filename(bank,id);
    putchar(3);
    putchar(bank); put_word(id); putchar(mode);
    putchar(world.contact_mode); putchar(world.room); putchar(world.mode);
    const char *path=dialogue_voice_name();
    putchar((int)strlen(path));
    fputs(path,stdout);
}

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init()) return 1;
    /* 1CFB9 over the loaded DIALOGUE, then 1D00F at group starts and
       random offsets. dialogue_voice_base clamps to the fifteen used. */
    putchar(1);
    put_word((unsigned)dialogue.size);
    fwrite(dialogue.bytes,1,dialogue.size,stdout);
    dialogue_voice_bases();
    for (unsigned i=0;i<15;++i) put_word(dialogue_voice_base(i));
    for (unsigned i=0;i<400;++i) {
        unsigned off=i<136 ? dialogue.bytes[2*i]|dialogue.bytes[2*i+1]<<8 : rnd((unsigned)dialogue.size);
        if (i>=136 && i<272) off=(dialogue.bytes[2*(i-136)]|dialogue.bytes[2*(i-136)+1]<<8)-rnd(2);
        putchar(2);
        put_word(off);
        putchar(dialogue_phrase_bank(off));
    }
    for (unsigned i=0;i<2000;++i) filename_query();
    for (unsigned i=0;i<240;++i) state_query(i%6);
    for (unsigned i=0;i<400;++i) mailbox_query();
    for (unsigned i=0;i<600;++i) direct_query(i%3);
    putchar(0);
    game_shutdown();
    archive_close();
    return ferror(stdout);
}
