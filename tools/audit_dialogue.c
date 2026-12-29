/* Inventory script records independently of the campaign route and run_action.
   The CD 3.7 action table at CS:A107 has one word for each nonzero action. */
#include "archive.h"
#include "init.h"
#include <stdio.h>

static unsigned word(const uint8_t *p)
{
    return p[0] | (unsigned)p[1] << 8;
}

static int inventory(const uint8_t *handlers)
{
    unsigned counts[16] = {0};
    for (size_t group = 0; group < dialogue.count; ++group) {
        const uint8_t *p = dialogue.entries[group];
        const uint8_t *end = group + 1 < dialogue.count ? dialogue.entries[group+1]
                                                        : dialogue.bytes + dialogue.size;
        while (end - p >= 2 && word(p) != 0xffff) {
            if (end - p < 4) return 0;
            unsigned action = p[0] & 15;
            ++counts[action];
            if (action == 10 || action == 13)
                printf("action %2u  group %3u  offset %04X  phrase %3u\n",
                       action, (unsigned)group, (unsigned)(p-dialogue.bytes),
                       ((p[2]&3u)<<8) | p[3]);
            p += 4;
        }
        if (end - p < 2 || word(p) != 0xffff) return 0;
    }
    printf("No action: %u records\n", counts[0]);
    for (unsigned i = 1; i <= 15; ++i)
        printf("Action %2u  DOS %05X  %3u records\n",
               i, 0x10000 + word(handlers + 2*(i-1)), counts[i]);
    return 1;
}

int main(void)
{
    uint8_t handlers[30];
    FILE *exe = fopen("data/DNCDPRG.EXE", "rb");
    if (!exe) return 1;
    int ok = !fseek(exe, 0x200 + 0xa107, SEEK_SET) &&
             fread(handlers, 1, sizeof handlers, exe) == sizeof handlers;
    fclose(exe);
    if (!ok || word(handlers+18) != 0xa25b || word(handlers+24) != 0xa28e ||
        !archive_open("data/DUNE.DAT") || !game_init(42) ||
        dialogue.count != 136 || !inventory(handlers)) {
        fprintf(stderr, "Cannot read the CD 3.7 action table or dialogue archive.\n");
        return 1;
    }
    game_shutdown();
    archive_close();
    return 0;
}
