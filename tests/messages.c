#include "archive.h"
#include "init.h"
#include "messages.h"
#include "state.h"
#include "timegame.h"
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "Failed at line %d: %s\n", __LINE__, #expr); \
        return 1; \
    } \
} while (0)

static void snapshot(void)
{
    uint16_t seed=random_masked_state();
    fwrite(&world,sizeof world,1,stdout);
    fwrite(&seed,2,1,stdout);
    putchar(session.choice);
    putchar(session.end_dialogue);
    putchar(session.defeat);
}

static void queue_snapshot(void)
{
    putchar(world.location_message_flag);
    putchar(world.location_message_count);
    fwrite(world.location_messages,1,sizeof world.location_messages,stdout);
}

/* Feed the full ten slots, including inactive bytes, to check_queue.py.
   Keep the first report different from later ones for the same actor. */
static int trace_queue(void)
{
#ifdef _WIN32
    CHECK(_setmode(_fileno(stdout),_O_BINARY)!=-1);
#endif
    const World initial=world;
    for (unsigned n=0;n<=10;++n)
        for (unsigned trial=0;trial<32;++trial) {
            world=initial;
            world.stage=21;
            world.story_flags|=1;
            world.location=0x100;
            world.event=0;
            world.location_message_count=(uint8_t)n;
            world.location_message_flag=(uint8_t)(trial+1);
            for (unsigned i=0;i<10;++i) {
                uint8_t *p=world.location_messages+4*i;
                p[0]=(uint8_t)(1+(i+trial)%14);
                p[1]=(uint8_t)((i+trial)%3==0 ? 0 : 15);
                p[2]=(uint8_t)(((trial>>2)+i)%2 ? 0x1c : 0);
                p[3]=1;
            }
            const World queued=world;
            queue_snapshot();
            if (n) message_remove_oldest();
            queue_snapshot();
            world=queued;
            message_clear_reminders();
            queue_snapshot();
            world=queued;
            time_location_message(0xf08,0x100);
            queue_snapshot();
            for (unsigned actor=0;actor<=15;actor+=15) {
                DialogueLine line={0};
                world=queued;
                int result=message_room_event(actor,&line);
                CHECK(result>=0 && (!result || (line.actor==actor && line.bank==2)));
                putchar(result ? (int)line.phrase-438 : 0);
                queue_snapshot();
            }
        }
    return ferror(stdout)!=0;
}

static int trace_payments(void)
{
#ifdef _WIN32
    CHECK(_setmode(_fileno(stdout),_O_BINARY)!=-1);
#endif
    const World initial=world;
    for (unsigned n=0;n<512;++n) {
        world=initial;
        session.choice=session.end_dialogue=session.defeat=0;
        world.ticks=(uint16_t)(n*113);
        world.spice_stockpile=(uint16_t)(n*257);
        world.emperor_demand=(uint16_t)(1+n*77);
        world.shipment_flags=(uint8_t)(n|16);
        world.spice_spent_today=(uint16_t)(n*227);
        for (unsigned i=0;i<6;++i) {
            Merchant *m=&world.merchants[i];
            m->credit_day=(uint8_t)(n*7+i);
            m->flags=(uint8_t)(n+i*33);
            m->debt=(n&(1<<i)) ? (uint16_t)(n*43+i) : 0;
            if (m->debt) ++world.indebted_merchants;
        }
        snapshot();
        shipment_dialogue(8);
        snapshot();

        /* Keep Duncan's quoted options while the stock changes. */
        world.spice_stockpile=(uint16_t)(world.spice_stockpile+41);
        world.reply=(n>>3)&3;
        world.offer_index=(uint8_t)n;
        session.choice=(n&4) && world.smuggler_debt ? 1 : 0;
        snapshot();
        shipment_dialogue(9);
        snapshot();

        world.last_room=8;
        world.present|=8;
        world.demand_count=(uint8_t)n;
        world.emperor_demand=1024;
        world.pending_shipment=0xffff;
        world.selected_shipment=(uint16_t)(1+n*5);
        world.spice_deadline=(uint16_t)(n*131);
        snapshot();
        CHECK(shipment_commit());
        snapshot();

        world.payment_reputation=(uint8_t)n;
        world.stage=n<256 ? 21 : (uint8_t)(n%32);
        session.end_dialogue=(n>>2)&1;
        snapshot();
        shipment_dialogue(15);
        snapshot();

        world.spice_deadline=(uint16_t)((world.ticks>>4)-(n>>3)%6);
        world.shipment_flags=(n&1) ? 0x90 : 0x80;
        world.final_assault_stage=(n%11)==0;
        snapshot();
        check_spice_deadline();
        snapshot();
    }
    return ferror(stdout)!=0;
}

int main(int argc,char **argv)
{
    DialogueLine line;
    uint16_t amounts[4];
    CHECK(archive_open("data/DUNE.DAT"));
    CHECK(game_init(42) && state_init());
    time_reset();
    if (argc==2 && (!strcmp(argv[1],"--dos") || !strcmp(argv[1],"--queue"))) {
        int result=!strcmp(argv[1],"--dos") ? trace_payments() : trace_queue();
        game_shutdown();
        archive_close();
        return result;
    }
    world.stage = 20;
    world.current_view = 0;
    world.current_type = 255;
    time_tick(999);
    CHECK(world.stage == 20);
    time_tick(1);
    CHECK(world.stage == 21 && world.actors[4].room==11 && world.actors[4].type==32);
    CHECK(world.location_message_count==1 && !message_poll(&line));
    time_tick(400);
    CHECK(message_poll(&line) && line.actor==0 && line.phrase==439);
    CHECK(message_active() && !message_poll(&line));
    message_finish();
    CHECK(!message_active() && world.contact_mode==255 && !world.location_message_count);
    unsigned place=site_offset(&world.sites[12]);
    time_location_message(0xf08,(uint16_t)place);
    time_location_message(0xf0e,(uint16_t)place);
    static unsigned pixels[64000];
    for (unsigned i=0;i<64000;++i) pixels[i]=i;
    time_tick(51);
    CHECK(!message_poll(&line) && message_mosaic_changed() && !message_mosaic_changed());
    message_mosaic(pixels);
    CHECK(pixels[0]==321 && pixels[1]==321 && pixels[2]==323 && pixels[152*320]==152*320);
    time_tick(143);
    CHECK(!message_poll(&line) && message_mosaic_changed());
    for (unsigned i=0;i<64000;++i) pixels[i]=i;
    message_mosaic(pixels);
    CHECK(pixels[0]==0 && pixels[1]==1);
    time_tick(93);
    CHECK(!message_poll(&line) && message_mosaic_changed());
    message_mosaic(pixels);
    CHECK(pixels[0]==960 && pixels[963]==960 && pixels[4]==964 && pixels[152*320]==152*320);
    time_tick(162);
    CHECK(!message_poll(&line));
    time_tick(1);
    CHECK(message_poll(&line) && line.phrase==446 && line.action==13 && line.actor==14);
    CHECK(world.location_message_count==1 && message_troop()==1 && session.place==place);
    static uint8_t screen[64000];
    unsigned palette[256]={0};
    CHECK(message_background(screen,palette));
    message_finish();
    world.battle=1;
    time_tick(50);
    CHECK(message_poll(&line) && line.phrase==452 && message_troop()==3);
    message_finish();
    world.battle=0;
    time_location_message(0xf0a,0x100);
    time_location_message(0xf05,0x11c);
    time_location_message(0x305,0x100);
    time_location_message(0xf07,0x100);
    message_clear_chief(0x100);
    CHECK(world.location_message_count==2 && world.location_messages[1]==15 &&
          world.location_messages[2]==0x1c && world.location_messages[5]==3 &&
          !world.location_messages[8]);
    message_clear_chief(0x11c);
    CHECK(world.location_message_count==1 && world.location_messages[1]==3);
    world.location_message_count=0;
    queue_message(0x201,1);
    CHECK(message_count(0) == 1 && !message_count(1));
    CHECK(message_actor(0, 0) == 11 && message_actor(0, 1) == -1);
    CHECK(message_open(0, 0, &line) == 1 && line.actor == 11 && line.phrase == 159);
    CHECK((world.shipment_flags & 0x20) && !world.unread_transmissions && !world.location_message_count);
    message_close();
    CHECK(!message_count(0) && message_count(1) == 1);
    CHECK(message_open(1, 0, &line) == 1 && line.phrase == 159);
    message_close();
    queue_message(0x40b, 0);
    queue_message(0x40b, 0);
    CHECK(message_count(0) == 1);
    world.emperor_demand=100;
    world.spice_stockpile=99;
    CHECK(shipment_options(amounts) == 4);
    CHECK(amounts[0] == 99 && amounts[1] == 73 && amounts[2] == 49 && amounts[3] == 24);
    world.spice_stockpile=250;
    CHECK(shipment_options(amounts) == 4);
    CHECK(amounts[0] == 100 && amounts[1] == 250 && amounts[2] == 150 && amounts[3] == 200);
    CHECK(shipment_select(0) && !shipment_commit() && world.spice_stockpile == 250);
    world.last_room = 8;
    world.present |= 8;
    CHECK(shipment_commit() && !shipment_commit());
    CHECK(world.spice_stockpile == 150 && world.spice_spent_today == 100);
    CHECK(world.payment_reputation == 128 && world.shipment_flags == 0x80 && world.spice_deadline == 5);
    world.ticks=83;
    check_spice_deadline();
    CHECK((world.shipment_flags & 16) && world.demand_count == 2 && world.days_late == 0);
    world.ticks+=16;
    check_spice_deadline();
    CHECK(message_open(0, 0, &line) == 1 && line.phrase == 163);
    message_close();
    world.ticks+=16;
    check_spice_deadline();
    CHECK(session.defeat == 7);
    world.spice_stockpile=125;
    world.emperor_demand=100;
    shipment_dialogue(8);
    world.spice_stockpile=152;
    world.offer_index=2;
    world.reply=1;
    session.choice=0;
    shipment_dialogue(9);
    CHECK(world.selected_shipment==125 && (world.shipment_flags&6)==2);

    /* 1353A scans past another speaker. A chief at another site
       retains his reports, while a companion retires all of his. */
    session.defeat=world.event=0;
    world.location_message_flag=23;
    world.location_message_count=0;
    world.location=world.summary_site=0x100;
    time_location_message(0xf08,0x11c);
    time_location_message(0x005,0x11c);
    time_location_message(0xf07,0x100);
    time_location_message(0x001,0);
    CHECK(message_room_event(0,&line)==1 && line.actor==0 && line.phrase==443);
    CHECK(world.location_message_count==2 && world.summary_site==0x100 && world.contact_mode==255);
    CHECK(message_room_event(15,&line)==1 && line.actor==15 && line.phrase==445);
    CHECK(world.location_message_count==1 && world.location_messages[2]==0x1c);
    CHECK(!message_room_event(15,&line) && world.location_message_flag==23);
    message_remove_oldest();
    CHECK(!world.location_message_flag && !world.location_message_count);
    world.present=1;
    world.location_message_flag=12;
    time_location_message(0x001,0);
    time_location_message(0x002,0x11c);
    runtime.message_time=(uint16_t)(runtime.ticks-50);
    CHECK(message_poll(&line) && line.actor==0 && line.phrase==439);
    CHECK(!world.location_message_count && world.location_message_flag==12);
    message_finish();
    game_shutdown();
    archive_close();
    return 0;
}
