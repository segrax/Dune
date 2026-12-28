#include "dialogue.h"
#include "variant.h"
#include "text.h"
#include "portrait.h"
#include "state.h"
#include "finale.h"
#include "visions.h"
#include "init.h"
#include "messages.h"
#include "timegame.h"
#include "story.h"
#include "trade.h"
#include "dispatch.h"
#include "mixer.h"
#include "game.h"
#include "play.h"
#include "troops.h"
#include <string.h>

/* Offsets follow the CD program. The block at AA76 is part of save data. */
enum { SCRIPT = 0xaa76, END_LIST = 0xffff };

static unsigned word(const uint8_t *p)
{
    return p[0] | (unsigned)p[1] << 8;
}

/* 1A30B. The operand's second byte is a DS offset or immediate. */
static int operand(const uint8_t **pos,
                   const uint8_t *end, uint16_t *value)
{
    const uint8_t *p = *pos;
    if (end - p < 2)
        return 0;
    /* A one-byte operand addresses only the first 256 bytes of World.
       A word starting at FFh also reads the first site byte. */
    const uint8_t *fields=(const uint8_t *)&world;
    switch (p[0]) {
    case 1: *value = fields[p[1]]; break;
    case 2: *value = (uint16_t)word(fields+p[1]); break;
    case 0x80: *value = p[1]; break;
    case 0x81:
        if (end - p < 3)
            return 0;
        *value = (uint16_t)word(p + 1);
        ++p;
        break;
    default: return 0;
    }
    *pos = p + 2;
    return 1;
}

/* 1A334. Conditions produce FFFF or zero for bitwise combinations. */
static int operate(uint16_t *a, unsigned op, uint16_t b)
{
    int yes;
    switch (op & 31) {
    case 0: yes = *a == b; break;
    case 2: yes = *a < b; break;
    case 4: yes = *a > b; break;
    case 6: yes = *a != b; break;
    case 8: yes = (int16_t)*a <= (int16_t)b; break;
    case 10: yes = (int16_t)*a >= (int16_t)b; break;
    case 12: *a = (uint16_t)(*a + b); return 1;
    case 14: *a = (uint16_t)(*a - b); return 1;
    case 16: *a &= b; return 1;
    case 18: *a |= b; return 1;
    default: return 0;
    }
    *a = yes ? 0xffff : 0;
    return 1;
}

/* 1A396. Operators with bit 7 set separate clauses. Evaluate each clause
   left to right, then reduce the saved values and operators in order. */
int dialogue_condition(unsigned number, uint16_t *result)
{
    uint16_t values[13], b;
    uint8_t ops[12];
    const uint8_t *p, *end;
    unsigned i, n = 0;
    if (!result || !number || number > conditions.count)
        return 0;
    p = conditions.entries[number - 1];
    end = conditions.bytes + conditions.size;
    if (number < conditions.count && conditions.entries[number] > p)
        end = conditions.entries[number];
    if (!operand(&p, end, &values[0]))
        return 0;
    while (p < end) {
        unsigned op = *p++;
        if (op == 0xff) {
            for (i = 0; i < n; ++i)
                if (!operate(&values[0], ops[i], values[i + 1]))
                    return 0;
            *result = values[0];
            return 1;
        }
        if (!operand(&p, end, &b))
            return 0;
        if (op & 0x80) {
            if (n == 12)
                return 0;
            ops[n++] = (uint8_t)op;
            values[n] = b;
        } else if (!operate(&values[n], op, b))
            return 0;
    }
    return 0;
}

static int valid_scripts(void)
{
    return dialogue.bytes && dialogue.count == 136 &&
           dialogue.size <= sizeof script_data && conditions.bytes;
}

void dialogue_reset(void)
{
    if (!valid_scripts())
        return;
    memcpy(script_data, dialogue.bytes, dialogue.size);
    if (!relocate_offset_table(script_data,dialogue.size,SCRIPT)) return;
    session.next_line = END_LIST;
}

static unsigned group_start(unsigned group)
{
    return word(dialogue.bytes + 2 * group);
}

static unsigned phrase_id(const uint8_t *p)
{
    return ((p[2] & 3u) << 8) | p[3];
}

/* 1CFB9. D7F4 contains seventeen words, including the narrator at
   D814. Scan past empty lists before rounding up to the next group. */
static uint16_t voice_bases[17];
void dialogue_voice_bases(void)
{
    memset(voice_bases,0,sizeof voice_bases);
    if (!dialogue.bytes || dialogue.count!=136 || dialogue.size<272) return;
    /* 1CFD7 STOSW advances one word per nonempty block, whichever group
       the scan reached. */
    unsigned n=0;
    for (unsigned i=0; i<136 && n<17;) {
        unsigned off=group_start(i);
        if (off+2>dialogue.size) return;
        if (word(dialogue.bytes+off)==END_LIST) {
            ++i;
            continue;
        }
        if (off+4>dialogue.size) return;
        voice_bases[n++]=(uint16_t)(phrase_id(dialogue.bytes+off)-1);
        i=(i&~7u)+8;
    }
}

/* 1A6E7 clamps companion voices before 1A70A. */
unsigned dialogue_voice_base(unsigned actor)
{
    return voice_bases[actor<14 ? actor : 14];
}

/* D814, the narrator's base, which 1A6F8 subtracts for a shared line. */
unsigned dialogue_narrator_voice_base(void)
{
    return voice_bases[16];
}

/* 1D00F. AAD6 is list 48 at AA76. Port: text_language caches
   both banks, whose offsets stay relative to their own allocation. */
unsigned dialogue_phrase_bank(unsigned offset)
{
    return offset<group_start(48) ? 1 : 2;
}

/* 19FAB. The speaker mask controls which previously used rows can repeat. */
static int find_line(unsigned group, unsigned *off,
                       unsigned mask, unsigned *condition)
{
    unsigned end = group + 1 < dialogue.count ? group_start(group + 1) :
                                               (unsigned)dialogue.size;
    if (*off < group_start(group) || ((*off - group_start(group)) & 3))
        return -1;
    while (*off + 2 <= end) {
        const uint8_t *p = script_data + *off;
        uint16_t value;
        if (word(p) == END_LIST)
            return 0;
        if (*off + 4 > end)
            return -1;
        if ((p[0] & 0xc0) != 0x80 || !(p[0] & mask)) {
            *condition = p[1] | (unsigned)(p[2] >> 6) << 8;
            if (!dialogue_condition(*condition, &value))
                return -1;
            if (value)
                return 1;
        }
        *off += 4;
    }
    return -1;
}

/* 12E98. Update both halves of the name used by phrase tokens 81/82
   from the two bytes at DS:DI, whatever DI holds: in flight 12ECD
   passes 114E=0 and the bytes are those of DS:0000. */
void dialogue_place(unsigned site)
{
    const uint8_t *ds=(const uint8_t *)&world;
    if (site+1>=sizeof world) return;
    session.place=(uint16_t)site;                 /* 12E98 */
    world.place_name_id=ds[site];                 /* 12E9E */
    world.place_suffix_id=(uint16_t)(ds[site+1]+12); /* 12EA6 */
}

/* 194F3 runs before each list, including event and shared reports.
   Speaker 16 is the hidden narrator and has no actor record; the
   others read the record at 47A2. */
static void refresh_dialogue_variables(unsigned actor)
{
    if (actor>=16) return;                             /* 194F3 */
    unsigned at=session.actor_offset-(unsigned)offsetof(World,actors);
    if (session.actor_offset<offsetof(World,actors) || at%sizeof(Actor) ||
        at/sizeof(Actor)>=sizeof world.actors/sizeof world.actors[0])
        at=actor*(unsigned)sizeof(Actor);              /* port guard */
    const Actor *record=&world.actors[at/sizeof(Actor)]; /* 194FB */
    world.selected_actor_flags=record->flags;
    uint16_t stamp=(record->flags&0x40) ? record->joined : record->left;
    world.actor_elapsed_time=(uint16_t)(world.ticks-stamp);
    if (world.stage<100 && actor<9 && world.infected_site)
        dialogue_place(world.infected_site);
}

#ifdef DUNE_CAMPAIGN_TRACE
void trace_list_begin(unsigned,unsigned,unsigned,unsigned);
void trace_list_end(int,unsigned);
void trace_history(unsigned,unsigned);
void trace_pending_page(const DialogueLine *line);
void trace_cursor(unsigned);
#endif

/* 1A02C hands a completed A6B0 string to the renderer. Native
   presentation may follow the scan, so preserve the joined text. */
static char assembled_phrase[0xa9d2-0xa6b0];
static unsigned assembled_record=END_LIST;

/* 19F9E..19FAB. Keep selection separate from the portrait and line actions. */
static int select_line(unsigned actor,unsigned group,unsigned *off,
                       unsigned mask,unsigned *condition)
{
#ifdef DUNE_CAMPAIGN_TRACE
    trace_list_begin(actor,group,*off,mask);
#endif
    session.current_line=(uint16_t)(SCRIPT+*off);        /* 19F9E 477C */
    refresh_dialogue_variables(actor);                 /* 19FA2 194F3 */
    begin_phrase_buffer();                             /* 19FA5 47BC */
    assembled_record=END_LIST;
    int result=find_line(group,off,mask,condition);    /* 19FAB */
#ifdef DUNE_CAMPAIGN_TRACE
    trace_list_end(result,*off);
#endif
    return result;
}

/* The list holding a script offset, for the campaign trace and the
   port's bounds check. 19FAB itself walks on to the FFFF word. */
static unsigned group_of(unsigned off)
{
    unsigned group=0;
    for (unsigned g=1;g<dialogue.count;++g)
        if (group_start(g)<=off && group_start(g)>=group_start(group)) group=g;
    return group;
}

/* The line the native presenter shows: bank, phrase and voice of the
   record 19FD8 reached. 47DC selects the narrator's special voices. */
static void describe_line(DialogueLine *line,unsigned actor,unsigned off,unsigned condition)
{
    const uint8_t *record=script_data+off;
    line->actor=actor;
    line->bank=dialogue_phrase_bank(off);
    line->phrase=phrase_id(record);
    line->voice=session.shared_voice ?
        (line->phrase+999-voice_bases[16])&0xfff :
        (line->phrase-dialogue_voice_base(actor))&0xfff;
    line->condition=condition;
    line->offset=off;
    line->action=record[0]&15;
}

/* 1A05E. Only the first reading can add a page to Paul's book. */
static unsigned finish_line(unsigned actor,unsigned off)
{
#ifdef DUNE_CAMPAIGN_TRACE
    trace_history(actor,off);
#endif
    visions_record(actor,off);
    world.dialogue_status = 0xff;
    script_data[off] |= 0x80;
    unsigned next = session.end_dialogue ? END_LIST : SCRIPT + off + 4;
    session.end_dialogue = 0;
#ifdef DUNE_CAMPAIGN_TRACE
    trace_cursor(next);
#endif
    return next;
}

static void restore_caption_mode(void);
static void run_action(unsigned action,int already_spoken);

/* 19FF7..19FFC. 47DE preserves the two original flag bytes before
   1A097 marks the line read. */
static void select_phrase(unsigned off)
{
    session.line_flags=(uint16_t)word(script_data+off);
}

/* 1A03F. The caller presents the selected text. A continuation at
   194EE resets the idle time but does not repeat the line action. */
static unsigned finish_dialogue_line(unsigned actor,unsigned off,int continuation)
{
    reset_portrait_idle_timer();
    unsigned next=session.next_line;
    if (!continuation) {
        uint8_t flags=script_data[off];
        if (flags&15) run_action(flags&15,flags&0x80);
        next=finish_line(actor,off);
    }
    restore_caption_mode();
    return next;
}

/* 196B5. Hidden narrator lines are also used as progress reminders. */
static void evaluate_reminders(void)
{
    uint16_t saved_speaker=session.speaker;
    uint8_t mask=session.skip_mask, mirror=session.mirror_portraits;
    session.speaker=16;                             /* 196BD */
    session.skip_mask=0x80;                         /* 196C3 */
    unsigned off=group_start(135), condition;
    if (select_line(session.speaker,135,&off,session.skip_mask,&condition)==1) {
        /* 19FF9 keeps the flags. C6 is nonzero at 1A034, so 188AF never
           stores the phrase in 4780: no face, text or voice for actor 16.
           1A042 still skips the line while a phrase section is pending (47B6). */
        session.line_flags=(uint16_t)word(script_data+off);
        finish_dialogue_line(16,off,session.phrase_next!=0);
    }
    session.skip_mask=mask;                         /* 196CF restores 47C2 word */
    session.mirror_portraits=mirror;
    session.speaker=saved_speaker;
}

/* 1B17A. 100B9, 100BC, 1122D, 12BC1 and 1A227 all hide the
   narrator for exactly one scan, preserving the page and cover bits. */
void update_reminder(void)
{
    uint8_t saved=world.book_enabled;
    world.book_enabled|=0x80;
    evaluate_reminders();
    world.book_enabled=saved;
}

void dialogue_bootstrap(void)
{
    if (valid_scripts()) {
        update_reminder();
        update_reminder();
    }
}

static void select_speaker(unsigned actor)
{
    session.speaker = (uint16_t)actor;
    session.actor_offset = (uint16_t)(offsetof(World, actors) + actor * sizeof(Actor));
}

/* 19F40 prepare_dialogue_display for the speaker in 47C4. Port: the
   caller supplies the destination page where 19F67 selects the VGA
   back page. */
void prepare_dialogue_display(void)
{
    unsigned actor=session.speaker;                    /* 19F40 */
    if (actor==2 && world.final_assault_stage==4)
        story_contact(2);                              /* 19F51 11243 */
    session.actor_offset=(uint16_t)(offsetof(World,actors)+(actor&255)*sizeof(Actor)); /* 19F5D */
    if (!session.display_flags) {                      /* 19F60 */
        session.margin_left=40;                        /* 19F6A */
        session.margin_right=session.margin_top=session.margin_bottom=16;
    }
    select_dialogue_font();                            /* 19F82 */
}

/* 19F31 select_dialogue_group: list AX of the block holding 47BE,
   then 19F40. Returns SI. */
unsigned select_dialogue_group(unsigned slot)
{
    unsigned si=SCRIPT+group_start((session.dialogue_group&0xfff8u)+slot); /* 19F31 */
    prepare_dialogue_display();                        /* 19F40 */
    return si;
}

/* 193DF begin_dialogue with AL the actor; its callers (193B3, 135A3)
   have put it in 47C4. Both visit bitsets are updated before the first
   condition. 19409 190BD build_actor_commands installs 1F7E. */
int dialogue_begin(unsigned actor)
{
    unsigned bit;
    if (!valid_scripts() || actor >= 16 ||
        word(script_data) != SCRIPT + group_start(0))
        return 0;                                       /* port */
    bit = 1u << actor;
    session.dialogue_group = (uint16_t)(actor * 8);     /* 193E7 47BE */
    world.met |= (uint16_t)bit;                         /* 193EF */
    world.contacted |= (uint16_t)bit;                   /* 193F3 */
    session.actor_offset = (uint16_t)(offsetof(World, actors) + actor * sizeof(Actor)); /* 193FE 47A2 */
    session.next_line = 0;                              /* 19403 47BA */
    play_actor_commands(actor);                         /* 19409 190BD */
    session.phrase_next = 0;                            /* 1940C 47B6 */
    session.skip_mask = 0x80;                           /* 19412 47C2 */
    world.dialogue_status = 0;                          /* 19417 */
    return 1;
}

/* 1A186. Jessica's training changes the rate of Paul's visions. */
static void train_paul(void)
{
    unsigned value;
    if (world.story_flags & 2) {
        story_raise_charisma(40);
        value = 0xffce;
    } else {
        value = world.telepathy_range;
        if (value == 1) {
            story_raise_charisma(10);
            value = 10;
        }
    }
    value = (value + 20) & 0xffff;
    world.telepathy_range = (uint16_t)value;
    world.reminder_counter = value < 100 ? (uint8_t)(128 - value / 6) : 0;
}

/* 1A049. Graphic transitions and menu handling stay with the caller. */
static void run_action(unsigned action, int already_spoken)
{
    switch (action) {
    case 1: session.response = 0xff; break;
    case 2: session.response = 0; break;
    case 3: {
        /* 1A1F7, ending in 1A216 jmp 11771. */
        unsigned stage = world.stage;
        start_story_scene(stage < 20 ? 0x12f8 : stage < 24 ? 0x134f :
              stage < 48 ? 0x1370 : 0x12db);
        break;
    }
    case 4: case 5:
        session.choice = (uint8_t)(action - 4);  /* 1A24A 476D */
        world.reply = 0;                          /* 1A24D 9F */
        /* 1A252: the choice table 1FFE goes up before the line is shown,
           Argue, Accept, Refuse and What? for every speaker. */
        show_command_menu(MENU_CHOICE, CLOSE_NONE);
        /* 1A258 falls through to the same lookup as action 10. */
        portrait_action(session.phrase);
        break;
    case 6: ++session.end_dialogue; break;    /* 1A1E8 inc 47A8 */
    case 7: session.response = 0x80; break;
    case 8: case 9: case 15: {
        unsigned actor = session.speaker;
        if (actor == 3)
            shipment_dialogue(action);
        else if (actor == 13 && action == 8)
            trade_offer();
        else if (actor == 1 && action == 8)
            train_paul();
        else if (actor == 1 && action == 15)
            ++world.desert_warning;
        else if (actor == 5 && action == 8)
            story_water(world.reply == 1);
        else if (actor == 5 && action == 9)
            story_assault();
        else if (actor == 12 && action == 8) {
            Site *site = site_at(world.summary_site);
            if (site && site != &world.retired_troop_site)
                site->flags &= 0x7f;
        }
        break;
    }
    case 10:
        portrait_action(session.phrase);
        break;
    case 11:
        if (!already_spoken) {
            if (!world.stage) story_step(1);
            else {
                ++world.stage;
                world.stage_days = 0;
                update_reminder();
            }
        }
        break;
    case 12:
        if (!already_spoken)
            story_step((world.stage & 0xfc) + 4u);
        break;
    case 14:
        if (!already_spoken)
            ++world.final_assault_stage;
        break;
    }
}

/* 1A0E2, the tail of 1A03F finish_dialogue_line: off the map (FB not
   negative) 28E7 takes back the mixer's mode 28E8 from the line's
   override. On the map it keeps 15A1A's balloons. */
static void restore_caption_mode(void)
{
    if ((int8_t)world.current_view>=0)                    /* 1A0E2 */
        ui.captions=ui.saved_captions;      /* 1A0E9 */
}

/* 1A0F1 check_phrase_balloon_override, from 19FE9 for a local speaker:
   with subtitles off (28E7=2) a line with 10h in its third byte is shown
   in a balloon; the other lines take the previous phrase away (1A104). */
static void check_phrase_balloon_override(const uint8_t *record)
{
    if (ui.captions!=MIXER_NO_SUBTITLES) return;  /* 1A0F1 */
    if (record[2]&0x10) {
        ui.captions=MIXER_BALLOONS;               /* 1A0FE */
        return;
    }
    erase_previous_phrase(page);                         /* 1A104 jmp 18C8A */
}

/* 19F9E scan_dialogue_lines: SI walks the list with the mask 47C2 for
   speaker 47C4 and stops with CF set (0) on the FFFF word. A match
   prepares the display (19FD8), keeps the flags (19FF7), joins a
   pending fragment (1A005) or hands the phrase to 188AF (1A034), then
   falls into 1A03F. Port: 19FEF 13AF9, 19FF3 191A0 and the text of
   188AF are the presenter's (play.c present_line); an interactive
   caller (present) shows the line itself and enters 1A03F through
   dialogue_finish_page with SI left on the record. */
int scan_dialogue_lines(unsigned *si,DialogueLine *line,int present)
{
    unsigned actor=session.speaker, condition=0;
    if (!line || !valid_scripts() || *si<SCRIPT) return -1;
    unsigned off=*si-SCRIPT, group=group_of(off);
    int result=select_line(actor,group,&off,session.skip_mask,&condition); /* 19F9E */
    *si=SCRIPT+off;
    if (result<=0) return result;                      /* 19F9C stc */
    const uint8_t *record=script_data+off;
    describe_line(line,actor,off,condition);
    if (!session.display_flags && actor<16) {          /* 19FD8 */
        check_phrase_balloon_override(record);         /* 19FE9 */
        if (retract_panel_over_saved_strip()<0) return -1; /* 19FEC 11803 */
    }
    select_phrase(off);                                /* 19FF7 */
    int joined=finish_phrase_buffer(line->bank,line->phrase,assembled_phrase,
                                    sizeof assembled_phrase); /* 1A005 */
    if (joined<0) return -1;
    if (joined) {
        if (joined==2) {
            if (off<4) return -1;
            off-=4;                                    /* 1A01B */
            line->offset=off;
            line->action=script_data[off]&15;
        }
        assembled_record=off;
    } else if (present) {
        session.phrase=(uint16_t)(0x800|line->phrase); /* the presenter's 188AF */
    } else if (!world.book_enabled) {                  /* 1A034 */
        /* 1A03B 188AF stores AX (188B3) and the mode (188B6); its 46EB
           test and text from 188BB are phrase.c present_phrase's. */
        session.phrase=(uint16_t)(0x800|line->phrase);
        session.phrase_mode=0;
    }
    if (present) {
        /* Keep SI on this record until 188D2 leaves 47B6 clear. */
        *si=SCRIPT+off;
        return 1;
    }
    *si=finish_dialogue_line(actor,off,0);             /* 1A03F */
    return 1;
}

/* 19F8B scan_special_dialogue: 19F9E with mask 20h. 19F99 restores
   the 47C2 word, the mirror flag 47C3 with it. */
int scan_special_dialogue(unsigned *si,DialogueLine *line)
{
    uint8_t mask=session.skip_mask, mirror=session.mirror_portraits; /* 19F8B */
    session.skip_mask=0x20;                            /* 19F8F */
    int result=scan_dialogue_lines(si,line,0);         /* 19F94 */
    session.skip_mask=mask;                            /* 19F97 */
    session.mirror_portraits=mirror;
    return result;
}

/* 1970B, the inner entry of 19702: list SI of the table. */
int scan_dialogue_list(unsigned group,DialogueLine *line)
{
    if (!line || !valid_scripts() || group>=dialogue.count) return -1;
    unsigned si=SCRIPT+group_start(group);             /* 1970B */
    prepare_dialogue_display();                        /* 19713 */
    return scan_special_dialogue(&si,line);            /* 19716 jmp 19F8B */
}

/* 19702 scan_actor_event_list: list four of actor AX. */
int scan_actor_event_list(unsigned actor,DialogueLine *line)
{
    return scan_dialogue_list((actor<<3|4)&0xffff,line); /* 19702 */
}

/* 19472 and 194C3. Advance across the first four lists in an actor
   block from 47BA. Revisit the smuggler's offers after a sale or
   refusal; stop if a full retry found no eligible record. */
static int scan_dialogue(DialogueLine *line,int present)
{
    if (!line || !valid_scripts()) return -1;
    unsigned actor=session.speaker, cursor=session.next_line;
    int merchant=actor==13, restarted=0;
    if (cursor==END_LIST && !merchant) return 0;
    if (!cursor) story_contact(actor);
    unsigned group=session.dialogue_group;
    if (actor>=16 || group<actor*8 || group>=actor*8+4) return -1;
    world.command_count=0;
    if (cursor && cursor<SCRIPT) return -1;
    unsigned si=cursor ? cursor : SCRIPT+group_start(group);
    for (;;) {
        if (cursor==END_LIST) {
            if (!merchant || restarted) {
                session.next_line=END_LIST;
                return 0;
            }
            restarted=1;
            group=actor*8;
            session.dialogue_group=(uint16_t)group;
            session.skip_mask=0x20;
            cursor=0;
            si=SCRIPT+group_start(group);
        }
        int status=scan_dialogue_lines(&si,line,present);
        if (status<0) return -1;
        if (status) break;
        ++group;
        session.dialogue_group=(uint16_t)group;
        if (!(group&3)) cursor=END_LIST;
        else si=SCRIPT+group_start(group);
    }
    session.next_line=(uint16_t)si;
    return 1;
}

int dialogue_next(DialogueLine *line)
{
    return scan_dialogue(line,0);
}

/* 19719 next_telepathic_report. 19758 clears 47BA on carry.
   17C34, outside this routine, is the branch back to 19719. */
int next_telepathic_report(DialogueLine *line)
{
    if (!line || !valid_scripts()) return -1;
    if (!(world.out_of_range&128) && session.contact_troop) { /* 19719 */
        const Troop *contact=troop_at(session.contact_troop);
        if (contact) message_clear_chief(contact->location); /* 19729 12A51 */
    }
    select_dialogue_font();                            /* 1972C 19F82 */
    session.speaker=15;                                /* 1972F */
    session.actor_offset=(uint16_t)(offsetof(World,actors)+15*sizeof(Actor)); /* 19735 */
    session.response=0xff;                             /* 1973B 1A1C4 */
    unsigned si=session.next_line;                     /* 1973E */
    if (si==END_LIST || !si) si=SCRIPT+group_start(15*8+2); /* 19748 AB6A */
    session.skip_mask=0x20;                            /* 1974C */
    int result=scan_dialogue_lines(&si,line,0);        /* 19751 */
    session.next_line=(uint16_t)si;                    /* 19754 */
    if (result<=0) session.next_line=0;                /* 1975A */
    return result;
}

/* 17C2D. Port guard: do not loop forever on an empty report list. */
int dialogue_report(DialogueLine *line)
{
    if (!line) return -1;
    int result=next_telepathic_report(line);
    return result ? result : next_telepathic_report(line);
}

/* 196D8 flight_companion_event: the companion in AX speaks a line of
   the narrator's list 132 in the special voice bank. */
int flight_companion_event(unsigned actor,DialogueLine *line)
{
    session.speaker=(uint16_t)actor;                   /* 196D8 */
    ++session.shared_voice;                            /* 196DB */
    int result=scan_actor_event_list(16,line);         /* 196E2 19702 */
    ui.caption.flags=0;                                /* 196E5 1BEA */
    session.shared_voice=0;                            /* 196EB */
    return result;
}

/* 195B4..195BE: the prisoner's line from list 133, then 196EB. */
static int prisoner_event(DialogueLine *line)
{
    ++session.shared_voice;                            /* 195B7 */
    int result=scan_dialogue_list(133,line);           /* 195BB 1970B */
    session.shared_voice=0;                            /* 196EB */
    return result;
}

/* Flight and prisoner events share the narrator's lists while using
   the companion's portrait and special voice bank. */
int dialogue_shared(unsigned actor, unsigned group, DialogueLine *line)
{
    if (!line || actor >= 16 || !valid_scripts() ||
        (group != 132 && group != 133))
        return 0;
    if (group==132) return flight_companion_event(actor,line)==1;
    session.speaker=(uint16_t)actor;                   /* the caller's 47C4 */
    return prisoner_event(line)==1;
}

/* 19761 scan_actor_final_list: list seven of actor AX with the normal
   mask 80h, left in 47C2. The independent Fremen (0Eh) first exports
   the troop at 4756 (131F6), as 196F1 does. */
int scan_actor_final_list(unsigned actor,DialogueLine *line)
{
    if (!line || actor>=16 || !valid_scripts()) return -1;
    session.speaker=(uint16_t)actor;                   /* 19761 */
    if (actor==14) {                                   /* 19764 */
        const Troop *unit=troop_at(session.fremen);
        if (unit) troop_select(unit->id);              /* 19768 131F6 */
    }
    unsigned si=SCRIPT+group_start(actor*8+7);         /* 19772..1977F */
    prepare_dialogue_display();                        /* 19783 */
    session.skip_mask=0x80;                            /* 19786 */
    return scan_dialogue_lines(&si,line,0);            /* 1978B jmp 19F9E */
}

/* Lists four to seven of the actor in 47C4 (set here as the callers
   do): 19702, 19F31 with 19F8B, and 19761. */
int dialogue_event(unsigned actor, unsigned slot, DialogueLine *line)
{
    if (!line || actor >= 16 || slot < 4 || slot > 7 || !valid_scripts())
        return -1;
    session.speaker=(uint16_t)actor;
    unsigned si;
    switch (slot) {
    case 4:
        return scan_actor_event_list(actor,line);      /* 19702 */
    case 7:
        return scan_actor_final_list(actor,line);      /* 19761 */
    default:
        si=select_dialogue_group(slot);                /* 19F31 */
        return scan_special_dialogue(&si,line);        /* 19F8B */
    }
}

/* The interactive caller substitutes text between 1A034 and 1A03F.
   Script-only callers have no pending text page and finish in the scan. */
int dialogue_prepare_next(DialogueLine *line)
{
    return scan_dialogue(line,1);
}

void dialogue_finish_page(const DialogueLine *line,int selected)
{
#ifdef DUNE_CAMPAIGN_TRACE
    if (selected && session.phrase_next) trace_pending_page(line);
#endif
    unsigned next=finish_dialogue_line(line->actor,line->offset,
                                       !selected || session.phrase_next!=0);
    if (selected) session.next_line=(uint16_t)next;
#ifdef DUNE_CAMPAIGN_TRACE
    if (selected && session.phrase_next) trace_cursor(next);
#endif
}

/* Port: the line may be presented after 196EB has restored 47DC.
   Recover the special voice mode from its original script group. */
int dialogue_shared_record(unsigned off)
{
    return valid_scripts() && off>=group_start(132) && off<group_start(134);
}

/* 19FF9 reads the descriptor belonging to the phrase about to play.
   A queued response can outlive the previous speaker and their flags.
   finish_line only writes the high (already spoken) bit of this byte. */
int dialogue_spoken(const DialogueLine *line,unsigned section,char *caption,
                    size_t capacity,unsigned *suffix)
{
    return dialogue_spoken_page(line,section,caption,capacity,suffix,NULL);
}

int dialogue_spoken_page(const DialogueLine *line,unsigned section,char *caption,
                         size_t capacity,unsigned *suffix,uint16_t *next)
{
    if (!line) return 0;
    if (assembled_record!=END_LIST && line->offset==assembled_record && !section) {
        size_t bytes=strlen(assembled_phrase)+1;
        if (!caption || bytes>capacity) return 0;
        memcpy(caption,assembled_phrase,bytes);
        if (suffix) *suffix=0;
        if (next) *next=0;
        return 1;
    }
    unsigned flags=0;
    if (line->offset>=dialogue.count*2 && line->offset<sizeof script_data-3)
        flags=script_data[line->offset]&0x1f;
    return text_spoken_page(line->bank,line->phrase,section,caption,capacity,flags,suffix,next);
}
