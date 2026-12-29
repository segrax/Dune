#ifndef DUNE_DOS_FIXTURE_H
#define DUNE_DOS_FIXTURE_H

#include "state.h"

/* Byte-level fixtures for comparing selected CD addresses in tests. */
static inline uint8_t *state_address(unsigned offset)
{
    enum { SESSION_START = 0x46d6, SPEECH = 0xaa76 };
    if (offset < sizeof world)
        return (uint8_t *)&world + offset;
    /* The interface state and tables the tests address, by DS offset. */
    static const struct { unsigned at; void *object; unsigned size; } tables[] = {
        {0x1672, (void *)map_slots, sizeof map_slots},
        {0x1954, &ui.selected_troop, 1},
        {0x21f8, &ui.change_destination, 16},
    };
    for (unsigned i = 0; i < sizeof tables / sizeof tables[0]; ++i)
        if (offset >= tables[i].at && offset - tables[i].at < tables[i].size)
            return (uint8_t *)tables[i].object + (offset - tables[i].at);
    if (offset >= SESSION_START && offset - SESSION_START < sizeof session)
        return (uint8_t *)&session + (offset - SESSION_START);
    if (offset >= SPEECH && offset - SPEECH < sizeof script_data)
        return script_data + (offset - SPEECH);
    return NULL;
}

#endif
