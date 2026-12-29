#include "actors.h"
#include "archive.h"
#include "init.h"
#include "messages.h"
#include "state.h"
#include "trade.h"
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>

/* 193DF reads its actor from AL; its callers put it in 47C4 first. */
static int talk_to(unsigned actor)
{
    session.speaker=(uint16_t)actor;
    return dialogue_begin(actor);
}
#endif

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "Failed at line %d: %s\n", __LINE__, #expr); \
        return 1; \
    } \
} while (0)

static int trace;

static int next_offer(DialogueLine *line)
{
    if (trace) {
        fwrite(&world,1,sizeof world,stdout);
        fwrite(script_data,1,sizeof script_data,stdout);
        fwrite(&session.next_line,2,1,stdout);
        fwrite(&session.dialogue_group,2,1,stdout);
        putchar(session.skip_mask);
    }
    int result = dialogue_next(line);
    if (trace && result==1) {
        /* 19F9E saves the start of the scan at 477C. SI has moved
           to the selected record by the 19FD8 breakpoint. */
        uint16_t selected=(uint16_t)(0xaa76+line->offset);
        fwrite(&selected,2,1,stdout);
        fwrite(&session.current_line,2,1,stdout);
        fwrite(&session.dialogue_group,2,1,stdout);
        putchar(session.skip_mask);
    }
    return result;
}

static void snapshot(void)
{
    uint16_t seed=random_masked_state();
    fwrite(&seed,2,1,stdout);
    fwrite(&world,1,sizeof world,stdout);
}

/* Vary credit, stock, bargaining patience and days since the previous
   visit. Each answer starts from the same offer with a new random roll. */
static int trace_offers(void)
{
    const World initial=world;
    for (unsigned n=0;n<256;++n) {
        world=initial;
        Merchant *m=&world.merchants[5];
        m->flags=(uint8_t)n;
        m->reputation=(uint8_t)(n%7);
        m->debt=(uint16_t)(n%2 ? n*23 : 0);
        m->last_visit=(uint8_t)(255-n);
        m->credit_day=(uint8_t)n;
        for (unsigned i=0;i<5;++i) {
            m->inventory[i]=(uint8_t)((n>>i)&1);
            m->inventory[5+i]=(uint8_t)(n+i+1);
        }
        world.combat_cycle=(uint16_t)n;
        world.ticks=(uint16_t)(n*257);
        snapshot();
        trade_visit(world.location);
        snapshot();
        trade_offer();
        snapshot();
        if (!world.trade_price) continue;
        const World offer=world;
        for (unsigned answer=1;answer<=3;++answer) {
            world=offer;
            world.offer_index=(uint8_t)(n%9);
            snapshot();
            CHECK(trade_answer(answer));
            snapshot();
        }
    }
    return !ferror(stdout);
}

int main(int argc,char **argv)
{
    const uint16_t site = (uint16_t)offsetof(World,sites[65]);
    const uint16_t merchant = (uint16_t)offsetof(World,merchants[5]);
    const Merchant *supplier = &world.merchants[5];
    DialogueLine line;
    CHECK(archive_open("data/DUNE.DAT") && game_init(42));
    CHECK(state_init());
    trace = argc==2 && !strcmp(argv[1],"--dos");
    if (trace) {
#ifdef _WIN32
        CHECK(_setmode(_fileno(stdout),_O_BINARY)!=-1);
#endif
        CHECK(conditions.size<=65535);
        uint16_t size=(uint16_t)conditions.size;
        fwrite(&size,2,1,stdout);
        fwrite(conditions.bytes,1,size,stdout);
    }
    world.location = (uint16_t)site;
    world.combat_cycle = 0;
    world.stage = 60;
    world.ticks = (uint16_t)(450);
    actors_refresh();
    CHECK((world.actors[13].state | world.actors[13].action << 8) == merchant && world.days_since_trade == 1);
    CHECK(talk_to(13));
    CHECK(next_offer(&line) == 1 && line.phrase == 187);
    CHECK(next_offer(&line) == 1 && line.action == 8);
    CHECK(world.trade_price == 180 && world.item_text_id == 233);
    CHECK(next_offer(&line) == 1 && line.action == 4);
    CHECK(trade_answer(3) && world.trade_price == 158);
    CHECK(next_offer(&line) == 1 && line.phrase == 199);
    CHECK(trade_answer(3) && world.trade_price == 139);
    CHECK(next_offer(&line) == 1 && line.phrase == 200);
    CHECK(trade_answer(1) && !world.trade_price && !trade_answer(1));
    CHECK(next_offer(&line) == 1 && line.phrase == 206);
    /* 194C3. A successful purchase leads to a fresh offer. */
    CHECK(next_offer(&line) == 1 && line.phrase == 196 && line.action == 8);
    CHECK(session.skip_mask == 0x20 && session.dialogue_group == 106);
    CHECK(world.sites[65].equipment[1] == 1 && !supplier->inventory[1]);
    CHECK(supplier->debt == 139 && world.indebted_merchants == 1 && !world.spice_stockpile);

    world.spice_stockpile = (uint16_t)(800);
    world.ticks = (uint16_t)(500);
    shipment_dialogue(8);
    CHECK(world.smuggler_debt == 139 && world.debt_age == 3 && world.skill_text_ids[0] == 11);
    session.choice = 1;
    world.reply = 2;
    shipment_dialogue(9);
    CHECK((supplier->flags & 0x60) == 64 && world.spice_stockpile == 800);
    shipment_dialogue(8);
    CHECK(world.last_merchant == merchant);
    world.reply = 1;
    shipment_dialogue(9);
    CHECK(!supplier->debt && !world.indebted_merchants);
    CHECK(world.spice_stockpile == 661 && world.spice_spent_today == 139);
    if (trace) CHECK(trace_offers());
    game_shutdown();
    archive_close();
    return 0;
}
