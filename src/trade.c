#include "story.h"
#include "economy.h"
#include "trade.h"
#include "dialogue.h"
#include "init.h"
#include "state.h"
#include "timegame.h"

enum { MERCHANT_COUNT = 6, GOODS_COUNT = 5 };

static uint16_t merchant_offset(const Merchant *m)
{
    return (uint16_t)(offsetof(World, merchants) + (m - world.merchants) * sizeof(Merchant));
}

static Merchant *merchant_at(unsigned offset)
{
    unsigned index = offset - (unsigned)offsetof(World, merchants);
    if (index >= sizeof world.merchants || index % sizeof(Merchant))
        return NULL;
    return &world.merchants[index / sizeof(Merchant)];
}

/* The smuggler's two actor-specific bytes hold a saved merchant offset. */
static Merchant *current_merchant(void)
{
    const Actor *smuggler = &world.actors[13];
    return merchant_at(smuggler->state | smuggler->action << 8);
}

static uint8_t day(void)
{
    return (uint8_t)(game_time() >> 4);
}

/* 1235F. Merchant variables used by CONDIT.HSQ. */
static void select_merchant(const Merchant *m)
{
    uint16_t offset = merchant_offset(m);
    world.actors[13].state = (uint8_t)offset;
    world.actors[13].action = (uint8_t)(offset >> 8);
    world.merchant_flags = m->flags;
    world.merchant_patience = m->reputation;
    world.smuggler_debt = m->debt;
    world.debt_age = m->debt ? (uint8_t)(day() - m->credit_day) : 0;
}

/* 12318. Match the village's region to one of six merchant records. */
void trade_visit(unsigned site)
{
    if (site < 0x100 || site >= 0x8a8 || (site-0x100)%28 ||
        site_at(site)->type != 33 || !world.goods_count || world.goods_count > GOODS_COUNT)
        return;
    for (unsigned i = 0; i < MERCHANT_COUNT; ++i) {
        Merchant *m = &world.merchants[i];
        if (m->region != site_at(site)->region)
            continue;
        select_merchant(m);
        world.days_since_trade = m->flags & 8 ? (uint8_t)(day() - m->last_visit) : 1;
        m->flags |= 8;
        world.trade_price = world.reply = 0;
        world.item_text_id = (uint16_t)(232 + (world.combat_cycle & 7) % world.goods_count);
        return;
    }
}

/* 12388. Start with the item following the last one discussed. */
void trade_offer(void)
{
    Merchant *m = current_merchant();
    if (!m)
        return;
    story_step(60);
    world.merchant_mood = (uint8_t)random_masked(3);
    m->last_visit = day();
    world.offer_index = world.trade_price = 0;
    unsigned count = world.goods_count, item = world.item_text_id - 232;
    if (!count || count > GOODS_COUNT || item >= count)
        return;
    for (unsigned i = 0; i < count; ++i) {
        item = (item+1) % count;
        if (m->inventory[item]) {
            world.item_text_id = (uint16_t)(232 + item);
            world.trade_price = (uint8_t)((m->inventory[GOODS_COUNT+item] & 127) << 1);
            break;
        }
    }
}

/* 123E6. Equipment is delivered to the village. The spice is owed
   until the player settles the account through the palace. */
static int buy(Merchant *m)
{
    unsigned site = world.location, item = world.item_text_id - 232;
    if (site < 0x100 || site >= 0x8a8 || (site-0x100)%28 ||
        site_at(site)->type != 33 || site_at(site)->region != m->region || item >= GOODS_COUNT ||
        !m->inventory[item] || !world.trade_price)
        return 0;
    m->flags &= 0x9f;
    if (!m->debt)
        ++world.indebted_merchants;
    world.smuggler_debt = (uint16_t)(world.smuggler_debt + world.trade_price);
    m->debt = (uint16_t)(m->debt + world.trade_price);
    world.trade_price = 0;
    m->credit_day = day();
    --m->inventory[item];
    ++site_at(site)->equipment[item];
    return 1;
}

/* 1241A, 12432, 12453. Refusing can provoke another counteroffer. */
int trade_answer(unsigned choice)
{
    Merchant *m = current_merchant();
    if (!m || !world.trade_price)
        return 0;
    if (choice == 1) {
        if (!buy(m))
            return 0;
    } else if (choice == 2 || choice == 3) {
        unsigned roll = random_masked(choice == 2 ? 7 : 3);
        if (!roll) {
            world.merchant_mood |= 16;
            choice = 3;
        } else if (choice == 2)
            world.trade_price = 0;
        else {
            world.merchant_mood = (world.merchant_mood + 1) & 3;
            if ((uint8_t)(world.offer_index + (roll & 1)) >= m->reputation)
                world.trade_price = 0;
            else
                world.trade_price -= world.trade_price >> 3;
        }
    } else
        return 0;
    world.reply = (uint8_t)choice;
    ++world.offer_index;
    return 1;
}

/* 12253. Prefer the oldest unhandled debt. Otherwise rotate through
   all suppliers, starting after the last one selected this way. */
void trade_creditor(void)
{
    Merchant *selected = NULL;
    unsigned oldest = 0;
    for (unsigned i = 0; i < MERCHANT_COUNT; ++i) {
        Merchant *m = &world.merchants[i];
        unsigned age = (uint8_t)(day() - m->credit_day);
        if (m->debt && !(m->flags & 0x60) && age > oldest) {
            selected = m;
            oldest = age;
        }
    }
    if (!selected) {
        Merchant *m = merchant_at(world.last_merchant);
        if (!m)
            m = world.merchants;
        for (unsigned i = 0; i < MERCHANT_COUNT; ++i) {
            if (++m == world.merchants + MERCHANT_COUNT)
                m = world.merchants;
            if (m->debt) {
                selected = m;
                world.last_merchant = merchant_offset(m);
                break;
            }
        }
    }
    if (selected) {
        select_merchant(selected);
        world.skill_text_ids[0] = selected->region;
    }
}

/* 12517, 12534 and 12548. */
void trade_payment(void)
{
    Merchant *m = current_merchant();
    if (!m || !m->debt)
        return;
    if (world.reply < 2) {
        unsigned amount = m->debt;
        m->debt = 0;
        --world.indebted_merchants;
        deduct_spice(amount);
    } else
        m->flags = (uint8_t)((m->flags & 0x9f) | (world.reply == 2 ? 64 : 32));
}
