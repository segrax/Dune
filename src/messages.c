#include "messages.h"
#include "actors.h"
#include "archive.h"
#include "economy.h"
#include "location.h"
#include "sprite.h"
#include "travel.h"
#include "init.h"
#include "state.h"
#include "timegame.h"
#include "trade.h"

#include <stdlib.h>
#include <string.h>

static struct {
    int active;
    unsigned troop;
    uint16_t summary, place, name, suffix;
} notice;

/* 12B90 requests transitions 28h then 26h. DNVGA 2E9F and 2E87
   run four passes lasting 36 ticks each, copying one sample across
   each 2x2 or 4x4 block. Keep the original indexed room intact. */
static unsigned block, sample;

int message_mosaic_changed(void)
{
    static unsigned last_block, last_sample;
    int changed=block!=last_block || sample!=last_sample;
    last_block=block;
    last_sample=sample;
    return changed;
}

void message_mosaic(unsigned *pixels)
{
    if (!pixels || !block) return;
    for (unsigned y=0;y<152;y+=block)
        for (unsigned x=0;x<320;x+=block) {
            unsigned *at=pixels+320*y+x;
            unsigned colour=at[sample];
            for (unsigned j=0;j<block;++j)
                for (unsigned i=0;i<block;++i)
                    at[320*j+i]=colour;
        }
}

static void report_signal(unsigned age)
{
    static const unsigned pair[]={0,321,1,320};
    static const unsigned quad[]={321,960,643,2,320,962,0,641,
                                  3,961,322,963,642,1,323,640};
    unsigned tick=age<250 ? age-50 : age-250;
    if (tick>=144) return;
    unsigned phase=tick%36;
    block=age>=250 && tick>=36 && tick<108 ? 4 : 2;
    sample=block==4 ? quad[phase%16] : pair[phase%4];
}

int remote_report_active(void)
{
    return notice.active;
}

int message_active(void)
{
    return notice.active;
}

unsigned message_troop(void)
{
    return notice.troop;
}

/* 12C9A. Reports from other locations use VIS, even when Paul is
   outdoors. */
int message_background(uint8_t *page,unsigned *palette)
{
    if (!notice.active || !page || !palette) return 0;
    size_t length;
    uint8_t *art=archive_load("VIS.HSQ",&length);
    memset(page,0,320*152);
    int ok=art && sprite_draw(art,length,0,page,palette,0,0);
    free(art);
    return ok;
}

void message_finish(void)
{
    block=sample=0;
    if (!notice.active) return;
    remove_timed_callback(TIMED_REPORT_SIGNAL);
    notice.active=0;
    notice.troop=0;
    world.contact_mode=255;
    session.place=notice.place;
    world.place_name_id=notice.name;
    world.place_suffix_id=notice.suffix;
    if (notice.summary) economy_location(notice.summary);
    else world.summary_site=0;
    runtime.message_time=(uint16_t)runtime.ticks;
}

/* 12A34 shifts all nine slots, including stale entries left by 12A51.
   Only this FIFO removal resets the flag when the queue becomes empty. */
void message_remove_oldest(void)
{
    if (!world.location_message_count) return;
    if (!--world.location_message_count) world.location_message_flag=0;
    memmove(world.location_messages,world.location_messages+4,36);
    memset(world.location_messages+36,0,4);
}

/* 12A51 and 12AAF. A chief represents a particular site. Other
   characters can report on several locations in the same queue. */
static int from_speaker(const uint8_t *p,unsigned actor,unsigned site)
{
    return p[1]==actor && (actor!=15 || p[2]+256u*p[3]==site);
}

static const uint8_t *find_reminder(unsigned actor,unsigned site)
{
    for (unsigned i=0;i<world.location_message_count && i<10;++i) {
        const uint8_t *p=world.location_messages+4*i;
        if (from_speaker(p,actor,site)) return p;
    }
    return NULL;
}

/* 12A51 and 12A7F compact pending reports in delivery order. The
   chief clears only his site. Communication reminders use event 1. */
static void clear_reminders(int actor,unsigned site)
{
    unsigned n = world.location_message_count, kept = 0;
    if (n > 10)
        return;
    for (unsigned i = 0; i < n; ++i) {
        uint8_t *p = world.location_messages + 4*i;
        int remove=actor<0 ? p[0]==1 : from_speaker(p,(unsigned)actor,site);
        if (!remove) {
            memmove(world.location_messages + 4*kept, p, 4);
            ++kept;
        }
    }
    if (kept<n) memset(world.location_messages + 4*kept,0,4);
    world.location_message_count = (uint8_t)kept;
}

void message_clear_chief(unsigned site)
{
    if (site) clear_reminders(15,site);
}

void message_clear_reminders(void)
{
    clear_reminders(-1,0);
}

/* 12B00 deliver_local_report: AL the event, AH the speaker and DI the
   optional site. Only the script variables change during a local
   report. The names and troop portrait for a remote contact belong to
   12BD2. 12B17 19945 and 12B21 19EF1 (AL=1) start the portrait timer
   and the voice of the line: the port's show_line presents it. */
int local_report(uint8_t event,unsigned actor,uint16_t site,DialogueLine *line)
{
    uint16_t saved=world.summary_site;                  /* 12B00 */
    /* Port: 12B25 normally rebuilds the previous location. With
       no prior site pointer, preserve only 1331E's exported values.
       DS:0 is the beginning of the save record, not a Site. */
    enum { first=offsetof(World,site_type), count=offsetof(World,hostile_losses)-first };
    uint8_t fields[count], gear[7];
    uint8_t *base=(uint8_t *)&world;
    uint8_t mask=world.site_actor_mask, ratio=world.force_ratio;
    uint16_t direction=world.direction_text_id;
    NearestSite nearest[5]={world.nearest_site,world.nearest_known_site,
        world.nearest_hidden_site,world.nearest_known_fort,world.nearest_hidden_fort};
    if (!saved && site) {
        memcpy(fields,base+first,sizeof fields);
        memcpy(gear,session.available_equipment,sizeof gear);
    }
    if (site) economy_location(site);                   /* 12B09 1331E */
    world.contact_mode=event;                           /* 12B0D */
    int result=flight_companion_event(actor,line)==1;   /* 12B14 196D8 */
    world.contact_mode=255;                             /* 12B1A */
    if (saved) economy_location(saved);                 /* 12B25 1331E */
    else if (site) {
        world.summary_site=0;
        memcpy(base+first,fields,sizeof fields);
        memcpy(session.available_equipment,gear,sizeof gear);
        world.site_actor_mask=mask;
        world.force_ratio=ratio;
        world.direction_text_id=direction;
        world.nearest_site=nearest[0];
        world.nearest_known_site=nearest[1];
        world.nearest_hidden_site=nearest[2];
        world.nearest_known_fort=nearest[3];
        world.nearest_hidden_fort=nearest[4];
    }
    return result;
}

/* 13520. A scripted reaction takes priority. Otherwise deliver the
   oldest report from this speaker through the shared list.
   Both paths retire all matching reports before normal dialogue. */
int message_room_event(unsigned actor,DialogueLine *line)
{
    int result=check_actor_event(actor,line);
    if (result<0) return result;
    if (!result) {
        const uint8_t *p=find_reminder(actor,world.location);
        if (!p) return 0;
        /* 1353F 12B00. 13542 follows with or without a line, so the
           reaction counts and 47C4 names the speaker either way. */
        if (!local_report(p[0],actor,(uint16_t)(p[2]+256u*p[3]),line)) line->actor=actor;
        result=1;
    }
    clear_reminders((int)actor,world.location);
    return result;
}

/* Port: the place and the summary site that 12BD2 replaces, restored by
   message_finish when the line ends. 12B00 restores its own (12B25). */
static void open_notice(void)
{
    notice.active=1;
    notice.summary=world.summary_site;
    notice.place=session.place;
    notice.name=world.place_name_id;
    notice.suffix=world.place_suffix_id;
}

/* 12AD8 location_message_is_local. The first word of the oldest
   record (1191) is the event then the speaker, the second (1193) an
   optional location, never a troop index. CF clear (0) unless the
   speaker is in the room, bit AH of 12 with the shift count masked to
   five bits, and a chief (CL exactly 0Fh) reports on the location
   114E. A local record drops the saved AX and enters 12B00 (CF set),
   whose result is *result. */
int location_message_is_local(DialogueLine *line,int *result)
{
    const uint8_t *p=world.location_messages;
    unsigned actor=p[1], shift=actor&31;
    uint16_t offset=(uint16_t)(p[2]+256u*p[3]);
    if (shift>=16 || !(world.present>>shift&1)) return 0;       /* 12AD9..12AE6 */
    if (actor==15 && offset!=world.location) return 0;          /* 12AEC..12AF5 */
    *result=local_report(p[0],actor,offset,line);               /* 12AFA 12B00 */
    return 1;
}

/* 12BD2. A report from elsewhere: the record leaves the queue (12A34),
   1331E takes its location and 12E98 the place name; a speaker of 0Eh
   or more stands for the location's troop (3 for event 0Eh, else the
   site's first troop at [di+9]). 196D8 uses the common actor 16, list
   four; the actual speaker determines the voice bank and the face. */
static int remote_report(DialogueLine *line)
{
    const uint8_t *p=world.location_messages;
    unsigned event=p[0], actor=p[1];
    uint16_t offset=(uint16_t)(p[2]+256u*p[3]);
    const Site *site=site_at(offset);
    if (site==&world.retired_troop_site) site=NULL;             /* 12BE5 */
    message_remove_oldest();
    if (actor>=16 || (!site && actor==14) || !event || event>14) return 0; /* 12C09..12C14 */
    open_notice();
    world.contact_mode=(uint8_t)event;                          /* 12BF7 */
    if (event==1) world.previous_unread_count=1;                /* 12BFE */
    if (site) {
        economy_location(offset);                               /* 12C1D 1331E */
        session.place=offset;                                   /* 12C20 12E98 */
        world.place_name_id=site->region;
        world.place_suffix_id=(uint16_t)(site->name+12);
        if (actor>=14) {                                        /* 12C23 */
            unsigned troop=event==14 ? 3 : site->first_troop;   /* 12C2A..12C38 */
            if (troop && troop<=67) {
                notice.troop=troop;                             /* 12C3A 16906 */
                actor=14;                                       /* 12C3D */
            }
        }
    }
    session.speaker=(uint16_t)actor;                            /* 12C16 */
    if (!dialogue_shared(actor,132,line)) {
        message_finish();
        return 0;
    }
    return 1;
}

/* 12B2A. 46D9, 4774, 11C9, the room menu 1F0E and FB are tested here
   and by poll_game_clock; stage 14h takes 12BA1 (emperor_poll). Only
   the oldest record can interrupt, 50 ticks after DC5A: a local speaker at once (12B63, then 13542), otherwise the
   12B90 signal transitions 28h and 26h before 96h and from FAh to
   15Eh, and 12BD2 from 1C2h, at once during an attack (2B). */
int message_poll(DialogueLine *line)
{
    block=sample=0;
    if (!line || notice.active) return 0;
    if (session.defeat || session.scripted_scene || world.flight ||
        (world.current_view&128)) return 0;                     /* 12B2A..12B45 */
    if (world.stage<20) return 0;                               /* 12B4A..12B4F */
    /* 12B51: 12BC4 polls again at the new stage until EA is FFh; every
       path that sets EA restores FFh before it returns. */
    if (world.stage==20) return emperor_poll() ? message_poll(line) : 0;
    unsigned n=world.location_message_count;
    if (!n || n>10) return 0;                                   /* 12B53 */
    unsigned age=(uint16_t)(runtime.ticks-runtime.message_time);
    if (age<50) return 0;                                       /* 12B5A..12B61 */
    unsigned actor=world.location_messages[1];
    int result;
    if (location_message_is_local(line,&result)) {              /* 12B63 12AD8 */
        world.event=0;                                          /* 12B68 */
        clear_reminders((int)actor,world.location);             /* 12B6D 13542 */
        world.desert_rescue=0;                                  /* 1354C */
        ++session.reaction;                                     /* 13551 */
        /* 13595..135A9 193DF follows the line in play_notification. */
        return result;
    }
    if (!world.battle && age<450) {                             /* 12B70..12B8D */
        report_signal(age);                                     /* 12B90 */
        return 0;
    }
    return remote_report(line);                                 /* 12BD2 */
}

/* 12841. New and old transmissions occupy the same ten-word buffer. */
unsigned message_count(int read)
{
    unsigned n = 0;
    for (unsigned i = 0; i < world.transmission_count && i < 10; ++i)
        if (!!(world.transmissions[2*i] & 0x80) == !!read)
            ++n;
    return n;
}

static uint8_t *find_message(int read, unsigned index)
{
    unsigned n = world.transmission_count < 10 ? world.transmission_count : 10;
    while (n) {
        uint8_t *p = world.transmissions + 2 * --n;
        if (!!(p[0] & 0x80) == !!read && !index--)
            return p;
    }
    return NULL;
}

int message_actor(int read, unsigned index)
{
    uint8_t *p = find_message(read, index);
    return p ? p[0] & 63 : -1;
}

/* 1290B..12956. Selection changes the mailbox before the first
   connection frame, so the row cannot be looked up again after 1293E. */
int message_select(int read,unsigned index)
{
    uint8_t *p=find_message(read,index);
    if (!p || (p[0]&63)>=16) return -1;
    world.transmission_type=p[1];                    /* 12931 */
    int actor=p[0]&63;
    if (!read) {
        p[0]|=0x80;
        --world.unread_transmissions;                /* 12941 */
        if (actor==11 && (uint8_t)(world.transmission_type-2)<2)
            world.shipment_flags|=0x20;              /* 12951 */
    }
    return actor;
}

/* 128E1 checks type 12 before testing the current sender, even when
   called by 1295F to switch from a blank console to a new face. */
int message_hide_sender(void)
{
    if (world.transmission_type==12) session.defeat=7; /* 1215F */
    return session.interruption!=0;
}

/* Port: synchronous mailbox access without the console animations. */
int message_open(int read,unsigned index,DialogueLine *line)
{
    if (!line) return -1;
    int actor=message_select(read,index);
    if (actor<0) return -1;
    memset(line,0,sizeof *line);
    message_clear_reminders();
    world.read_transmission=read ? 0xff : 0;
    session.interruption=world.message_actor=(uint8_t)actor;
    uint8_t mode=session.defeat;
    session.defeat=0;
    int result=check_actor_event((unsigned)actor,line);
    session.defeat=mode;
    return result;
}

/* Port: a reset can abandon the console before 129B8. */
void message_close(void)
{
    world.previous_unread_count=world.unread_transmissions;
    message_hide_sender();
    session.interruption=world.transmission_type=0;
}

/* 120D2. The original constructs the demand from a random factor in
   [224,287] and a second scale for a poor payment history. */
static void demand_spice(uint16_t ax)
{
    /* 120D2 replaces AL alone. On entry from 12090 AH is the
       high byte of the day. The overflow path skips 1E3B7. */
    unsigned count = (ax & 0xff00u) | world.demand_count++;
    unsigned target = 100 + 150 * count;
    if (target <= 65535)
        target = (target * (224 + random_masked(63))) >> 8;
    if (target <= 65535 && world.payment_reputation < 128)
        target = (target * (511 - world.payment_reputation*2)) >> 8;
    world.emperor_demand = (uint16_t)(target > 65535 ? 65535 : target);
    world.days_late = 0;
    world.shipment_flags |= 0x90;
    queue_message(world.payment_reputation < 128 ? 0x30b : 0x20b, 0);
}

/* 11071. The first imperial request moves the story to stage 21. */
void emperor_begin(void)
{
    world.stage_days = 0;
    world.stage = 21;
    world.actors[0].site = 1;
    world.actors[4].room = 11;
    world.actors[4].type = 0x20;
    world.actors[4].mode = 0x80;
    world.actors[4].site = 1;
    world.actors[1].room = 10;
    world.reminder_counter = 255;
    world.spice_deadline = (uint16_t)(game_time() >> 4);
    demand_spice(world.spice_deadline); /* 12090 */
    world.story_flags |= 1;
    queue_message(1, 1);
}

/* 12BA1, reached from 12B51 at stage 14h once 12B2A's gates hold. The
   event requires Paul to be alone outside, 1000 ticks after DC5A. */
int emperor_poll(void)
{
    if (world.followers || world.current_type != 255)          /* 12BA1..12BAD */
        return 0;
    if ((uint16_t)(runtime.ticks - runtime.message_time) < 1000) /* 12BAF..12BB6 */
        return 0;
    runtime.message_time = (uint16_t)(runtime.message_time + 950); /* 12BB8 */
    emperor_begin();                                            /* 12BBE 11071 */
    update_reminder();                                          /* 12BC1 1B17A */
    return 1;
}

/* 124D2. The same bands select payment responses and late warnings. */
static unsigned reputation_band(void)
{
    unsigned r = world.payment_reputation;
    return (r < 1) + (r < 64) + (r < 128) + (r < 144) + (r < 255);
}

/* 120A4. Signed time remaining is stored in a single byte for scripts. */
void check_spice_deadline(void)
{
    if (!(world.shipment_flags & 0x80))
        return;
    uint16_t late = (uint16_t)((game_time() >> 4) - world.spice_deadline);
    if (world.final_assault_stage || !(world.shipment_flags & 0x10)) {
        if (!world.final_assault_stage && world.successful_shipments)
            session.defeat = 7;
        else if (late)
            world.days_late = (uint8_t)-late;
        else if (!world.final_assault_stage)
            demand_spice(late);
    } else if (late) {
        static const uint8_t warning[3][3] = {{4,5,6},{5,6,0},{6,0,0}};
        unsigned band = reputation_band();
        unsigned message = late <= 3 ? warning[late-1][band > 2 ? 2 : band] : 0;
        if (message)
            queue_message((message << 8) | 11, 0);
        else
            session.defeat = 7;
    }
}

/* 122B1. Keep the separate shifts for odd stock levels. */
unsigned shipment_options(uint16_t amounts[4])
{
    unsigned stock = world.spice_stockpile, target = world.emperor_demand;
    unsigned half = stock >> 1, quarter = stock >> 2;
    unsigned extra = (uint16_t)(target + (target >> 1));
    unsigned twice = (uint16_t)(target * 2);
    world.shipment_flags &= 0xf9;
    if (stock < target) {
        world.shipping_options[0] = (uint16_t)stock;
        world.shipping_options[1] = (uint16_t)(half + quarter);
        world.shipping_options[2] = (uint16_t)half;
        world.shipping_options[3] = (uint16_t)quarter;
    } else {
        world.shipping_options[0] = (uint16_t)target;
        world.shipping_options[1] = (uint16_t)stock;
        if (stock < extra) {
            world.shipping_options[2] = (uint16_t)(half + quarter);
            world.shipping_options[3] = (uint16_t)half;
            world.shipment_flags |= 2;
        } else if (stock < twice) {
            world.shipping_options[2] = (uint16_t)(half + quarter);
            world.shipping_options[3] = (uint16_t)extra;
            world.shipment_flags |= 4;
        } else {
            world.shipping_options[2] = (uint16_t)extra;
            world.shipping_options[3] = (uint16_t)twice;
            world.shipment_flags |= 6;
        }
    }
    if (amounts)
        for (unsigned i = 0; i < 4; ++i)
            amounts[i] = world.shipping_options[i];
    return stock && target && (world.shipment_flags & 16) ? 4 : 0;
}

/* 124EE indexes the amounts Duncan quoted. Mining can change the
   stockpile while the player is considering the offer. */
static void choose_payment(unsigned index)
{
    world.selected_shipment = world.shipping_options[index];
    world.pending_shipment = 0xffff;
}

int shipment_select(unsigned index)
{
    if (index >= 4 || !shipment_options(NULL))
        return 0;
    unsigned amount = world.shipping_options[index];
    if (!amount || amount > world.spice_stockpile)
        return 0;
    choose_payment(index);
    return 1;
}

/* 135C8 and the accounting portion of 12566. */
int shipment_commit(void)
{
    unsigned amount = world.selected_shipment & world.pending_shipment;
    unsigned target = world.emperor_demand;
    if (world.last_room != 8 || !(world.present & 8) || !amount || !target)
        return 0;
    actors_dismiss_temporary(3);
    deduct_spice(amount);
    unsigned ratio = (amount << 7) / target;
    if (!ratio)
        ratio = 1;
    if (ratio > 255)
        ratio = 255;
    unsigned days = ratio >= 192 ? 7 : ratio > 128 ? 6 : ratio == 128 ? 5 : 4;
    world.payment_reputation = (uint8_t)((ratio < 128 && (world.shipment_flags & 8)) ? 0 : ratio);
    world.shipment_flags = ratio > 128 ? 0xc0 : ratio == 128 ? 0x80 : 0x88;
    days += random_masked((world.demand_count >> 1) & 3);
    world.spice_deadline = (uint16_t)(world.spice_deadline + days);
    world.days_late = (uint8_t)(world.spice_deadline - (game_time() >> 4));
    world.pending_shipment = 0;
    return 1;
}

int shipment_send(unsigned index)
{
    return shipment_select(index) && shipment_commit();
}

/* Actor 3 dispatches these actions through 1A125, 1A157 and 1A172. */
void shipment_dialogue(unsigned action)
{
    if (action == 8) {
        world.reply = world.spice_stockpile ? 3 : 0;
        world.smuggler_debt = 0;
        world.offer_index = 0;
        shipment_options(NULL);
        trade_creditor();
    } else if (action == 9 && session.choice) {
        trade_payment();
    } else if (action == 9 && world.reply < 2) {
        choose_payment((world.offer_index - 1u) & 3);
    } else if (action == 15) {
        if (world.stage < 16) {
            world.actors[1].flags |= 16;
            return;
        }
        world.selected_shipment = 0;
        ++session.end_dialogue;
        world.shipment_flags |= 1;
        unsigned msg = reputation_band() + 7;
        if (msg == 12)
            ++world.successful_shipments;
        queue_message((msg << 8) | 11, 0);
    }
}
